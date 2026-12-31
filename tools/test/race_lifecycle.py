#!/usr/bin/env python3
"""Confirm in-game screens and return to the menu on an isolated X11 display."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import time
import unicodedata


GAME_MENUS = ("menu", "single_player_menu")


def normalize(text):
    text = unicodedata.normalize("NFKD", text.upper())
    text = "".join(c for c in text if not unicodedata.combining(c))
    return re.sub(r"[^A-Z0-9\n]+", " ", text)


def identify(text):
    text = normalize(text)
    lines = [line.strip() for line in text.splitlines()]
    if any(line.startswith(("RACE RESULT", "RESULTADO DA CORRIDA")) for line in lines):
        columns = (("PILOTO", "DRIVER"), ("BARCO", "BOAT"), ("MELHOR", "BEST LAP"),
                   ("CHEGADA", "META", "FINISH"))
        if sum(any(word in text for word in aliases) for aliases in columns) >= 2:
            return "result"
    if any(line.startswith(("MENU PRINCIPAL", "MAIN MENU")) for line in lines):
        if any(label in text for label in ("INDIVIDUAL", "JOGADOR", "SINGLE PLAYER", "MULTI")):
            return "menu"
    if (("MESTRE DOS ANEIS" in text and "DESAFIO" in text and "CORRIDA" in lines)
            or ("RING MASTER" in text and "GAUNTLET" in text and "RACE" in lines)):
        return "single_player_menu"
    if (("QUER SAIR DO JOGO" in text and "SERA PERDIDO" in text)
            or ("EXIT THE GAME" in text and "PROGRESS WILL BE LOST" in text)):
        return "quit_confirmation"
    if any(label in text for label in ("SAIR DO EVENTO", "QUIT EVENT", "SAIR DA PARTIDA",
                                       "LEAVE THE MATCH")):
        if re.search(r"\b(?:SIM|YES)\b", text) and re.search(r"\b(?:NAO|NO)\b", text):
            return "quit_confirmation"
        if "RETOMAR" in text or "RESUME GAME" in text:
            if any(label in text for label in ("CREDITOS PELO EVENTO", "CREDITS FOR THE EVENT")):
                return "quit_selected"
            return "pause"
    return "unknown"


class Session:
    def __init__(self, args):
        self.args = args
        self.input_path = args.sandbox / "ht_test_input.txt"
        self.started = time.monotonic()
        self.report = {"mode": args.mode, "status": "FAIL", "states": []}

    def save_report(self):
        (self.args.output / "lifecycle.json").write_text(
            json.dumps(self.report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )

    def check_process(self):
        try:
            os.kill(self.args.pid, 0)
        except ProcessLookupError as exc:
            raise RuntimeError("O processo encerrou antes do estado esperado.") from exc

    def pad(self, buttons=0, throttle=0, steering=0):
        pending = self.input_path.with_suffix(".new")
        pending.write_text(f"{buttons} {throttle} 0 0 {steering} 0 0 0\n", encoding="ascii")
        pending.replace(self.input_path)

    def acknowledge(self, log, buttons):
        deadline = time.monotonic() + 5
        marker = f"Player 1 polled buttons={buttons} RT=0 "
        while time.monotonic() < deadline:
            self.check_process()
            if any(marker in line for line in log.readlines()):
                return
            time.sleep(0.04)
        raise RuntimeError(f"O jogo não confirmou o comando {buttons} do controle virtual.")

    def press(self, buttons):
        with self.args.log.open(encoding="utf-8", errors="replace") as log:
            log.seek(0, os.SEEK_END)
            self.pad(buttons)
            self.acknowledge(log, buttons)
            self.pad()
            self.acknowledge(log, 0)

    def observe(self):
        from PIL import Image, ImageEnhance, ImageGrab, ImageOps

        self.check_process()
        image = self.args.output / "latest.png"
        screen = ImageGrab.grab(xdisplay=os.environ["DISPLAY"])
        screen.save(image)
        output = self.ocr(image)
        if identify(output) == "unknown" and self.args.mode == "quit":
            # In the pause menu the dark background and compressed italic
            # labels defeat whole-screen OCR. Read the options and footer enlarged.
            regions = ((0.54, 0.17, 0.83, 0.60), (0.30, 0.82, 0.86, 0.93))
            crops = []
            for bounds in regions:
                crop = screen.crop(tuple(round(f * dimension) for f, dimension in
                                         zip(bounds, (*screen.size, *screen.size))))
                crop = crop.resize((3 * crop.width, 3 * crop.height), Image.Resampling.LANCZOS)
                crops.append(ImageEnhance.Contrast(ImageOps.grayscale(crop)).enhance(1.6))
            enlarged = Image.new("L", (max(c.width for c in crops), sum(c.height + 15 for c in crops)))
            y = 0
            for crop in crops:
                enlarged.paste(crop, (0, y))
                y += crop.height + 15
            crop_path = self.args.output / "ocr-regions.png"
            enlarged.save(crop_path)
            output += "\n" + self.ocr(crop_path)
        (self.args.output / "latest.txt").write_text(output, encoding="utf-8")
        return identify(output), output

    def ocr(self, path):
        command = [part.replace("{image}", str(path)) for part in self.args.ocr_command]
        return subprocess.run(command, check=True, capture_output=True, encoding="utf-8",
                              errors="replace", timeout=12).stdout

    def record(self, state, output):
        number = len(self.report["states"])
        image = self.args.output / f"{number:02d}-{state}.png"
        (self.args.output / "latest.png").replace(image)
        self.report["states"].append({
            "state": state,
            "seconds": round(time.monotonic() - self.started, 3),
            "capture": image.name,
            "ocr": output.strip(),
        })
        self.save_report()

    def expect(self, target, timeout):
        self.expect_any((target,), timeout)

    def expect_any(self, targets, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            state, output = self.observe()
            if state in targets:
                self.record(state, output)
                return state
            time.sleep(0.75)
        raise RuntimeError(f"Tempo esgotado aguardando {' ou '.join(targets)}.")

    def finish(self, events):
        start = time.monotonic()
        deadline = start + self.args.timeout
        next_probe = start
        index = 0
        pending = None
        with ThreadPoolExecutor(max_workers=1) as observer:
            while time.monotonic() < deadline:
                self.check_process()
                elapsed_ms = (time.monotonic() - start) * 1000
                while index < len(events) and events[index][0] <= elapsed_ms:
                    _, buttons, throttle, steering = events[index]
                    self.pad(buttons, throttle, steering)
                    index += 1
                if pending is not None and pending.done():
                    state, output = pending.result()
                    if state == "result":
                        self.record(state, output)
                        self.pad()
                        return output
                    pending = None
                if pending is None and time.monotonic() >= next_probe:
                    pending = observer.submit(self.observe)
                    next_probe = time.monotonic() + 2
                time.sleep(0.015)
        raise RuntimeError("Tempo esgotado aguardando o resultado da corrida.")

    def return_from_result(self, result_text):
        deadline = time.monotonic() + 45
        for _ in range(5):
            labels = normalize(result_text)
            if re.search(r"\b(?:CONTINUAR|CONTINUE|ACEITAR|ACCEPT)\b", labels):
                self.press(4096)
            elif re.search(r"\b(?:VOLTAR|BACK)\b", labels):
                self.press(8192)
            else:
                raise RuntimeError("A tela pós-corrida não mostrou ação de retorno reconhecível.")
            while time.monotonic() < deadline:
                state, output = self.observe()
                if state in GAME_MENUS:
                    self.record(state, output)
                    return
                if normalize(output) != labels and re.search(
                    r"\b(?:CONTINUAR|CONTINUE|ACEITAR|ACCEPT|VOLTAR|BACK)\b", normalize(output)
                ):
                    self.record("post_result", output)
                    result_text = output
                    break
                time.sleep(0.75)
            else:
                break
        raise RuntimeError("O retorno ao menu não foi confirmado após o resultado.")

    def quit(self):
        state, text = self.observe()
        if state == "pause":
            self.record(state, text)
        else:
            self.press(16)
            self.expect("pause", 25)
        # Up from Resume wrapped to Quit Event in the retail build.
        self.press(1)
        self.expect("quit_selected", 15)
        self.press(4096)
        self.expect("quit_confirmation", 20)
        # The dialog binds Yes to A and No to B.
        self.press(4096)
        self.expect_any(GAME_MENUS, 30)


def read_replay(path):
    with path.open(encoding="utf-8-sig", newline="") as source:
        events = [tuple(int(row[key]) for key in ("ms", "buttons", "throttle", "steering"))
                  for row in csv.DictReader(source)]
    last = -1
    for elapsed_ms, buttons, throttle, steering in events:
        if (elapsed_ms < 0 or elapsed_ms < last or not 0 <= buttons <= 65535
                or not 0 <= throttle <= 255 or not -32768 <= steering <= 32767):
            raise ValueError("O replay contém um evento inválido ou fora de ordem.")
        last = elapsed_ms
    if not events:
        raise ValueError("O replay está vazio.")
    return events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sandbox", type=Path, required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--ocr-command", type=shlex.split, required=True,
                        help="Comando local com {image} como argumento da captura.")
    parser.add_argument("--mode", choices=("finish", "quit"), required=True)
    parser.add_argument("--drive", type=Path)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if (not os.environ.get("DISPLAY") or os.environ.get("HT_BOOT_TEST") != "1"
            or not (args.sandbox / "ht_test_input.txt").is_file() or args.pid <= 0):
        parser.error("Use um display virtual e um sandbox com controle de teste habilitado.")
    if not any("{image}" in part for part in args.ocr_command):
        parser.error("--ocr-command precisa conter {image}.")
    if args.mode == "finish" and args.drive is None:
        parser.error("O modo finish exige um replay CSV.")
    if args.timeout <= 0:
        parser.error("--timeout precisa ser positivo.")
    args.output.mkdir(parents=True, exist_ok=False)
    session = Session(args)
    try:
        if args.mode == "finish":
            session.return_from_result(session.finish(read_replay(args.drive)))
        else:
            session.quit()
        session.report["status"] = "PASS"
    except (OSError, ValueError, RuntimeError, KeyError, ImportError, subprocess.SubprocessError) as exc:
        session.report["error"] = str(exc)
        print(exc)
    finally:
        session.pad()
        session.save_report()
    return int(session.report["status"] != "PASS")


if __name__ == "__main__":
    raise SystemExit(main())
