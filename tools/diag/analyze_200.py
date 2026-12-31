#!/usr/bin/env python3
"""analyze_200.py <session folder> [--bins <folder with the exact binaries>]: report.md from a play session.

The session is what the measuring build records (app/src/ht_diag.h). One table row per track and frame rate limit, then
the threads, GPU passes and functions that cost the most. The first 25 s of a race are left out: loading and countdown.
"""
import argparse, bisect, csv, pathlib, re, sys
from collections import defaultdict

sys.path.insert(0, str(pathlib.Path(__file__).parent))
from analyze_diag import Symbols  # noqa: E402

SKIP = 25.0
CLOCK = re.compile(r"^\[(\d\d):(\d\d):(\d\d\.\d+)\]")
BLOCK = re.compile(r"renderer: frame (\d+): (.*)")
VALUES = {"draws": r"(\d+) draw calls", "gpu": r"GPU ([\d.]+) ms average", "renderer": r"renderer CPU ([\d.]+) ms per frame",
          "wait": r"waiting for the GPU ([\d.]+) ms per frame", "vram": r"device memory (\d+) MB used",
          "skipped": r"(\d+) while their pipeline compiled"}


def rows(path):
    if not path.exists():
        return []
    with open(path, encoding="utf-8", errors="replace", newline="") as file:
        return list(csv.DictReader(file))


def mean(values):
    values = [v for v in values if v is not None and v >= 0]
    return sum(values) / len(values) if values else None


def show(value, digits=1):
    return "-" if value is None else f"{value:.{digits}f}"


