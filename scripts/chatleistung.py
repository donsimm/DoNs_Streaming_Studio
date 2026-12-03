#!/usr/bin/env python3
"""Lastprobe Chat und Hintergrund (P16, Prüfstufe «Baustein», Plan docs/archiv/prompts/P16-overlays.md
Abschnitt 10), gemessen wie scripts/leistung.py (T-02).

Overlay 1920x1080 mit einer Hintergrund-Quelle (ganze Fläche) und zwei Chat-Quellen (links und
rechts, je 520x1000). Eigener Temp-Ordner (Daten, Konfiguration, Cache, Laufordner); die Symbole und
Bilder des Hintergrunds werden aus ~/.config/dons-streaming-studio nur gelesen und kopiert. Kein Netz:
dss-core --vorfuehrung (Twitch, YouTube, OBS und Kamera-Dienst in kern.ini aus), Emotes vom
Testserver scripts/vorfuehrung-stub.py (dss-core --emote-testserver, dss-app --emote-server), die
Seite darf nur 127.0.0.1 laden (alles andere wird abgewiesen und gezählt).

Ablauf: Kern, dann dss-app (--leinwand-messung, erstes Overlay, 75 s) und die Seite der Browserquelle
in Qt WebEngine (PyQt6, Fenster 960x540, Zoom 0,5, also 1920x1080 CSS-Pixel). Nach 5 s Anlauf 60 s:
- Chat: dss-cli probelauf-chat --plattform beide --abstand 50, 3 Mal 400 Nachrichten (20 je Sekunde);
- Hintergrund: alle 5 s farbwahl-zuruecksetzen und probelauf-farbe mit der nächsten Farbe (Übergang);
- LC_ALL=C pidstat -h -u -r -p <dss-app>,<dss-core>,<Seite samt QtWebEngineProcess> 1 60,
  LC_ALL=C mpstat 1 60.
Bilder/s der Leinwand wie T-02 (t02.rate), Bilder/s der Seite aus requestAnimationFrame. Im Protokoll
des Kerns darf keine Zeile «liest nicht» stehen.

  python3 scripts/leistung.py --chat [--chat-abstand MS] [--variante V] [--build build] [--out DIR]
  (gleichwertig: python3 scripts/chatleistung.py …)

--chat-abstand: ms zwischen zwei Nachrichten (Standard 50; die Umlaufzeit von dss-cli kommt dazu,
44 ergibt auf dem Studio-PC rund 20 je Sekunde); je Lauf höchstens 400 Nachrichten, ein Drittel des
Fensters lang. --variante zum Eingrenzen: voll (Standard), ohne-last (keine Probeläufe),
ohne-hintergrund (nur die zwei Chat-Quellen mit Nachrichten), nur-hintergrund (nur Übergänge).

--durchlauf [MIN] (P17, Plan docs/archiv/prompts/P17-overlays-erweitert.md Abschnitt 10): dazu zwei
Farbflächen «Rahmen» mit Glow (1296x744 bei 48,48 und 664x384 bei 1208,48 wie scripts/vorfuehrung.sh),
vor dem Start des Fensters dss-cli farbwahl-modus automatisch --runde MIN (Standard 1); statt der
Übergänge läuft der Durchlauf. Lauf (a) mit --variante nur-hintergrund (ohne Chat), Lauf (b) mit voll.

Exit-Code: 0 bestanden, 1 nicht bestanden.
Quellen: pidstat(1), mpstat(1): https://sysstat.github.io/ (sysstat 12.7.5);
QWebEngineUrlRequestInterceptor: https://doc.qt.io/qt-6/qwebengineurlrequestinterceptor.html;
requestAnimationFrame: https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.realpath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.join(ROOT, "prototypes", "messung"))
import common  # noqa: E402  (descendants, comm, pss_kib)
import t02  # noqa: E402  (rate, stat, parse_pidstat, parse_mpstat)

DURATION_APP = 75
WARMUP = 5
WINDOW = 60
CHAT_RUNS, CHAT_COUNT, CHAT_INTERVAL_MS = 3, 400, 50
COLOR_STEP_S = 5
COLORS = ["rot", "gruen", "blau", "violett", "orange", "tuerkis"]
ADDRESS = "lastprobe-p16"
USER_DIR = os.path.join(os.path.expanduser("~"), ".config", "dons-streaming-studio")
COPY = {"symbole": ["twitch-farbig.svg", "youtube-farbig.svg"],
        "hintergrund": ["bild.jpg", "maske-wellen.png", "maske-glow.png"]}


def page_main(url, seconds, out):
    """Seite in Qt WebEngine: nur 127.0.0.1, Bilder/s aus requestAnimationFrame, nach seconds Ende."""
    from PyQt6.QtCore import QTimer, QUrl
    from PyQt6.QtWebEngineCore import QWebEngineUrlRequestInterceptor
    from PyQt6.QtWebEngineWidgets import QWebEngineView
    from PyQt6.QtWidgets import QApplication

    class OnlyLocal(QWebEngineUrlRequestInterceptor):
        blocked = []

        def interceptRequest(self, info):
            u = info.requestUrl()
            if u.scheme() in ("http", "https", "ws", "wss") and u.host() != "127.0.0.1":
                info.block(True)
                self.blocked.append(u.toString())

    app = QApplication([sys.argv[0]])
    view = QWebEngineView()
    guard = OnlyLocal()
    view.page().profile().setUrlRequestInterceptor(guard)
    view.setWindowTitle("Lastprobe P16 Seite")
    view.resize(960, 540)
    view.move(960, 540)
    view.setZoomFactor(0.5)
    count_js = ("if(!window.__dssFrames){window.__dssFrames=[];(function f(t){"
                "window.__dssFrames.push(performance.timeOrigin+t);requestAnimationFrame(f);})(0);}")
    view.loadFinished.connect(lambda ok: view.page().runJavaScript(count_js))
    view.load(QUrl(url))
    view.show()
    result = {}

    def finish():
        def got(frames):
            result["frames"] = frames or []
            result["blocked"] = guard.blocked
            with open(out, "w") as f:
                json.dump(result, f)
            app.quit()
        view.page().runJavaScript("window.__dssFrames || []", got)

    QTimer.singleShot(int(seconds * 1000), finish)
    app.exec()
    return 0


def run(cmd, env, **kw):
    return subprocess.run(cmd, env=env, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kw)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(ROOT, "build"))
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "chatleistung"))
    ap.add_argument("--chat-abstand", type=int, default=CHAT_INTERVAL_MS,
                    help="ms zwischen zwei Nachrichten (Standard 50; die Umlaufzeit kommt dazu)")
    ap.add_argument("--variante", choices=["voll", "ohne-last", "ohne-hintergrund", "nur-hintergrund"],
                    default="voll", help="zum Eingrenzen: ohne Probeläufe, ohne Hintergrund-Quelle "
                    "(nur Chat-Last) oder ohne Chat-Quellen (nur Übergänge)")
    ap.add_argument("--durchlauf", type=int, nargs="?", const=1, metavar="MIN",
                    help="P17: zwei Rahmen mit Glow und Durchlauf mit Runde MIN (Standard 1) statt Übergänge")
    ap.add_argument("--seite", nargs=3, metavar=("URL", "SEKUNDEN", "DATEI"), help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.seite:
        return page_main(args.seite[0], float(args.seite[1]), args.seite[2])
    build = os.path.realpath(args.build)
    out = os.path.realpath(args.out)
    os.makedirs(out, exist_ok=True)
    core_bin = os.path.join(build, "src", "core", "dss-core")
    cli_bin = os.path.join(build, "src", "cli", "dss-cli")
    app_bin = os.path.join(build, "src", "app", "dss-app")

    work = tempfile.mkdtemp(prefix="dss-p16-last-")
    run_dir = tempfile.mkdtemp(prefix="dss-p16-", dir=os.environ["XDG_RUNTIME_DIR"])
    data = os.path.join(work, "daten")
    cfg = os.path.join(work, "konfig")
    env = dict(os.environ, XDG_CONFIG_HOME=cfg, XDG_DATA_HOME=os.path.join(work, "share"),
               XDG_CACHE_HOME=os.path.join(work, "cache"))
    copied = []
    for sub, names in COPY.items():
        os.makedirs(os.path.join(cfg, "dons-streaming-studio", sub))
        for n in names:
            src = os.path.join(USER_DIR, sub, n)
            if os.path.isfile(src):
                shutil.copy(src, os.path.join(cfg, "dons-streaming-studio", sub))
                copied.append(f"{sub}/{n}")
    port = 32000 + os.getpid() % 768
    ini = os.path.join(cfg, "dons-streaming-studio-entwicklung", "kern.ini")
    os.makedirs(os.path.dirname(ini))
    with open(ini, "w") as f:
        f.write(f"[overlay-server]\nport={port}\n[obs]\naktiv=nein\n[twitch]\naktiv=nein\n"
                "[youtube]\naktiv=nein\n[kamera-dienst]\naktiv=nein\n")
    sock = os.path.join(run_dir, "kern.sock")
    cli_data = [cli_bin, "--datenordner", data]
    cli_core = [cli_bin, "--verbindung", sock]
    v = args.variante
    setup = [["overlay-neu", "Lastprobe P16", "1920", "1080"]]
    n = 0
    if v != "ohne-hintergrund":
        n += 1
        setup += [["quelle-neu", ADDRESS, "--art", "hintergrund"],
                  ["quelle-geometrie", ADDRESS, str(n), "0", "0", "1920", "1080", "0"]]
    if v != "nur-hintergrund":
        for x in ("40", "1360"):
            n += 1
            setup += [["quelle-neu", ADDRESS, "--art", "chat"],
                      ["quelle-geometrie", ADDRESS, str(n), x, "40", "520", "1000", "0"]]
    if args.durchlauf:
        for geometry in (("48", "48", "1296", "744"), ("1208", "48", "664", "384")):
            n += 1
            setup += [["quelle-neu", ADDRESS, "--art", "farbflaeche"],
                      ["quelle-geometrie", ADDRESS, str(n), *geometry, "0"]]
    for c in setup:
        run(cli_data + c, env)
    if args.durchlauf:
        # Glow setzt dss-cli nicht: direkt in der Overlay-Datei (Format 7), der Kern läuft noch nicht
        for name in os.listdir(os.path.join(data, "overlays")):
            path = os.path.join(data, "overlays", name)
            with open(path) as f:
                o = json.load(f)
            for s in o["sources"]:
                if s["kind"] == "color_area":
                    s["color_area"]["glow"] = True
            with open(path, "w") as f:
                json.dump(o, f, ensure_ascii=False, indent=4)

    procs = {}
    log = {"stub": open(os.path.join(out, "stub.log"), "w")}
    port_file = os.path.join(work, "stub.port")
    procs["stub"] = subprocess.Popen([sys.executable, os.path.join(ROOT, "scripts", "vorfuehrung-stub.py"),
                                      "--port-datei", port_file], stdout=log["stub"], stderr=subprocess.STDOUT)
    for _ in range(50):
        if os.path.exists(port_file) and open(port_file).read().strip():
            break
        time.sleep(0.1)
    stub_url = "http://127.0.0.1:" + open(port_file).read().strip()

    core_cmd = [core_bin, "--vorfuehrung", "--datenordner", data, "--einstellungen", ini, "--verbindung", sock,
                "--einsatz-verbindung", os.path.join(run_dir, "einsatz-keiner.sock"), "--standardport", str(port),
                "--emote-testserver", stub_url]
    procs["core"] = subprocess.Popen(core_cmd, env=env, stderr=subprocess.PIPE, text=True)
    for _ in range(100):
        r = subprocess.run(cli_core + ["einstellungen"], env=env, capture_output=True, text=True)
        if r.returncode == 0:
            break
        time.sleep(0.1)
    with open(os.path.join(data, "tokens.json")) as f:
        tokens = json.load(f)["tokens"]
    overlay_id = None
    for name in os.listdir(os.path.join(data, "overlays")):
        with open(os.path.join(data, "overlays", name)) as f:
            o = json.load(f)
        if o.get("address") == ADDRESS:
            overlay_id = o["id"]
    url = f"http://127.0.0.1:{port}/o/{ADDRESS}/{tokens[overlay_id]}/"
    mode_cmd = None
    if args.durchlauf:
        mode_cmd = ["farbwahl-modus", "automatisch", "--runde", str(args.durchlauf)]
        run(cli_core + mode_cmd, env)

    stats_path = os.path.join(work, "zeitstempel.json")
    page_path = os.path.join(work, "seite.json")
    app_cmd = [app_bin, "--verbindung", sock, "--einheit", "dss-nicht-vorhanden.service", "--emote-server", stub_url,
               "--leinwand-messung", stats_path, "--messdauer", str(DURATION_APP)]
    started = time.strftime("%Y-%m-%d %H:%M:%S")
    procs["app"] = subprocess.Popen(app_cmd, env=env, stderr=subprocess.PIPE, text=True)
    procs["page"] = subprocess.Popen([sys.executable, os.path.abspath(__file__), "--seite", url,
                                      str(DURATION_APP), page_path], env=env, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True)
    feed = {"chat": [], "farbe": []}

    def chat_feed():
        if v in ("ohne-last", "nur-hintergrund"):
            return
        # je Lauf ein Drittel des Fensters, höchstens CHAT_COUNT Nachrichten
        count = max(1, min(CHAT_COUNT, round(WINDOW * 1000 / CHAT_RUNS / max(args.chat_abstand, 1))))
        for _ in range(CHAT_RUNS):
            t0 = time.time()
            r = subprocess.run(cli_core + ["probelauf-chat", "--plattform", "beide", "--anzahl", str(count),
                                           "--abstand", str(args.chat_abstand)], env=env, capture_output=True, text=True)
            feed["chat"].append({"exit": r.returncode, "anzahl": count, "s": round(time.time() - t0, 2),
                                 "stderr": r.stderr[-500:]})

    def color_feed():
        if v in ("ohne-last", "ohne-hintergrund") or args.durchlauf:
            return
        t_next = time.time()
        for i in range(WINDOW // COLOR_STEP_S):
            time.sleep(max(0.0, t_next - time.time()))
            t_next += COLOR_STEP_S
            a = subprocess.run(cli_core + ["farbwahl-zuruecksetzen"], env=env, capture_output=True, text=True)
            b = subprocess.run(cli_core + ["probelauf-farbe", COLORS[i % len(COLORS)], "100"], env=env,
                               capture_output=True, text=True)
            feed["farbe"].append({"farbe": COLORS[i % len(COLORS)], "exit": [a.returncode, b.returncode],
                                  "zeit": time.strftime("%H:%M:%S")})

    try:
        time.sleep(WARMUP)
        pids = [procs["app"].pid, procs["core"].pid] + common.descendants(procs["page"].pid)
        names = {p: common.comm(p) for p in pids}
        pid_arg = ",".join(str(p) for p in pids)
        lc = dict(os.environ, LC_ALL="C")
        cmds = {"mpstat": ["mpstat", "1", str(WINDOW)],
                "pidstat": ["pidstat", "-h", "-u", "-r", "-p", pid_arg, "1", str(WINDOW)]}
        ws = time.time() * 1000
        runners = {k: subprocess.Popen(c, stdout=subprocess.PIPE, text=True, env=lc) for k, c in cmds.items()}
        threads = [threading.Thread(target=chat_feed), threading.Thread(target=color_feed)]
        chat_t0 = time.time()
        for t in threads:
            t.start()
        time.sleep(WINDOW / 2)
        pss = {p: common.pss_kib(p) for p in pids}
        outputs = {k: r.communicate()[0] for k, r in runners.items()}
        we = ws + WINDOW * 1000
        for t in threads:
            t.join()
        chat_s = time.time() - chat_t0
        page_out = procs["page"].communicate(timeout=DURATION_APP + 30)[0]
        app_err = procs["app"].communicate(timeout=DURATION_APP + 30)[1]
        core_err = procs["core"].communicate(timeout=15)[1]  # beendet sich mit dem einzigen Fenster
    finally:
        for p in procs.values():
            if p.poll() is None:
                p.kill()
        log["stub"].close()

    overlays = subprocess.run(cli_data + ["overlay-liste"], env=env, capture_output=True, text=True).stdout
    for k, text in outputs.items():
        with open(os.path.join(out, f"{k}.txt"), "w") as f:
            f.write(text)
    for name, text in (("app-stderr.txt", app_err), ("kern-stderr.txt", core_err), ("seite.txt", page_out),
                       ("overlay-liste.txt", overlays)):
        with open(os.path.join(out, name), "w") as f:
            f.write(text)

    per_t, per_cmd = t02.parse_pidstat(outputs["pidstat"])
    sent = sum(c["anzahl"] for c in feed["chat"] if c["exit"] == 0)
    not_reading = [l for l in core_err.splitlines() if "liest nicht" in l]
    result = {
        "started": started,
        "variante": v,
        "chat_abstand_ms": args.chat_abstand,
        "durchlauf": " ".join(mode_cmd) if mode_cmd else None,
        "durchlauf_im_protokoll": [l for l in core_err.splitlines() if "Farbwahl: Durchlauf" in l],
        "url": url.replace(tokens[overlay_id], "<token>"),
        "kopiert": copied,
        "core_command": " ".join(core_cmd),
        "app_command": " ".join(app_cmd),
        "commands": {k: " ".join(c) for k, c in cmds.items()},
        "processes": {str(p): n for p, n in names.items()},
        "app_exit_code": procs["app"].returncode,
        "core_exit_code": procs["core"].returncode,
        "seite_exit_code": procs["page"].returncode,
        "chat": {"laeufe": feed["chat"], "nachrichten": sent, "dauer_s": round(chat_s, 1),
                 "je_s": round(sent / chat_s, 1) if chat_s else None},
        "farbe": feed["farbe"],
        "neues_ziel_im_protokoll": sum(1 for l in core_err.splitlines() if "Farbwahl: neues Ziel" in l),
        "liest_nicht": not_reading,
        "warnungen_kern": [l for l in core_err.splitlines() if " warning " in l or " critical " in l][:40],
        "cpu_gesamt_prozent": t02.stat(t02.parse_mpstat(outputs["mpstat"])),
        "cpu_prozesse_prozent_eines_kerns": t02.stat([s["cpu"] for s in per_t.values()]),
        "pss_prozesse_mib_bei_30s": round(sum(x for x in pss.values() if x) / 1024, 1),
        "je_befehl": {c: {"cpu_mittel": round(sum(d["cpu"]) / len(d["cpu"]), 1),
                          "cpu_max": round(max(d["cpu"]), 1),
                          "rss_max_mib": round(max(d["rss"]) / 1024, 1)} for c, d in per_cmd.items()},
    }
    if os.path.exists(stats_path):
        with open(stats_path) as f:
            s = json.load(f)
        result["bildrate_leinwand"] = t02.rate(s["frames"], ws, we)
        result["app_info"] = s.get("info", {})
    else:
        result["bildrate_leinwand"] = "keine Zeitstempel geschrieben"
    if os.path.exists(page_path):
        with open(page_path) as f:
            p = json.load(f)
        result["bildrate_seite"] = t02.rate(p["frames"], ws, we)
        result["seite_abgewiesen"] = p["blocked"]
    else:
        result["bildrate_seite"] = "keine Zeitstempel der Seite"
    with open(os.path.join(out, "ergebnis.json"), "w") as f:
        json.dump(result, f, indent=1, ensure_ascii=False)
    short = dict(result)
    for k in ("bildrate_leinwand", "bildrate_seite"):
        if isinstance(short.get(k), dict):
            short[k] = {kk: vv for kk, vv in short[k].items() if kk != "verlauf_pro_s"}
    print(json.dumps(short, indent=1, ensure_ascii=False))
    shutil.rmtree(work)
    shutil.rmtree(run_dir)
    ok = (procs["app"].returncode == 0 and procs["core"].returncode == 0 and not not_reading
          and isinstance(result["bildrate_leinwand"], dict))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
