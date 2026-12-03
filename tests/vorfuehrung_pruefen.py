#!/usr/bin/env python3
"""Prüft scripts/vorfuehrung.sh (P16 V2) ohne Netz, ohne Fenster und ohne Ordner des Nutzers.

Aufruf: vorfuehrung_pruefen.py SKRIPT BIN_ORDNER SYMBOLE_ORDNER

- bash -n auf das Skript, falsche Aufrufe mit Exit-Code 2;
- Einrichten mit --ohne-netz in eigenen Ordnern (Testordner statt build/vorfuehrung, eigener
  Laufordner, Symbole aus tests/daten/chat und Ersatzdateien für den Hintergrund als Ordner des
  Nutzers): Kopien gleich, kern.ini mit Twitch und YouTube aus, Adressen der Browserquellen
  ausgegeben und erreichbar, Emote-Testserver antwortet;
- --chat: Probelauf mit Emotes vom Testserver, Löschen und Timeout;
- --farbe: Einlösungen in mehreren Farben, Ziel gesetzt;
- P17 V2: Overlay «Vorführung Rahmen» (zwei Rahmen mit Glow, Bauchbinde als Fläche) und
  «Chat oben» im Overlay «Vorführung Chat» in den Dateien und als Seite erreichbar;
  --durchlauf [MIN] stellt «Automatisch» mit der Runde, --farbe danach wieder «Kanalpunkte»;
- P17b-2: --fest GRAD stellt «Fest» mit dem Farbton (falsche Form Exit-Code 2, ausserhalb des
  Bereichs Fehler von dss-cli), --farbe danach wieder «Kanalpunkte»;
- --aufraeumen: Kern und Testserver beendet, Ordner gelöscht (Ende ohne Reste).
"""
import filecmp
import glob
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.request

failures = []


def check(condition, text):
    print(("ok: " if condition else "FEHLER: ") + text)
    if not condition:
        failures.append(text)


def alive(pid):
    return pid is not None and os.path.isdir("/proc/%d" % pid)


