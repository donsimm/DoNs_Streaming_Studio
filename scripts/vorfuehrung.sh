#!/usr/bin/env bash
# Vorführung von Chat-Quelle, Hintergrund mit Farbwahl und Farbflächen ohne Konten (P16 V2,
# Plan P16 4.6, 5.5, 11; P17 V2, Plan P17 11). Aufruf aus jedem Ordner:
#
#   ~/DoNs_Streaming_Studio/scripts/vorfuehrung.sh [--fenster] [--chat|--farbe|--durchlauf [MIN]|--fest GRAD|--alles]
#   ~/DoNs_Streaming_Studio/scripts/vorfuehrung.sh --aufraeumen
#
# Der erste Aufruf richtet eigene Ordner ein (build/vorfuehrung/ mit XDG_CONFIG_HOME,
# XDG_DATA_HOME, XDG_CACHE_HOME, dazu ein Unterordner von XDG_RUNTIME_DIR), kopiert die Symbole
# und die Bilder des Hintergrunds aus dem Ordner des Nutzers (nur lesen), legt die Overlays
# «Vorführung Chat» (1920 x 1080, Chat rechts mit neuen Nachrichten unten, links daneben
# «Chat oben» mit neuen Nachrichten oben), «Vorführung Hintergrund» und «Vorführung Rahmen»
# (Rahmen 1104 x 624 für die Kamera und 664 x 384 für das Game-PiP, je mit Glow, Fläche 600 x 80
# als Bauchbinde) an, startet einen eigenen Kern mit --vorfuehrung (Twitch, YouTube, OBS und
# Kamera-Dienst aus) und gibt die Adressen der Browserquellen aus. Kern, Emote-Testserver und
# Fenster laufen danach weiter; spätere Aufrufe nutzen sie. Nichts geht an Twitch oder YouTube
# (Marke demo). Ordner aus einer früheren Version ohne «Vorführung Rahmen»: zuerst --aufraeumen.
#
# Optionen:
#   --chat               Probelauf Chat (dss-cli probelauf-chat)
#   --farbe              Probelauf Farbwahl: Einlösungen in mehreren Farben, zuletzt über den
#                        Rand Violett → Rot (dss-cli probelauf-farbe); stellt vorher den Modus
#                        «Kanalpunkte», wenn der Regler im Durchlauf ist oder fest steht
#   --durchlauf [MIN]    Regler automatisch durch den Farbkreis, eine Runde in MIN Minuten
#                        (1 bis 10, Standard 1; dss-cli farbwahl-modus automatisch --runde MIN)
#   --fest GRAD          Regler fest auf GRAD für alle Quellen (0 bis 359,5 in Schritten von
#                        0,5; dss-cli farbwahl-modus fest --farbton GRAD), nach --durchlauf
#   --alles              --chat, --farbe und --durchlauf nacheinander
#   --fenster            dss-app mit eigenem XDG_CONFIG_HOME starten (braucht DISPLAY)
#   --ohne-netz          Emotes vom Testserver (scripts/vorfuehrung-stub.py, Testbilder) statt
#                        von den echten Servern; gilt ab dem Start des Kerns
#   --plattform P        twitch, youtube oder beide (Standard beide), für --chat
#   --anzahl N           Nachrichten für --chat (Standard 12)
#   --abstand MS         Abstand der Nachrichten und Einlösungen (Standard 1500 bzw. 1000)
#   --port PORT          Port des Overlay-Servers (Standard 8082; nicht 8080/8081)
#   --aufraeumen         alles beenden und die eigenen Ordner löschen
# Optionen für Tests:
#   --ordner PFAD        statt build/vorfuehrung
#   --laufordner PFAD    statt $XDG_RUNTIME_DIR/dss-vorfuehrung (Pfad des Sockets kurz halten)
#   --benutzerordner P   statt ~/.config/dons-streaming-studio (Symbole und Hintergrund)
#   --bin ORDNER         Ordner mit core/dss-core, cli/dss-cli, app/dss-app (Standard build/src)
#
# Exit-Code: 0 = erledigt, 1 = Fehler, 2 = falscher Aufruf.
set -u