def clocks(table):
    """From the driver's own table (gpu_metrics v2.1 on, an APU's; offsets of kgd_pp_interface.h): name -> value."""
    data = bytes.fromhex(table)
    if len(data) < 112 or data[2] != 2 or data[3] < 1:
        return {}
    word = lambda at, size=2: int.from_bytes(data[at:at + size], "little")
    found = {"mem_mhz": word(80), "fabric_mhz": word(82), "limits": word(120, 8) if data[3] >= 2 and len(data) >= 128 else word(108, 4)}
    return {k: v for k, v in found.items() if k == "limits" or 0 < v < 65535}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("session", type=pathlib.Path)
    parser.add_argument("--bins", type=pathlib.Path)
    args = parser.parse_args()
    folder = args.session
    names, starts = {0: "Menus"}, [(0.0, 0)]
    for row in rows(folder / "tracks.csv"):
        if row["event"] == "enter":
            names[int(row["segment"])] = row["track_name"]
            starts.append((float(row["t_s"]), int(row["segment"])))
        elif row["event"] == "end":
            starts.append((float(row["t_s"]), 0))
    times = [t for t, _ in starts]

    frames, changes = defaultdict(list), [(0.0, 60)]
    with open(folder / "frames.csv", newline="") as file:
        for row in csv.DictReader(file):
            try:
                t, ms, segment, limit = float(row["t_s"]), float(row["frame_ms"]), int(row["segment"]), int(row["fps_limit"])
            except (TypeError, ValueError):
                continue  # the last line, when the game was closed
            if limit != changes[-1][1]:
                changes.append((t, limit))
            if not segment or t - starts[bisect.bisect_right(times, t) - 1][0] >= SKIP:
                frames[segment, limit].append(ms)
    change_times = [t for t, _ in changes]

    def place(t, span=0.0):
        """The (segment, limit) of the `span` seconds up to t, or None across a change or while the track loads."""
        at, change = bisect.bisect_right(times, t) - 1, bisect.bisect_right(change_times, t) - 1
        if t - span < change_times[change] or t - span < times[at] + (SKIP if starts[at][1] else 0):
            return None
        return starts[at][1], changes[change][1]

    system = defaultdict(lambda: defaultdict(list))
    for row in rows(folder / "system.csv"):
        key = place(float(row["t_s"]), 1.0)
        if key:
            for name, value in row.items():
                try:
                    system[key][name].append(float(value))
                except (TypeError, ValueError):
                    pass
    tables = defaultdict(lambda: defaultdict(list))
    for row in rows(folder / "gpu_metrics.csv"):
        key = place(float(row["t_s"]), 1.0)
        if key:
            for name, value in clocks(row["table"] or "").items():
                tables[key][name].append(value)
    threads, waits = defaultdict(lambda: defaultdict(float)), defaultdict(lambda: defaultdict(list))
    for row in rows(folder / "threads.csv"):
        key = place(float(row["t_s"]), 1.0)
        if key:
            threads[key][f'{row["name"]}#{row["tid"]}'] += float(row["cpu_pct"])
            if float(row.get("core_wait_pct") or -1) >= 0:
                waits[key][f'{row["name"]}#{row["tid"]}'].append(float(row["core_wait_pct"]))

    # The log has the time of day; the track marks have both clocks.
    shaders, shader_counts = defaultdict(lambda: defaultdict(list)), defaultdict(lambda: defaultdict(list))
    engine, passes, errors, notes, last, offset = defaultdict(lambda: defaultdict(list)), defaultdict(lambda: defaultdict(list)), [], [], {}, None
    counts, sets = defaultdict(lambda: defaultdict(list)), defaultdict(list)
    for line in open(folder / "game.log", encoding="utf-8", errors="replace"):
        clock = CLOCK.match(line)
        if not clock:
            continue
        day = int(clock[1]) * 3600 + int(clock[2]) * 60 + float(clock[3])
        if mark := re.search(r"\[ht-track\] t=([\d.]+)s", line):
            offset = day - float(mark[1])
        if "[error]" in line and len(errors) < 20:
            errors.append(line.strip()[:200])
        if len(notes) < 60 and re.search(r"\[ht-net\]|stored pipelines|resolves without a copy", line):
            if "without a copy" in line:  # the newest only
                notes = [n for n in notes if "without a copy" not in n]
            notes.append(line.strip()[:260])
        if found := re.search(r"\[ht-set\] t=[\d.]+s segment=(\d+) (.*)", line):
            sets[int(found[1])].append(found[2].strip())
        if offset is None:
            continue
        t = (day - offset) % 86400
        if block := BLOCK.search(line):
            if int(block[1]) != last.get("frame"):
                last = {"frame": int(block[1]), "from": last.get("t", t), "t": t}
            key = place(t, t - last["from"])
            for name, pattern in VALUES.items():
                if key and (found := re.search(pattern, block[2])):
                    engine[key][name].append(float(found[1]))
        elif found := re.search(r"\[nxr-gpu-(?:passes|(shaders))\]\s+([\d.]+) ms in ([\d.]+) passes: (.*)", line):
            # Written before its block: the same 600 frames.
            key = place(t, t - last.get("t", t) if last else 0)
            if key:
                (shaders if found[1] else passes)[key][found[4]].append(float(found[2]))
        elif found := re.search(r"\[nxr-gpu-(?:passes|(shaders))\] counted: ([\d.]+) million pixels, ([\d.]+) thousand vertices, ([\d.]+) thousand triangles: (.*)", line):
            key = place(t, t - last.get("t", t) if last else 0)
            if key:
                (shader_counts if found[1] else counts)[key][found[5]].append(tuple(float(found[i]) for i in (2, 3, 4)))

    out = [f"# Sessão {folder.name}", ""]
    info = (folder / "info.txt").read_text(encoding="utf-8", errors="replace") if (folder / "info.txt").exists() else ""
    out += [line for line in info.split("=====")[0].splitlines() if re.match(r"build|kernel|os PRETTY|cpu |Mem|env (Steam|XDG|RADV)|sysfs|battery", line)]
    out += ["", "| Pista | Limite | s | FPS | 1% piores | p99 ms | >33 ms/min | GPU ms | Renderizador CPU ms | Espera GPU ms | Desenhos | CPU % | GPU % | "
            "GPU MHz | GPU W | Bateria W | GPU °C | CPU °C | RAM MB | VRAM MB |", "|" + "---|" * 20]
    for key in sorted(frames):
        ms = sorted(frames[key])
        if len(ms) < 300:
            continue
        total, worst, s, e = sum(ms), max(len(ms) // 100, 1), system[key], engine[key]
        out.append("| " + " | ".join([names.get(key[0], str(key[0])), str(key[1] or "sem"), f"{total / 1000:.0f}", show(1000 * len(ms) / total),
            show(1000 * worst / sum(ms[-worst:])), show(ms[int(len(ms) * .99)], 2), show(sum(m > 33.4 for m in ms) * 60000 / total),
            show(mean(e["gpu"]), 2), show(mean(e["renderer"]), 2), show(mean(e["wait"]), 2), show(mean(e["draws"]), 0),
            *(show(mean(s[n]), d) for n, d in (("proc_cpu_pct", 0), ("gpu_busy_pct", 0), ("gpu_sclk_mhz", 0), ("gpu_power_w", 1), ("battery_w", 1),
                                               ("gpu_temp_c", 0), ("cpu_temp_c", 0), ("rss_mb", 0))), show(mean(e["vram"]), 0)]) + " |")

    # Each effect off, against the frames with all of them right before and after.
    marks, drawn, probes = [(int(r["frame"]), r["off"]) for r in rows(folder / "probe.csv")], {}, defaultdict(lambda: defaultdict(list))
    if marks:
        for row in rows(folder / "render.csv"):
            if row.get("frame") and float(row["gpu_ms"] or -1) > 0:
                drawn[int(row["frame"])] = float(row["t_s"]), float(row["gpu_ms"])
    def spent(i):
        return mean(drawn[f][1] for f in range(marks[i][0] + 6, marks[i + 1][0] - 2) if f in drawn)
    for i in range(1, len(marks) - 2):
        if marks[i][1] in ("none", "end", "stopped") or marks[i - 1][1] != "none" or marks[i + 1][1] != "none":
            continue
        before, off, after = spent(i - 1), spent(i), spent(i + 1)
        when = drawn.get(marks[i][0])
        if when and None not in (before, off, after):
            race = max((s for t, s in starts if t <= when[0]), default=0)
            probes[race][marks[i][1]].append((before + after) / 2 - off)

    symbols = Symbols(args.bins) if args.bins else None
    functions, samples = defaultdict(lambda: defaultdict(int)), defaultdict(int)
    for row in rows(folder / "profile.csv"):
        if row["kind"] == "self":
            segment, count = int(row["segment"]), int(row["samples"])
            name = row["sym"] or (symbols.name(row["module"], int(row["offset"], 16)) if symbols else f'{row["module"]}+{row["offset"]}')
            functions[segment, row["thread"]][name] += count
            samples[segment] += count
    for segment, name in names.items():
        out += ["", f"## {name}", ""]
        for limit in sorted({at[1] for at in [*system, *passes] if at[0] == segment}):
            key, n = (segment, limit), max(len(system[segment, limit]["t_s"]), 1)
            if threads[key]:
                top = sorted(threads[key].items(), key=lambda i: -i[1])[:8]
                out.append(f"- Threads ({limit or 'sem limite'}): " + ", ".join(f"{k} {v / n:.0f}%" for k, v in top))
                queued = [(k, mean(waits[key][k])) for k, _ in top]
                if any(v is not None and v >= 1 for _, v in queued):
                    out.append(f"- Prontas, esperando um núcleo ({limit or 'sem limite'}): " + ", ".join(f"{k} {v:.0f}%" for k, v in queued if v is not None and v >= 1))
            if passes[key]:
                top = sorted(((mean(v), k) for k, v in passes[key].items()), reverse=True)[:16]
                out.append(f"- Passadas da placa ({limit or 'sem limite'}): " + "; ".join(f"{v:.2f} ms {k}" for v, k in top))
            if shaders[key]:  # measured in other seconds than the passes, and with more of them: the shares count, not the sum
                pixels = {k: mean(p for p, _, _ in v) for k, v in shader_counts[key].items()}
                top = sorted(((mean(v), k) for k, v in shaders[key].items()), reverse=True)[:25]
                out.append(f"- Por material ({limit or 'sem limite'}): " + "; ".join(f"{v:.2f} ms {k}" + (f" ({pixels[k]:.2f} mi de pontos)" if k in pixels else "") for v, k in top))
            if tables[key]:
                limits = tables[key]["limits"]
                bits = {b: sum(v >> b & 1 for v in limits) / len(limits) for b in range(64)} if limits else {}
                out.append(f"- Memória ({limit or 'sem limite'}): {show(mean(tables[key]['mem_mhz']), 0)} MHz, barramento {show(mean(tables[key]['fabric_mhz']), 0)} MHz; "
                           "cortes por limite (bit: parte do tempo): " + (", ".join(f"{b}: {v:.0%}" for b, v in bits.items() if v >= .02) or "nenhum"))
            if counts[key]:
                top = sorted(((mean(p for p, _, _ in v), mean(n for _, n, _ in v), mean(n for _, _, n in v), k) for k, v in counts[key].items()), reverse=True)[:12]
                out.append(f"- Pontos pintados ({limit or 'sem limite'}): " + "; ".join(f"{p:.2f} mi, {v:.0f} mil vértices, {g:.0f} mil triângulos {k}" for p, v, g, k in top))
        out += [f"- Opções: {text}" for text in sets[segment][:6]]
        if probes.get(segment):
            out.append("- Custo de cada efeito depois da chegada (ms de GPU a menos sem ele): " + ", ".join(f"{k} {show(mean(v), 2)}" for k, v in probes[segment].items()))
        for (at, thread), found in sorted(functions.items(), key=lambda i: -sum(i[1].values())):
            share = sum(found.values()) / max(samples[at], 1)
            if at == segment and share >= .05:
                top = sorted(found.items(), key=lambda i: -i[1])[:10]
                out.append(f"- {thread} ({share:.0%} das amostras): " + ", ".join(f"{k[:70]} {v / sum(found.values()):.1%}" for k, v in top))
    memory = defaultdict(dict)
    for row in rows(folder / "memory.csv"):
        memory[float(row["t_s"]), int(row["segment"])][row["region"]] = float(row["rss_mb"]) or float(row["size_mb"])
    if memory:
        order = sorted(memory)
        first, last_one = memory[order[0]], memory[order[-1]]
        middle = memory[order[len(order) // 2]]
        out += ["", "## Memória por região (MB na RAM; as linhas de malloc são o total pedido)", "",
                f"| Região | Início | {order[len(order) // 2][0] / 60:.0f} min | {order[-1][0] / 60:.0f} min |", "|---|---:|---:|---:|"]
        for region in sorted(set(first) | set(middle) | set(last_one), key=lambda k: -max(last_one.get(k, 0), middle.get(k, 0)))[:24]:
            out.append(f"| {region} | " + " | ".join(show(m.get(region, 0), 0) for m in (first, middle, last_one)) + " |")
        out += ["", "| Momento | Trecho | RAM MB | malloc em uso | malloc livre por dentro |", "|---:|---|---:|---:|---:|"]
        for at in order:
            m = memory[at]
            out.append(f"| {at[0] / 60:.1f} min | {names.get(at[1], at[1])} | {sum(v for k, v in m.items() if not k.startswith('malloc')):.0f} | "
                       f"{m.get('malloc: in use', 0):.0f} | {m.get('malloc: free inside', 0):.0f} |")
    if notes:
        out += ["", "## Abertura, shaders e internet", "", *(f"- `{n}`" for n in notes)]
    if errors:
        out += ["", "## Erros no registro", "", *(f"- `{e}`" for e in errors)]
    (folder / "report.md").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print("\n".join(out[:40]))


if __name__ == "__main__":
    main()