def read_pid(path):
    try:
        with open(path) as f:
            return int(f.read().strip())
    except (OSError, ValueError):
        return None


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    script, bin_dir, symbols = sys.argv[1:]

    r = subprocess.run(["bash", "-n", script], capture_output=True, text=True)
    check(r.returncode == 0, "bash -n " + r.stderr.strip())

    with tempfile.TemporaryDirectory(prefix="tst_vorfuehrung.") as tmp:
        folder = os.path.join(tmp, "vorfuehrung")
        run_dir = os.path.join(tmp, "run")
        user = os.path.join(tmp, "benutzer")
        os.makedirs(os.path.join(user, "symbole"))
        os.makedirs(os.path.join(user, "hintergrund"))
        for name in ("twitch-farbig.svg", "youtube-farbig.svg"):
            with open(os.path.join(symbols, name), "rb") as src, \
                    open(os.path.join(user, "symbole", name), "wb") as dst:
                dst.write(src.read())
        # Ersatzdateien: das Skript kopiert nur, der Kern meldet sie als ungültig
        for name in ("bild.jpg", "maske-wellen.png"):
            with open(os.path.join(user, "hintergrund", name), "wb") as f:
                f.write(b"Ersatz " + name.encode())
        # Eigener Port wie nextTestPort in tests/prozesshilfe.h (nie 8080 oder 8081)
        port = 24000 + (os.getpid() % 2000) * 4 + 2
        env = dict(os.environ)
        env.pop("DISPLAY", None)

        def run(*args, timeout=60):
            return subprocess.run(["bash", script, "--ordner", folder, "--laufordner", run_dir, "--benutzerordner", user,
                                   "--bin", bin_dir, "--port", str(port)] + list(args),
                                  env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=timeout)

        for bad in (["--plattform", "mixer"], ["--port", "8081"], ["--anzahl", "x"], ["--unbekannt"],
                    ["--durchlauf", "0"], ["--durchlauf", "11"], ["--durchlauf", "x"],
                    ["--fest"], ["--fest", "x"], ["--fest", "12.3"], ["--fest", "-5"]):
            r = run(*bad)
            check(r.returncode == 2, "falscher Aufruf %s: Exit-Code %d" % (bad, r.returncode))
        check(not os.path.exists(folder), "nach falschem Aufruf kein Ordner")

        state = os.path.join(folder, "zustand")
        try:
            # Einrichten
            r = run("--ohne-netz")
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "Einrichten: Exit-Code %d" % r.returncode)
            check("Emote-Testserver: http://127.0.0.1:" in r.stdout, "Emote-Testserver gestartet")
            check("Kern läuft (--vorfuehrung, Emotes vom Testserver)." in r.stdout, "Kern gestartet")
            config = os.path.join(folder, "config", "dons-streaming-studio")
            for name in ("twitch-farbig.svg", "youtube-farbig.svg"):
                copy = os.path.join(config, "symbole", name)
                check(os.path.isfile(copy) and filecmp.cmp(copy, os.path.join(user, "symbole", name), shallow=False),
                      "Symbol kopiert: " + name)
            check(filecmp.cmp(os.path.join(config, "hintergrund", "bild.jpg"),
                              os.path.join(user, "hintergrund", "bild.jpg"), shallow=False), "bild.jpg kopiert")
            check("Hintergrund fehlt: %s/hintergrund/maske-glow.png" % user in r.stdout, "fehlende Maske gemeldet")
            with open(os.path.join(folder, "config", "dons-streaming-studio-entwicklung", "kern.ini")) as f:
                ini = f.read()
            check(re.search(r"\[twitch\]\naktiv=nein", ini) and re.search(r"\[youtube\]\naktiv=nein", ini),
                  "kern.ini: Twitch und YouTube aus")
            urls = dict(re.findall(r"^Browserquelle «([^»]+)»: (\S+)$", r.stdout, re.MULTILINE))
            # Dazu «Chat-Bot», das der Kern selbst anlegt
            check({"Vorführung Chat", "Vorführung Hintergrund", "Vorführung Rahmen"} <= set(urls),
                  "Adressen: %s" % sorted(urls))
            # P17 V2: Quellen der neuen Overlays (Name, Art, Lage, Eigenschaften)
            overlays = {}
            for path in glob.glob(os.path.join(folder, "data", "dons-streaming-studio-entwicklung", "overlays", "*.json")):
                with open(path, encoding="utf-8") as f:
                    o = json.load(f)
                overlays[o["name"]] = [(s["name"], s["kind"], s["x"], s["y"], s["width"], s["height"],
                                        s.get("chat", {}).get("newest_at"),
                                        s.get("color_area", {}).get("shape"), s.get("color_area", {}).get("glow"))
                                       for s in o["sources"]]
            check(overlays.get("Vorführung Chat") == [
                ("Chat", "chat", 1360, 40, 520, 1000, "bottom", None, None),
                ("Chat oben", "chat", 800, 40, 520, 1000, "top", None, None)],
                "Vorführung Chat: %s" % overlays.get("Vorführung Chat"))
            check(overlays.get("Vorführung Rahmen") == [
                ("Rahmen Kamera", "color_area", 48, 48, 1104, 624, None, "frame", True),
                ("Rahmen Game", "color_area", 1208, 48, 664, 384, None, "frame", True),
                ("Bauchbinde", "color_area", 48, 952, 600, 80, None, "fill", False)],
                "Vorführung Rahmen: %s" % overlays.get("Vorführung Rahmen"))
            for name, url in urls.items():
                check(url.startswith("http://127.0.0.1:%d/o/" % port), "Adresse %s: %s" % (name, url))
                try:
                    with urllib.request.urlopen(url, timeout=5) as resp:
                        status = resp.status
                except OSError as e:
                    status = str(e)
                check(status == 200, "Seite %s erreichbar: %s" % (name, status))
            with open(os.path.join(state, "emotes.port")) as f:
                stub = "http://127.0.0.1:%s" % f.read().strip()
            with urllib.request.urlopen(stub + "/api.betterttv.net/3/cached/emotes/global", timeout=5) as resp:
                check(resp.status == 200 and b"CiGrip" in resp.read(), "Testserver: Liste von BTTV")
            with urllib.request.urlopen(stub + "/media1.giphy.com/media/dss-probelauf/giphy.gif", timeout=5) as resp:
                check(resp.read().startswith(b"GIF89a"), "Testserver: GIF")
            core_pid = read_pid(os.path.join(state, "kern.pid"))
            stub_pid = read_pid(os.path.join(state, "emotes.pid"))
            check(alive(core_pid) and alive(stub_pid), "Kern und Testserver laufen nach dem Skript weiter")

            # Probelauf Chat
            r = run("--chat", "--anzahl", "7", "--abstand", "0", "--plattform", "beide")
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "--chat: Exit-Code %d" % r.returncode)
            check("Kern läuft schon (PID %d)." % core_pid in r.stdout, "Kern wiederverwendet")
            check("Probelauf fertig: 7 Nachrichten." in r.stdout, "Chat: 7 Nachrichten")
            check("gelöscht." in r.stdout and "Timeout für" in r.stdout, "Chat: Löschen und Timeout")
            check("nennt keine Emotes" not in r.stderr, "Chat: Emotes vom Testserver geladen")

            # Probelauf Farbwahl
            r = run("--farbe", "--abstand", "0")
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "--farbe: Exit-Code %d" % r.returncode)
            check("Einlösung 8 von 8: Rot" in r.stdout and "Einlösung 5 von 5: Violett" in r.stdout,
                  "Farbwahl: Einlösungen in mehreren Farben")
            check("Ziel: " in r.stdout and "Ziel: keines" not in r.stdout, "Farbwahl: Ziel gesetzt")

            # P17 V2: Durchlauf mit Standard (1 min) und mit eigener Runde
            r = run("--durchlauf")
            print(r.stdout + r.stderr)
            check(r.returncode == 0 and "Modus: automatisch, Runde: 1 min" in r.stdout,
                  "--durchlauf: Exit-Code %d, automatisch mit 1 min" % r.returncode)
            r = run("--durchlauf", "3")
            print(r.stdout + r.stderr)
            check(r.returncode == 0 and "Modus: automatisch, Runde: 3 min" in r.stdout,
                  "--durchlauf 3: Exit-Code %d, automatisch mit 3 min" % r.returncode)
            # --farbe im Durchlauf: zuerst zurück zu «Kanalpunkte», dann wirken die Einlösungen
            r = run("--farbe", "--abstand", "0")
            print(r.stdout + r.stderr)
            check(r.returncode == 0 and "Modus: kanalpunkte, Runde: 3 min" in r.stdout,
                  "--farbe nach --durchlauf: Exit-Code %d, wieder Kanalpunkte" % r.returncode)
            # P17b-2: --fest GRAD stellt «Fest» für alle Quellen, mit Komma wie mit Punkt;
            # --farbe danach wieder «Kanalpunkte», der feste Farbton bleibt
            r = run("--fest", "299,5")
            print(r.stdout + r.stderr)
            check(r.returncode == 0 and "Modus: fest, Runde: 3 min, Farbton: 299.5 Grad" in r.stdout,
                  "--fest 299,5: Exit-Code %d, fest auf 299,5" % r.returncode)
            r = run("--fest", "120")
            check(r.returncode == 0 and "Modus: fest, Runde: 3 min, Farbton: 120.0 Grad" in r.stdout,
                  "--fest 120: Exit-Code %d, fest auf 120" % r.returncode)
            r = run("--fest", "360")
            check(r.returncode == 1, "--fest 360 (über 359,5, dss-cli lehnt ab): Exit-Code %d" % r.returncode)
            r = run("--farbe", "--abstand", "0")
            print(r.stdout + r.stderr)
            check(r.returncode == 0 and "Modus: kanalpunkte, Runde: 3 min, Farbton: 120.0 Grad" in r.stdout,
                  "--farbe nach --fest: Exit-Code %d, wieder Kanalpunkte" % r.returncode)
        finally:
            core_pid = read_pid(os.path.join(state, "kern.pid"))
            stub_pid = read_pid(os.path.join(state, "emotes.pid"))
            if failures and os.path.isfile(os.path.join(folder, "kern.log")):
                with open(os.path.join(folder, "kern.log")) as f:
                    print("Protokoll des Kerns:\n" + f.read()[-4000:])
            r = run("--aufraeumen")
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "--aufraeumen: Exit-Code %d" % r.returncode)
            deadline = time.monotonic() + 5
            while (alive(core_pid) or alive(stub_pid)) and time.monotonic() < deadline:
                time.sleep(0.1)
            check(not alive(core_pid) and not alive(stub_pid), "Kern und Testserver beendet")
            check(not os.path.exists(folder) and not os.path.exists(run_dir), "Ordner gelöscht")
            for pid in (core_pid, stub_pid):
                if alive(pid):
                    os.kill(pid, 9)

        r = run("--aufraeumen")
        check(r.returncode == 0 and "Nichts aufzuräumen" in r.stdout, "zweites --aufraeumen")

    print("%d Fehler" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