REPO="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
ORDNER="$REPO/build/vorfuehrung"
LAUFORDNER="${XDG_RUNTIME_DIR:+$XDG_RUNTIME_DIR/dss-vorfuehrung}"
BENUTZER="${XDG_CONFIG_HOME:-$HOME/.config}/dons-streaming-studio"
BIN="$REPO/build/src"
CHAT=0
FARBE=0
DURCHLAUF=0
RUNDE=1
FEST=""
FENSTER=0
OHNE_NETZ=0
AUFRAEUMEN=0
PLATTFORM="beide"
ANZAHL=12
ABSTAND=""
PORT=8082
# Kennzeichen eines Ordners dieses Skripts: nur dann löscht --aufraeumen ihn
MARKE=".dss-vorfuehrung"
APP_DIR="dons-streaming-studio-entwicklung"

usage() {
    sed -n '2,43p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}

need_value() {
    [[ $2 -ge 2 ]] || { echo "FEHLER: $1 braucht einen Wert" >&2; usage; }
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --chat) CHAT=1; shift ;;
        --farbe) FARBE=1; shift ;;
        --alles) CHAT=1; FARBE=1; DURCHLAUF=1; shift ;;
        # Wert freiwillig: nur eine Zahl direkt danach gehört zu --durchlauf
        --durchlauf)
            DURCHLAUF=1
            if [[ $# -ge 2 && "$2" =~ ^[0-9]+$ ]]; then RUNDE="$2"; shift 2; else shift; fi ;;
        --fest) need_value "$1" $#; FEST="$2"; shift 2 ;;
        --fenster) FENSTER=1; shift ;;
        --ohne-netz) OHNE_NETZ=1; shift ;;
        --aufraeumen) AUFRAEUMEN=1; shift ;;
        --plattform) need_value "$1" $#; PLATTFORM="$2"; shift 2 ;;
        --anzahl) need_value "$1" $#; ANZAHL="$2"; shift 2 ;;
        --abstand) need_value "$1" $#; ABSTAND="$2"; shift 2 ;;
        --port) need_value "$1" $#; PORT="$2"; shift 2 ;;
        --ordner) need_value "$1" $#; ORDNER="$(readlink -m "$2")"; shift 2 ;;
        --laufordner) need_value "$1" $#; LAUFORDNER="$(readlink -m "$2")"; shift 2 ;;
        --benutzerordner) need_value "$1" $#; BENUTZER="$(readlink -m "$2")"; shift 2 ;;
        --bin) need_value "$1" $#; BIN="$(readlink -m "$2")"; shift 2 ;;
        -h|--help) usage ;;
        *) echo "FEHLER: unbekanntes Argument: $1" >&2; usage ;;
    esac
done

case "$PLATTFORM" in twitch|youtube|beide) ;; *) echo "FEHLER: --plattform twitch, youtube oder beide" >&2; exit 2 ;; esac
[[ "$PORT" =~ ^[0-9]+$ && $PORT -ge 1024 && $PORT -le 32767 && $PORT -ne 8080 && $PORT -ne 8081 ]] \
    || { echo "FEHLER: --port 1024 bis 32767, nicht 8080 oder 8081" >&2; exit 2; }
