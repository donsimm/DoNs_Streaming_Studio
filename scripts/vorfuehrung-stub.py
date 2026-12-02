#!/usr/bin/env python3
"""Emote-Testserver für die Vorführung ohne Netz (P16 V2, Plan 4.6 und 11).

Aufruf: vorfuehrung-stub.py [--emotes ORDNER] [--port PORT] [--port-datei DATEI]

Lauscht nur auf 127.0.0.1 und beantwortet die Adressen von dss-core --emote-testserver
(ADRESSE/<Server>/<Pfad> statt https://<Server>/<Pfad>, wie EmoteEndpoints::testServer):
- globale Listen von BTTV, 7TV und FFZ aus ORDNER (Standard: tests/daten/emotes im Repo,
  eingefrorene Abrufe), Listen eines Kanals aus den *-kanal.json;
- Bilder der Emotes: selbst gemachte einfarbige PNG (Farbe aus dem Pfad), für animierte Emotes
  (laut Liste), FFZ «animated» und GIFs von Giphy ein GIF mit zwei Bildern. Keine fremden
  Emote-Bilder (wie tests/emotetestbilder.h).
Alles andere: 404. Schreibt den Port nach DATEI (oder auf stdout) und läuft bis SIGTERM.

Quellen: GIF89a https://www.w3.org/Graphics/GIF/spec-gif89a.txt, PNG https://www.w3.org/TR/png-3/
"""
import argparse
import hashlib
import json
import os
import signal
import struct
import sys
import urllib.parse
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (Server, Pfad der globalen Liste, Vorsilbe der Kanal-Liste, Datei global, Datei Kanal) wie
# emoteListUrl in src/common/emotes.cpp
LISTS = [
    ("api.betterttv.net", "/3/cached/emotes/global", "/3/cached/users/twitch/", "bttv-global.json", "bttv-kanal.json"),
    ("7tv.io", "/v3/emote-sets/global", "/v3/users/twitch/", "7tv-global.json", "7tv-kanal.json"),
    ("api.frankerfacez.com", "/v1/set/global", "/v1/room/id/", "ffz-global.json", "ffz-kanal.json"),
]
IMAGE_HOSTS = ("static-cdn.jtvnw.net", "cdn.betterttv.net", "cdn.7tv.app", "cdn.frankerfacez.com")


def png(width, height, rgb):
    """Einfarbiges PNG RGBA (PNG 3, Abschnitte 5.2, 11.2.1, 11.2.4)."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    row = b"\x00" + bytes((rgb[0], rgb[1], rgb[2], 255)) * width
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(row * height)) + chunk(b"IEND", b""))


def gif(frames):
    """GIF89a 112x56 mit Endlosschleife, je Bild (Farbe, Dauer in cs) einfarbig; Farben 0 rot,
    1 blau, 2 grün, 3 schwarz. Wie gifWithFrames in tests/emotetestbilder.h: vor je zwei Pixeln
    ein Clear-Code, so bleibt die Codebreite bei 3 Bit."""
    width, height, min_code, clear = 112, 56, 2, 4
    out = bytearray(b"GIF89a" + struct.pack("<HH", width, height) + b"\x81\x00\x00")
    out += b"\xff\x00\x00" b"\x00\x00\xff" b"\x00\xff\x00" b"\x00\x00\x00"
    out += b"\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00"
    for color, delay in frames:
        out += b"\x21\xf9\x04\x00" + struct.pack("<H", delay) + b"\x00\x00"
        out += b"\x2c" + struct.pack("<HHHH", 0, 0, width, height) + b"\x00"
        codes = [clear, color, color] * (width * height // 2) + [clear + 1]
        data = bytearray()
        acc = bits = 0
        for code in codes:
            acc |= code << bits
            bits += 3
            while bits >= 8:
                data.append(acc & 0xFF)
                acc >>= 8
                bits -= 8
        if bits:
            data.append(acc & 0xFF)
        out.append(min_code)
        for i in range(0, len(data), 255):
            out.append(len(data[i:i + 255]))
            out += data[i:i + 255]
        out.append(0)
    out.append(0x3B)
    return bytes(out)


def animated_ids(folder):
    """Kennungen der animierten Emotes aus den Listen von BTTV und 7TV."""
    ids = set()
    for name in ("bttv-global.json", "bttv-kanal.json"):
        try:
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                data = json.load(f)
        except (OSError, ValueError):
            continue
        entries = data if isinstance(data, list) else data.get("channelEmotes", []) + data.get("sharedEmotes", [])
        ids.update(e.get("id") for e in entries if isinstance(e, dict) and e.get("animated"))
    for name in ("7tv-global.json", "7tv-kanal.json"):
        try:
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                data = json.load(f)
        except (OSError, ValueError):
            continue
        emotes = data.get("emotes") or (data.get("emote_set") or {}).get("emotes") or []
        ids.update(e.get("id") for e in emotes if isinstance(e, dict) and (e.get("data") or {}).get("animated"))
    ids.discard(None)
    return ids


def make_handler(folder, animated):
    two_frames = gif([(0, 20), (1, 20)])

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def send(self, status, body, content_type):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "max-age=86400")
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            path = urllib.parse.unquote(urllib.parse.urlsplit(self.path).path)
            host, _, rest = path.lstrip("/").partition("/")
            rest = "/" + rest
            for server, global_path, channel_prefix, global_file, channel_file in LISTS:
                if host != server:
                    continue
                name = global_file if rest == global_path else channel_file if rest.startswith(channel_prefix) else None
                if name:
                    try:
                        with open(os.path.join(folder, name), "rb") as f:
                            return self.send(200, f.read(), "application/json")
                    except OSError:
                        break
            if host.endswith("giphy.com"):
                return self.send(200, two_frames, "image/gif")
            if host in IMAGE_HOSTS:
                parts = rest.split("/")
                emote_id = parts[2] if len(parts) > 2 else ""
                if "animated" in parts or (emote_id in animated and "1x_static.webp" not in parts
                                           and "static" not in parts):
                    return self.send(200, two_frames, "image/gif")
                digest = hashlib.sha256(path.encode()).digest()
                rgb = (64 + digest[0] % 192, 64 + digest[1] % 192, 64 + digest[2] % 192)
                return self.send(200, png(28, 28, rgb), "image/png")
            self.send(404, b"{}", "application/json")

    return Handler


def main():
    parser = argparse.ArgumentParser(description="Emote-Testserver für scripts/vorfuehrung.sh")
    parser.add_argument("--emotes", default=os.path.join(REPO, "tests", "daten", "emotes"))
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--port-datei")
    args = parser.parse_args()

    server = ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(args.emotes, animated_ids(args.emotes)))
    server.daemon_threads = True
    port = server.server_address[1]
    if args.port_datei:
        tmp = args.port_datei + ".neu"
        with open(tmp, "w") as f:
            f.write("%d\n" % port)
        os.replace(tmp, args.port_datei)
    else:
        print(port, flush=True)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    try:
        server.serve_forever()
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
