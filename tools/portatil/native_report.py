"""Read one native renderer session, exporting only allowlisted numeric fields."""
import argparse
import csv
import datetime as dt
import io
import json
import re
import zipfile
from pathlib import Path

LINE = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\].*?"
                  r"\[native_x_renderer\] renderer: frame (\d+): (.*)")
PRESENT = re.compile(r"frames presented (\d+), completed (\d+);")
GEN = re.compile(r"frame generation \(D123\): (\d+) frames generated, (\d+) game frames without one;")
TIMING = re.compile(r"frame interval (\d+\.\d+) ms average, (\d+\.\d+) ms max; "
                    r"renderer CPU (\d+\.\d+) ms per frame; waiting for the GPU (\d+\.\d+) ms")


def samples(lines):
    blocks = {}
    for line in lines:
        match = LINE.match(line)
        if not match:
            continue
        stamp, frame, text = match.groups()
        frame = int(frame)
        for key, pattern, cast in (("present", PRESENT, int), ("gen", GEN, int),
                                   ("timing", TIMING, float)):
            hit = pattern.match(text)
            if not hit:
                continue
            if blocks and frame < next(reversed(blocks)):
                raise ValueError("Separe as sessões antes de gerar o relatório.")
            block = blocks.setdefault(frame, {})
            if key in block:
                raise ValueError("Bloco repetido no registro.")
            block[key] = tuple(map(cast, hit.groups()))
            if key == "present":
                block["time"] = dt.datetime.fromisoformat(stamp)
            break
    rows = []
    previous = None
    for frame, block in blocks.items():
        if "present" not in block:
            previous = None
            continue
        presented, completed = block["present"]
        if previous:
            last, start, counter, done = previous
            seconds = (block["time"] - start).total_seconds()
            if seconds <= 0 or counter > presented or done > completed:
                raise ValueError("Relógio ou contadores inconsistentes.")
            count = frame - last
            # The SDK reports generation for a single block, never cumulative.
            # Drop partial startup and gaps instead of extrapolating.
            if count == 600:
                generated, missed = block.get("gen", (None, None))
                if generated is not None and generated + missed != count:
                    generated = missed = None
                avg, worst, cpu, wait = block.get("timing", (None,) * 4)
                rows.append(dict(frame=frame, seconds=seconds, rendered=count,
                                 generated=generated, without_generation=missed,
                                 presented=presented-counter, completed=completed-done,
                                 avg_ms=avg, max_ms=worst, cpu_ms=cpu, gpu_wait_ms=wait))
        previous = frame, block["time"], presented, completed
    if not rows:
        raise ValueError("Nenhum intervalo completo de 600 quadros.")
    return rows


def report(log, output):
    with log.open(encoding="utf-8-sig", errors="replace") as source:
        rows = samples(source)
    raw = io.StringIO()
    writer = csv.DictWriter(raw, fieldnames=list(rows[0]))
    writer.writeheader()
    writer.writerows(rows)
    html = ['<!doctype html><html lang="pt-BR"><meta charset="utf-8">',
            '<title>HydroThunderPORT • Medições locais</title>',
            '<style>body{font:16px system-ui;background:#081724;color:#effaff;margin:4%}'
            'td,th{padding:.7em;border-bottom:1px solid #345;text-align:right}'
            'h1{color:#66e5eb}table{width:100%}meter{width:6em}</style>',
            '<h1>HydroThunderPORT</h1><h2>Ritmo por bloco de 600 quadros</h2>',
            '<p>Taxas por segundo calculadas pelo horário do registro. Apresentações são '
            'envios do renderizador. A exibição física no monitor não foi medida.</p>',
            '<p>O registro pode incluir menus e carregamento. O traço indica dado indisponível. '
            'A barra mostra a parcela de quadros com geração.</p>',
            '<table><tr><th>Quadro final<th>Segundos<th>FPS do jogo<th>Gerados/s'
            '<th>Envios/s<th>Geração<th>CPU (ms)<th>Pior intervalo (ms)</tr>']
    for row in rows:
        def display(key, divisor=1):
            return "—" if row[key] is None else f"{row[key]/divisor:.2f}".replace(".", ",")
        seconds = row["seconds"]
        gen = row["generated"]
        meter = "—" if gen is None else f'<meter max="600" value="{gen}"></meter> {gen}/600'
        values = (row["frame"], display("seconds"), display("rendered", seconds),
                  display("generated", seconds), display("presented", seconds), meter,
                  display("cpu_ms"), display("max_ms"))
        html.append("<tr>" + "".join(f"<td>{v}</td>" for v in values) + "</tr>")
    html.append("</table></html>")
    data = json.dumps(rows, indent=2, allow_nan=False)
    with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_DEFLATED) as bundle:
        bundle.writestr("relatorio.html", "\n".join(html))
        bundle.writestr("blocos.csv", raw.getvalue())
        bundle.writestr("blocos.json", data)
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Relatório local do renderizador nativo")
    parser.add_argument("log", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print(len(report(args.log, args.output)), "blocos completos")