[[ "$ANZAHL" =~ ^[0-9]+$ ]] || { echo "FEHLER: --anzahl braucht eine Zahl" >&2; exit 2; }
[[ -z "$ABSTAND" || "$ABSTAND" =~ ^[0-9]+$ ]] || { echo "FEHLER: --abstand braucht eine Zahl" >&2; exit 2; }
RUNDE=$((10#$RUNDE)) # führende Null nicht oktal
[[ $RUNDE -ge 1 && $RUNDE -le 10 ]] || { echo "FEHLER: --durchlauf 1 bis 10 Minuten" >&2; exit 2; }
[[ -n "$LAUFORDNER" ]] || { echo "FEHLER: XDG_RUNTIME_DIR fehlt, --laufordner angeben" >&2; exit 2; }
# Form hier, Bereich und Schritte prüft dss-cli (validateReglerFixedHue)
[[ -z "$FEST" || "$FEST" =~ ^[0-9]+([.,][05])?$ ]] \
    || { echo "FEHLER: --fest braucht Grad 0 bis 359,5 in Schritten von 0,5" >&2; exit 2; }

CORE="$BIN/core/dss-core"
CLI="$BIN/cli/dss-cli"
APP="$BIN/app/dss-app"
ZUSTAND="$ORDNER/zustand"
SOCKET="$LAUFORDNER/$APP_DIR/kern.sock"
DATEN="$ORDNER/data/$APP_DIR"
KERN_INI="$ORDNER/config/$APP_DIR/kern.ini"

# Eigene Ordner für alle Programme dieses Skripts (nie die des Nutzers, Regel 18)
export XDG_CONFIG_HOME="$ORDNER/config"
export XDG_DATA_HOME="$ORDNER/data"
export XDG_CACHE_HOME="$ORDNER/cache"
export XDG_RUNTIME_DIR="$LAUFORDNER"

# PID aus ZUSTAND/NAME.pid, wenn der Prozess noch läuft und PROGRAMM ist (nie pgrep -f)
running_pid() {
    local file="$ZUSTAND/$1.pid" pid
    [[ -f "$file" ]] || return 1
    pid="$(< "$file")"
    [[ "$pid" =~ ^[0-9]+$ && -r "/proc/$pid/cmdline" ]] || return 1
    tr '\0' '\n' < "/proc/$pid/cmdline" | grep -qxF -- "$2" || return 1
    echo "$pid"
}

# Prozess NAME beenden: SIGTERM, bis 10 s warten, dann SIGKILL
stop_process() {
    local pid
    pid="$(running_pid "$1" "$2")" || { rm -f "$ZUSTAND/$1.pid"; return 0; }
    kill -TERM "$pid" 2> /dev/null
    for _ in $(seq 100); do
        [[ -d "/proc/$pid" ]] || break
        sleep 0.1
    done
    if [[ -d "/proc/$pid" ]]; then
        echo "WARNUNG: $1 beendet sich nicht, SIGKILL" >&2
        kill -KILL "$pid" 2> /dev/null
    fi
    rm -f "$ZUSTAND/$1.pid"
    echo "Beendet: $1"
}

# Programm in eigener Sitzung starten (läuft nach dem Skript weiter); PID nach ZUSTAND/NAME.pid
start_process() {
    local name="$1"; shift
    setsid sh -c 'echo $$ > "$1"; shift; exec "$@"' sh "$ZUSTAND/$name.pid" "$@" \
        > "$ORDNER/$name.log" 2>&1 < /dev/null &
    for _ in $(seq 50); do
        [[ -s "$ZUSTAND/$name.pid" ]] && return 0
        sleep 0.1
    done
    echo "FEHLER: $name startet nicht" >&2
    return 1
}

if [[ $AUFRAEUMEN -eq 1 ]]; then
    if [[ ! -e "$ORDNER" ]]; then
        echo "Nichts aufzuräumen: $ORDNER fehlt."
        exit 0
    fi
    if [[ ! -f "$ORDNER/$MARKE" ]]; then
        echo "FEHLER: $ORDNER ist kein Ordner der Vorführung ($MARKE fehlt), nichts gelöscht." >&2
        exit 1
    fi
    stop_process fenster "$APP"
    stop_process kern "$CORE"
    stop_process emotes "$REPO/scripts/vorfuehrung-stub.py"
    rm -rf -- "$ORDNER"
    [[ -f "$LAUFORDNER/$MARKE" ]] && rm -rf -- "$LAUFORDNER"
    echo "Aufgeräumt: $ORDNER und $LAUFORDNER gelöscht."
    exit 0
fi

for f in "$CORE" "$CLI"; do
    [[ -x "$f" ]] || { echo "FEHLER: $f fehlt. Zuerst bauen: scripts/bauen.sh" >&2; exit 1; }
done
if [[ -e "$ORDNER" && ! -f "$ORDNER/$MARKE" ]]; then
    echo "FEHLER: $ORDNER gibt es schon und ist kein Ordner der Vorführung." >&2
    exit 1
fi

# dss-cli für die Overlays (Datenordner, nur bei angehaltenem Kern) und für den laufenden Kern
cli_data() {
    "$CLI" --datenordner "$DATEN" "$@"
}
cli() {
    "$CLI" --verbindung "$SOCKET" "$@"
}

# --- Einrichten (nur beim ersten Aufruf) ---
if [[ ! -f "$ORDNER/$MARKE" ]]; then
    mkdir -p "$ORDNER" && touch "$ORDNER/$MARKE"
    mkdir -p "$ZUSTAND" "$DATEN" "$XDG_CACHE_HOME" "$(dirname "$KERN_INI")" || exit 1
    echo "Eigene Ordner: $ORDNER"

    # Symbole und Hintergrund aus dem Ordner des Nutzers kopieren (nur lesen)
    ZIEL="$XDG_CONFIG_HOME/dons-streaming-studio"
    mkdir -p "$ZIEL/symbole" "$ZIEL/hintergrund"
    for name in twitch-farbig.svg youtube-farbig.svg; do
        if [[ -f "$BENUTZER/symbole/$name" ]]; then
            cp -- "$BENUTZER/symbole/$name" "$ZIEL/symbole/"
            echo "Symbol kopiert: $name"
        else
            echo "Symbol fehlt: $BENUTZER/symbole/$name (Chat ohne Symbol dieser Plattform)"
        fi
    done
    for name in bild.jpg maske-wellen.png maske-glow.png; do
        if [[ -f "$BENUTZER/hintergrund/$name" ]]; then
            cp -- "$BENUTZER/hintergrund/$name" "$ZIEL/hintergrund/"
            echo "Hintergrund kopiert: $name"
        else
            echo "Hintergrund fehlt: $BENUTZER/hintergrund/$name"
        fi
    done

    # Einstellungen des Kerns: alle Verbindungen nach aussen aus
    cat > "$KERN_INI" << EOF
# Vorführung (scripts/vorfuehrung.sh): Twitch, YouTube, OBS und Kamera-Dienst aus
[overlay-server]
port=$PORT
[obs]
aktiv=nein
[twitch]
aktiv=nein
[youtube]
aktiv=nein
[kamera-dienst]
aktiv=nein
EOF

    # Overlays anlegen (dss-cli ändert Overlays nur bei angehaltenem Kern)
    cli_data overlay-neu "Vorführung Chat" 1920 1080 || exit 1
    cli_data quelle-neu vorfuehrung-chat --art chat > /dev/null || exit 1
    cli_data quelle-geometrie vorfuehrung-chat 1 1360 40 520 1000 0 > /dev/null || exit 1
    # P17 V2: zweiter Chat links daneben, neue Nachrichten oben (Eigenschaft unten)
    cli_data quelle-neu vorfuehrung-chat --art chat > /dev/null || exit 1
    cli_data quelle-geometrie vorfuehrung-chat 2 800 40 520 1000 0 > /dev/null || exit 1
    cli_data overlay-neu "Vorführung Hintergrund" 1920 1080 || exit 1
    cli_data quelle-neu vorfuehrung-hintergrund --art hintergrund > /dev/null || exit 1
    # P17 V2: Rahmen um Kamera (links oben) und Game-PiP (rechts oben), Bauchbinde links unten;
    # 48 px Abstand zum Rand, damit der Glow (24 px über den Kasten hinaus) im Bild bleibt
    cli_data overlay-neu "Vorführung Rahmen" 1920 1080 || exit 1
    for geometry in "1 48 48 1104 624" "2 1208 48 664 384" "3 48 952 600 80"; do
        cli_data quelle-neu vorfuehrung-rahmen --art farbflaeche > /dev/null || exit 1
        # shellcheck disable=SC2086 # NR X Y BREITE HOEHE als einzelne Wörter
        cli_data quelle-geometrie vorfuehrung-rahmen $geometry 0 > /dev/null || exit 1
    done
    # Namen und Eigenschaften, die dss-cli nicht setzt, direkt in den Overlay-Dateien (Format 7,
    # docs/06-overlay-format.md); der Kern läuft noch nicht und liest sie beim Start
    python3 - "$DATEN" << 'EOF' || exit 1
import glob, json, os, sys
data = sys.argv[1]
# Overlay → Quelle Nr. → (Name, Art, Eigenschaften der Art)
changes = {
    "Vorführung Chat": {2: ("Chat oben", "chat", {"newest_at": "top"})},
    "Vorführung Rahmen": {1: ("Rahmen Kamera", "color_area", {"glow": True}),
                          2: ("Rahmen Game", "color_area", {"glow": True}),
                          3: ("Bauchbinde", "color_area", {"shape": "fill"})},
}
for path in sorted(glob.glob(os.path.join(data, "overlays", "*.json"))):
    with open(path, encoding="utf-8") as f:
        o = json.load(f)
    if o.get("name") not in changes:
        continue
    for number, (name, kind, props) in changes.pop(o["name"]).items():
        source = o["sources"][number - 1]
        if source["kind"] != kind:
            sys.exit("FEHLER: %s, Quelle %d ist %s statt %s" % (o["name"], number, source["kind"], kind))
        source["name"] = name
        source[kind].update(props)
    # Atomar wie der Kern (temporäre Datei, dann umbenennen)
    with open(path + ".neu", "w", encoding="utf-8") as f:
        json.dump(o, f, ensure_ascii=False, indent=4)
        f.write("\n")
    os.replace(path + ".neu", path)
if changes:
    sys.exit("FEHLER: Overlays fehlen: %s" % ", ".join(sorted(changes)))
EOF
fi
mkdir -p -m 700 "$LAUFORDNER" "$(dirname "$SOCKET")" && chmod 700 "$LAUFORDNER" && touch "$LAUFORDNER/$MARKE" || exit 1

# --- Emote-Testserver und Kern ---
STUB_URL=""
if running_pid emotes "$REPO/scripts/vorfuehrung-stub.py" > /dev/null; then
    STUB_URL="http://127.0.0.1:$(< "$ZUSTAND/emotes.port")"
fi
if ! KERN_PID="$(running_pid kern "$CORE")"; then
    if [[ $OHNE_NETZ -eq 1 && -z "$STUB_URL" ]]; then
        rm -f "$ZUSTAND/emotes.port"
        start_process emotes python3 "$REPO/scripts/vorfuehrung-stub.py" --port-datei "$ZUSTAND/emotes.port" || exit 1
        for _ in $(seq 50); do
            [[ -s "$ZUSTAND/emotes.port" ]] && break
            sleep 0.1
        done
        [[ -s "$ZUSTAND/emotes.port" ]] || { echo "FEHLER: Emote-Testserver startet nicht:" >&2; cat "$ORDNER/emotes.log" >&2; exit 1; }
        STUB_URL="http://127.0.0.1:$(< "$ZUSTAND/emotes.port")"
        echo "Emote-Testserver: $STUB_URL"
    fi
    CORE_ARGS=(--vorfuehrung --datenordner "$DATEN" --einstellungen "$KERN_INI" --verbindung "$SOCKET"
               --einsatz-verbindung "$LAUFORDNER/einsatz-keiner.sock" --standardport "$PORT")
    [[ -n "$STUB_URL" ]] && CORE_ARGS+=(--emote-testserver "$STUB_URL")
    start_process kern "$CORE" "${CORE_ARGS[@]}" || exit 1
    READY=0
    for _ in $(seq 100); do
        if cli einstellungen 2> /dev/null | grep -qE '^Quelle +Kern$'; then
            READY=1
            break
        fi
        running_pid kern "$CORE" > /dev/null || break
        sleep 0.1
    done
    if [[ $READY -eq 0 ]]; then
        echo "FEHLER: Kern antwortet nicht. Protokoll ($ORDNER/kern.log):" >&2
        tail -n 30 "$ORDNER/kern.log" >&2
        exit 1
    fi
    echo "Kern läuft (--vorfuehrung$([[ -n "$STUB_URL" ]] && echo ", Emotes vom Testserver"))."
else
    echo "Kern läuft schon (PID $KERN_PID)."
    [[ $OHNE_NETZ -eq 1 && -z "$STUB_URL" ]] && echo "Hinweis: --ohne-netz gilt erst nach --aufraeumen (Kern lädt die echten Emotes)."
fi

# --- Adressen der Browserquellen (aus dem eigenen Datenordner, Token nur der Vorführung) ---
python3 - "$DATEN" "$PORT" << 'EOF'
import glob, json, os, sys
data, port = sys.argv[1], sys.argv[2]
with open(os.path.join(data, "tokens.json"), encoding="utf-8") as f:
    tokens = json.load(f)["tokens"]
for path in sorted(glob.glob(os.path.join(data, "overlays", "*.json"))):
    with open(path, encoding="utf-8") as f:
        o = json.load(f)
    if o.get("id") in tokens:
        print("Browserquelle «%s»: http://127.0.0.1:%s/o/%s/%s/" % (o["name"], port, o["address"], tokens[o["id"]]))
EOF

# --- Fenster ---
if [[ $FENSTER -eq 1 ]]; then
    if running_pid fenster "$APP" > /dev/null; then
        echo "Fenster läuft schon."
    elif [[ -z "${DISPLAY:-}" ]]; then
        echo "FEHLER: --fenster braucht eine X11-Sitzung (DISPLAY fehlt)" >&2
        exit 1
    elif [[ ! -x "$APP" ]]; then
        echo "FEHLER: $APP fehlt" >&2
        exit 1
    else
        # Eigene Einheit ohne Datei: startet nie den Kern-Dienst des Nutzers
        APP_ARGS=(--verbindung "$SOCKET" --einheit dss-vorfuehrung-ohne-dienst.service)
        [[ -n "$STUB_URL" ]] && APP_ARGS+=(--emote-server "$STUB_URL")
        start_process fenster "$APP" "${APP_ARGS[@]}" || exit 1
        echo "Fenster gestartet (eigenes XDG_CONFIG_HOME)."
    fi
fi

# --- Probeläufe ---
STATUS=0
if [[ $CHAT -eq 1 ]]; then
    echo "Probelauf Chat:"
    cli probelauf-chat --plattform "$PLATTFORM" --anzahl "$ANZAHL" --abstand "${ABSTAND:-1500}" || STATUS=1
fi
if [[ $FARBE -eq 1 ]]; then
    echo "Probelauf Farbwahl:"
    # P17 V2: Im Durchlauf und im Modus «Fest» (P17b) wirken Einlösungen nicht; zurück zu
    # «Kanalpunkte» (Runde und fester Farbton bleiben)
    if cli farbwahl | grep -Eq '^Modus: (automatisch|fest)'; then
        cli farbwahl-modus kanalpunkte || STATUS=1
    fi
    # Mehrere Farben, zuletzt Rot nach Violett (Übergang über den Rand der Farbleiste)
    for step in rot:2 gruen:3 blau:3 violett:5 rot:8; do
        cli probelauf-farbe "${step%%:*}" --anzahl "${step##*:}" --abstand "${ABSTAND:-1000}" || { STATUS=1; break; }
    done
    cli farbwahl || STATUS=1
fi
if [[ $DURCHLAUF -eq 1 ]]; then
    echo "Durchlauf:"
    cli farbwahl-modus automatisch --runde "$RUNDE" || STATUS=1
fi
if [[ -n "$FEST" ]]; then
    echo "Fest:"
    cli farbwahl-modus fest --farbton "$FEST" || STATUS=1
fi
[[ $STATUS -eq 0 ]] && echo "Beenden: $0 --aufraeumen"
exit $STATUS
