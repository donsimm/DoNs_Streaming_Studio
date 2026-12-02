# 02 – Umgebung (Zielsystem)

Stand: 2026-12-02 (YouTube und Ordner der Bilder, P16; davor 2026-11-17: Kamera-Dienst und Firewall des Streaming-PCs, P15; Pakete für den Ton, P12b, 2026-11-14; Streaming-PC und Netz sonst Stand 2026-11-08; Studio-PC Stand 2026-11-02). Die Werte des Studio-PCs wurden dort gemessen (Ausgaben des Nutzers im Terminal), ausser wo angegeben. Systemangaben beider Rechner führt `~/projekte/privat/it-system/SYSTEM.md`; hier steht, was das Studio braucht.

## Studio-PC

| Punkt | Wert |
|---|---|
| Betriebssystem | Debian GNU/Linux 13 (trixie) |
| Kernel | 6.12.113+deb13-amd64 (gemessen in P01 am 2026-11-02; am Morgen derselben Tages war 6.12.107 gemeldet) |
| Sitzung | X11 (`XDG_SESSION_TYPE=x11`), Xfce (Fenstermanager xfwm4) |
| CPU | Intel Core i7-4771 @ 3,50 GHz, 4 Kerne / 8 Threads, AVX, AVX2, SSE4.2 |
| RAM | 31 GiB nutzbar (32 GB DDR3) |
| Grafik | NVIDIA GeForce GTX 1660 SUPER (TU116), 6 GB; Treiber 550.163.01 (Debian, non-free), `nvidia-smi` zeigt CUDA 12.4 |
| Bildschirm | HDMI-0, 1920x1080 |
| Mainboard | ASUS Z87-A, BIOS-Modus Legacy (Angabe des Nutzers) |
| Datenträger | System `/dev/sda1` 42 GB, `/home` auf `/dev/sda6` 614 GB |
| Netz | Kabel, Heimnetz besteht seit 2026-11-03 (siehe «Netzwerk») |
| Python | 3.13.5 |
| GCC | 14.2.0 (Debian 14.2.0-19) |
| Git | 2.47.3 |
| Claude Code | aus dem apt-Repository (Kanal «stable»); am 2026-11-02 Version 2.1.309, aktuelle Version nicht festgehalten |

Nicht installiert (Stand der ersten Messung): `pip3`, `cmake`, `node`, `ffmpeg`. Seither installiert: `cmake` und `ffmpeg` (P01), die FFmpeg-Entwicklungspakete (P02), siehe unten. `pip3` und `node` sind weiterhin nicht installiert (nicht erneut geprüft).

## Paketversionen in Debian 13 (Installationskandidaten)

| Paket | Version |
|---|---|
| python3-pyqt6 | 6.9.0-2 |
| python3-pyqt6.qtwebengine | 6.9.0-1 |
| qt6-base-dev | 6.8.2+dfsg-9+deb13u2 |
| qt6-webengine-dev | 6.8.2+dfsg-4 |
| nvidia-driver | 550.163.01-2 (non-free) |
| nvidia-settings | 550.163.01-1 (contrib) |

Ob PyQt6 6.9.0 zusammen mit Qt 6.8.2 im Betrieb Probleme macht, ist nicht geprüft.

## Installierte Pakete zum Bauen und Testen

Liste und Einrichtung: `scripts/pakete.txt`, `scripts/einrichten.sh`. Gemessen am 2026-11-02 (P03) mit `LANG=C apt-cache policy <Paket>` und `dpkg-query -W -f='${Package} ${Version}\n' <Paket>`; installierte Version und Kandidat sind jeweils gleich.

| Paket | installiert | Herkunft |
|---|---|---|
| build-essential | 12.12 | war schon installiert |
| cmake | 3.31.6-2 | P01 |
| qt6-base-dev | 6.8.2+dfsg-9+deb13u2 | P01 (enthält auch Qt Test, `Qt6TestConfig.cmake`) |
| libavformat-dev | 7:7.1.5-0+deb13u1 | P02 |
| libavcodec-dev | 7:7.1.5-0+deb13u1 | P02 |
| libavutil-dev | 7:7.1.5-0+deb13u1 | P02 |
| libswscale-dev | 7:7.1.5-0+deb13u1 | P02 |
| qt6-svg-plugins | 6.8.2-3 | war schon installiert, in der Liste seit P05 |
| qt6-websockets-dev, libqt6websockets6 | 6.8.2-3 | P10c, installiert vom Nutzer |
| libswresample-dev | 7:7.1.5-0+deb13u1 | war schon installiert, in der Liste seit P12b (Ton der Videos dekodieren und auf 48 kHz Stereo umwandeln) |
| libpipewire-0.3-dev | 1.4.2-1 | P12b b1, installiert vom Nutzer (Ausgabe über `pw_stream`); zieht `libspa-0.2-dev` 1.4.2-1 mit |

Gemessen für P12b am 2026-11-12 in `/var/lib/dpkg/status` (Kommentar in `scripts/pakete.txt`). Zur Laufzeit braucht der Kern `libpipewire-0.3-0t64` 1.4.2-1 (installiert). Audio auf dem Studio-PC: PipeWire 1.4.2-1 mit `pipewire-pulse`, `pipewire-alsa` und `wireplumber`, Standard-Rate 48000, Quantum 1024 (21,3 ms), nicht verändert (Plan P12, «Wichtigste Befunde»). `scripts/tonpruefung.py` nutzt dazu die Werkzeuge aus `pipewire-bin` 1.4.2-1 (`pw-loopback`, `pw-cat`, `pw-dump`, `pw-cli`; installiert, nicht in der Liste).

Ebenfalls vorhanden, aber nicht in der Liste: `qt6-base-dev-tools` 6.8.2+dfsg-9+deb13u2 und `libqt6test6` 6.8.2+dfsg-9+deb13u2 (Abhängigkeiten von `qt6-base-dev`), `pkgconf` 1.8.1-4, `x11-utils` 7.7+7 (`xwininfo`, genutzt von der Startprüfung). Nicht weiterverfolgt, aber weiterhin installiert: `qt6-webengine-dev`, `qt6-multimedia-dev`, PyQt6. Nicht installiert: `xdotool`, `wmctrl`, `shellcheck`.

## Twitch: TLS und Adressen (P13)

Die Anbindung an Twitch ist die erste Verbindung des Kerns mit TLS (OBS läuft über `ws://` im Heimnetz). Kein neues Paket; benutzt werden, gelesen am 2026-11-09 in `/var/lib/dpkg/status` und `/usr/lib/x86_64-linux-gnu/qt6/plugins/tls/` (Plan `docs/archiv/prompts/P13-twitch.md`, Abschnitt 5):

| Paket oder Datei | Version |
|---|---|
| Qt Network (`qt6-base-dev`) mit `libqopensslbackend.so` | 6.8.2+dfsg-9+deb13u2 |
| `libssl3t64` | 3.5.7-1~deb13u3 |
| `ca-certificates` | 20250419+deb13u1 |
| `qt6-websockets-dev`, `libqt6websockets6` | 6.8.2-3 (seit P10c in `scripts/pakete.txt`) |

Nicht genommen: `qt6-networkauth-dev` 6.8.2-4 (der Gerätefluss `QOAuth2DeviceAuthorizationFlow` kommt erst mit Qt 6.9), Schlüsselbund (`libsecret`, F1 gilt), Twitch CLI (nicht in Debian). Ob TLS verfügbar ist, prüft der Kern beim Verbinden mit `QSslSocket::supportsSsl()` (`src/twitch/eventsubconnection.h`).

Adressen (ausgehend vom Studio-PC, nur HTTPS bzw. WSS, `src/twitch/twitchendpoints.h`):

| Zweck | Adresse |
|---|---|
| Anmeldung (Gerätecode, Token, Prüfen, Abmelden) | `https://id.twitch.tv/oauth2/…` |
| API (Helix: Abos, Streams, Senden in den Chat) | `https://api.twitch.tv/helix/…` |
| EventSub über WebSocket | `wss://eventsub.wss.twitch.tv/ws` (bei `session_reconnect` die `reconnect_url` von Twitch) |

Tests sprechen nie mit Twitch: `dss-core --twitch-testserver http://127.0.0.1:PORT` ersetzt alle drei Adressen; eine andere Adresse als `127.0.0.1` bricht den Start ab. Die echte Verbindung über TLS ist nicht geprüft (Handtest L2 in `docs/archiv/berichte/P13-bericht.md`).

## YouTube: Anmeldung und Adressen (P16)

Kein neues Paket (Qt Network, `systemd-creds` sind da). Der Kern liest den Live-Chat des aktiven Streams (nur lesen, Recht `https://www.googleapis.com/auth/youtube.readonly`). Schalter `DSS_CORE_YOUTUBE` (Standard ON), in `kern.ini` `[youtube] aktiv=nein` (Standard aus). Adressen (ausgehend vom Studio-PC, nur HTTPS, `src/youtube/youtubeendpoints.h`): `https://accounts.google.com` (Zustimmung), `https://oauth2.googleapis.com` (Token, Widerrufen), `https://www.googleapis.com/youtube/v3/…` (Kanal, Sendung, Live-Chat). Tests sprechen nie mit Google: `dss-core --youtube-testserver http://127.0.0.1:PORT` ersetzt alle Adressen, jede andere Adresse bricht den Start ab. Die echte Anmeldung ist nicht geprüft (kein Netz beim Bau); sie macht der Nutzer mit Lotse nach der Präsentation (N2).

**Anleitung zur Anmeldung** (macht der Nutzer; Schritte nach der Doku von Google, vor dem Gebrauch an der Quelle prüfen: https://developers.google.com/identity/protocols/oauth2/native-app, https://developers.google.com/youtube/v3/getting-started):
1. In der Google Cloud Console ein Projekt anlegen und die «YouTube Data API v3» aktivieren.
2. Den OAuth-Zustimmungsbildschirm einrichten (extern, das eigene Google-Konto als Testnutzer eintragen). Im Status «Testing» verfällt das Refresh-Token nach 7 Tagen (Punkt 144).
3. Einen OAuth-Client vom Typ «Desktop-App» anlegen. Das ergibt Client-ID und Client Secret. Ein Desktop-Client hat ein Secret, das nach Google nicht als geheim gilt; das Studio legt es trotzdem verschlüsselt ab.
4. Im Dialog «Einstellungen», Bereich «YouTube»: Client-ID und Client Secret eintragen, «Aktiv» setzen, «Anmelden». Das Fenster öffnet die Adresse der Zustimmung im Browser; Google leitet danach auf `http://127.0.0.1:<Port>/…` um, wo der Kern kurz lauscht (nur für diese Anmeldung, nur auf `127.0.0.1`, mit `state` und PKCE). Danach zeigt der Bereich den Kanal.
5. Token und Secret liegen verschlüsselt neben `kern.ini` (`youtube-token.cred`, `youtube-client-secret.cred`, Namen `dss-youtube-token` und `dss-youtube-client-secret`, `systemd-creds --user`); nie im Klartext (Regel 12). «Abmelden» widerruft das Token bei Google und löscht die Datei.
6. Der Live-Chat kommt, sobald ein aktiver Stream auf dem Kanal läuft (Suche beim Start, bei `twitch.stream_online` und alle 2 min). Das Kontingent (Standard 10 000 Einheiten je Tag, `kern.ini [youtube] kontingent`) zählt der Kern selbst in `youtube-kontingent.json` im Datenordner; bei 95 % hält er an und meldet es im Bereich «YouTube».

## Ordner des Nutzers für Chat und Hintergrund (P16)

Gehören dem Nutzer, werden nur gelesen und kommen nie ins Repo; beide Versionen (Einsatz und in Arbeit) lesen denselben Ordner:
- `~/.config/dons-streaming-studio/symbole/`: `twitch-farbig.svg`, `youtube-farbig.svg` (Plattform-Symbole der Chat-Quelle; fehlt eine Datei, steht kein Symbol).
- `~/.config/dons-streaming-studio/hintergrund/`: `bild.jpg` (JPEG), `maske-wellen.png`, `maske-glow.png` (PNG mit Alpha), höchstens 20 MiB und 8192 Pixel je Seite (`docs/08-kern-schnittstelle.md`, «Bilder des Nutzers»). Die Vorlage stammt aus dem Hintergrund des Lotse-Tools. Fehlt eine Datei oder ist sie ungültig, zeichnen beide Zeichner die Grundfarbe `#0d0b0a` und die Leiste.

Die Vorführung (`scripts/vorfuehrung.sh`) kopiert beides beim ersten Einrichten in ihren eigenen Ordner unter `build/vorfuehrung/`; nach einer Änderung zuerst `--aufraeumen`.

## Netzwerk

Stand 2026-11-03 (Angaben des Nutzers, Ausgabe von `ip -br addr && ip route` auf dem Studio-PC, 19:55). Die Adressen in diesem Abschnitt sind durch Beispieladressen aus `192.0.2.0/24` ersetzt (letztes Feld unverändert); die echten Adressen stehen in `~/projekte/privat/it-system/SYSTEM.md`:

| Angabe | Studio-PC |
|---|---|
| Netzwerkkarte | `enp3s0` (Kabel), `UP` |
| Adresse IPv4 | `192.0.2.9/24`, seit 2026-11-04 08:55 **fest auf dem Studio-PC eingetragen** (NetworkManager, Verbindung «Wired connection 1»: `ipv4.method manual`, Router `192.0.2.1`, Namensauflösung `192.0.2.1`; geprüft mit `ip route` → `proto static`, Ping zum Router 2 von 2, `getent hosts github.com`). Am Router weiter reserviert. Vorher per DHCP (Punkt 84). Rückgängig: `sudo nmcli connection modify "Wired connection 1" ipv4.method auto ipv4.addresses "" ipv4.gateway "" ipv4.dns ""` |
| Router (Standardroute) | `192.0.2.1` über `enp3s0` |
| IPv6 | öffentliche Adressen vorhanden (nicht im Repo festgehalten). Ob der Router eingehende IPv6-Verbindungen sperrt: nicht geprüft |
| USB-Tethering | nicht mehr vorhanden |

Streaming-PC (Ausgabe von `ip -br addr && ip route && ping -c 4 192.0.2.9` auf dem Streaming-PC, Angabe des Nutzers 2026-11-03, 19:59):

| Angabe | Streaming-PC |
|---|---|
| Netzwerkkarte | `eno2` (Kabel, Angabe des Nutzers), `UP`; `wlo1` (WLAN) `DOWN` |
| Adresse IPv4 | `192.0.2.116/24`, vom Router per DHCP, am Router fest reserviert (Angabe des Nutzers) |
| Router (Standardroute) | `192.0.2.1` über `eno2` |
| IPv6 | öffentliche Adressen vorhanden (nicht im Repo festgehalten) |
| Ping zum Studio-PC `192.0.2.9` | 4 von 4, 0 % Verlust, Zeit min/Mittel/max 0,139 / 0,313 / 0,582 ms, TTL 64 (gleiches Netz, kein Router dazwischen) |

## Streaming-PC (nicht Teil der Entwicklung)

Hardware laut Nutzer: Intel i9-14900KF, NVIDIA RTX 4090 mit 24 GB, 64 GB DDR5, ASUS ROG Maximus Z790 Dark Hero. Dort läuft das Haupt-OBS, das meist Browserquellen nutzt. Weitere Systemangaben: `~/projekte/privat/it-system/SYSTEM.md`.

Für das Studio wichtig, von Lotse per SSH lesend geprüft am 2026-11-08 (Bericht `~/.claude/lotse/berichte/pruefung-einrichtung-2026-11-08.md`, Teil C):

| Angabe | Wert |
|---|---|
| Betriebssystem | Nobara 44 KDE Plasma 6.7 (Wayland), neu installiert am 2026-11-21 (/home behalten); davor Nobara 44 GNOME seit 2026-11-08, vorher Zorin OS |
| Rechnername | `streaming-pc` (Beispiel) |
| Kernel | 7.3.4 (`7.3.4-202.nobara.fc44`, Stand 2026-11-21) |
| Grafik | RTX 4090, Treiber 620.70.06 (Stand 2026-11-21) |
| OBS | 32.2.2 (rpm) |
| obs-websocket | 5.7.4 auf Port 4455 (IPv4 und IPv6), mit Anmeldung, vom Studio-PC aus erreichbar |
| Firewall | Zone `FedoraWorkstation` auf `eno2`, offen nur `41641/udp`, die Dienste dhcpv6-client, mdns und samba-client sowie reiche Regeln (4455 nur vom Studio-PC, ssh aus dem Heimnetz, seit 2026-11-16 8093 nur vom Studio-PC); der Bereich 1025–65535 ist nicht mehr offen (Schritt 0 P15, 2026-11-15). Eine zweite aktive Zone `trusted` liegt auf `tailscale0` (P15 b6) |
| NDI-Plugin | DistroAV 6.2.1 als Paket (seit 2026-11-15, nach der Neuinstallation am 2026-11-21 wieder installiert) |

Zugang und Rechte: `CLAUDE.md`, «Umgebung».

### Kamera-Dienst (P15)

Von Lotse am Gerät geprüft in Schritt 0 (2026-11-15) und in der Prüfung a bis c (2026-11-16); Bericht `docs/archiv/berichte/P15-bericht.md`, Plan `docs/archiv/prompts/P15-kamera.md` («Ergebnis Schritt 0»). Schnittstelle: `docs/09-kamera-dienst.md`; Installation: `kamera-dienst/LIESMICH.md`.

| Angabe | Wert |
|---|---|
| Python | 3.14.8 (Nobara 44); der Dienst nutzt nur die Standardbibliothek, kein Paket nötig. Auf dem Studio-PC laufen die Tests des Dienstes mit Python 3.13.5 |
| Kameras | OBSBOT Tiny 2 (`3564:fef8`, Firmware `bcdDevice` 4.09) und Logitech C922 Pro Stream (`046d:085c`) über USB. `/dev/video*` gehört der Gruppe `video` mit ACL; der Benutzer ist nicht in der Gruppe, der Zugriff geht trotzdem. Die Blackmagic-Karte hat keine einstellbaren Werte und erscheint nicht in `status` (P15 b7). USB-Autosuspend stört nicht, keine udev-Regel nötig. `v4l2-ctl` ist seit 2026-11-16 installiert (`v4l-utils`, zum Auslesen) |
| Lampen | zwei Elgato Key Light Air, Firmware 1.0.3, HTTP auf Port 9123 |
| Dienst | Benutzerdienst `dss-kamera` (`~/.config/systemd/user/dss-kamera.service`, startet mit der Anmeldung), Programm `~/.local/opt/dss-kamera/`, Daten `~/.local/share/dss-kamera/` (Dateien: `docs/06-overlay-format.md`, «Kamera-Dienst»), Einstellungen `~/.config/dss-kamera/dienst.ini` (Lauschadressen, erlaubte Adressen, Port), Protokoll `journalctl --user -u dss-kamera`. Installiert und aktualisiert der Nutzer vom Studio-PC aus mit `kamera-dienst/installieren.sh <streaming-pc>`. **Stand:** Am 2026-11-17 von Lotse mit Freigabe des Nutzers installiert (Bericht P15, «Gerätetest, Teil Lotse»); davor nur eine Testinstanz (`~/dss-kamera-test/`, ohne Einheit) |
| Port | 8093 (TCP, nur IPv4); in Schritt 0 frei (`ss -ltn`). Nicht 4455 (obs-websocket) und nicht 8080/8081 (Overlay-Server) |
| Firewall-Regel | `sudo ~/.local/opt/dss-kamera/system-einrichten.sh <studio-pc>`: dauerhafte reiche Regel «IPv4 von `<studio-pc>` auf Port 8093/tcp annehmen» in der Zone der Schnittstelle, über die der Studio-PC erreicht wird (ohne `--zone` aus `ip route get <studio-pc>`, P15 b6; heute `FedoraWorkstation` auf `eno2`). Andere Absender trifft das Ziel der Zone. Eingerichtet vom Nutzer am 2026-11-16 mit `--zone FedoraWorkstation`; danach vom Studio-PC `200`, vom Streaming-PC über seine Heimnetz-Adresse `403` (Absenderprüfung). Von einem dritten Gerät aus **nicht geprüft** (N7) |
| cameractrls | `cameractrls` und `cameractrlsd` laufen nicht (Schritt 0). Sie dürfen nie gleichzeitig mit dem Dienst Werte oder XU-Befehle senden |

## Nicht geprüft

- Qt/PyQt6 per pip für Python 3.13 in passenden Versionen
- NDI-SDK: Lizenzbedingungen für die private Nutzung und Linux-Bezug
- Alphakanal von WebM in Qt Multimedia mit aktueller Version
- Leistung von Chromium-Darstellung und NDI-Codierung auf dem i7-4771 (NDI rechnet auf der CPU und hängt laut NDI-Dokumentation an CPU und Speicherbandbreite)

## Regeln für die Umgebung

- Entwicklung und Tests laufen auf diesem Gerät, in der Xfce-Sitzung.
- Pakete mit festen Versionen. Ein Einrichtungsskript im Repo baut die Umgebung wieder auf (kommt mit dem ersten Baustein).
- Ein Abbild der sauberen Installation (zum Beispiel mit Clonezilla): Der Nutzer verzichtet darauf (entschieden 2026-11-02). Die Umgebung wird stattdessen per Einrichtungsskript im Repo reproduzierbar gemacht.

## Bildschirmschoner und Sperre

Abgeschaltet am 2026-11-02 (Entscheid des Nutzers, Punkt 26 in `docs/archiv/04-erledigte-punkte.md`), damit Prüfungen mit Fenstern nicht von der Sperre unterbrochen werden. Nur für den Benutzer, keine Systemdateien geändert:

- `~/.config/autostart/light-locker.desktop` mit `Hidden=true`: light-locker startet nicht mehr (Autostart-Spezifikation, https://specifications.freedesktop.org/autostart-spec/latest/).
- `~/.config/autostart/bildschirmschoner-aus.desktop` mit `Exec=xset s off`: Bildschirmschoner von X11 bei jeder Anmeldung aus.
- Abschaltung des Bildschirms (DPMS) in der Energieverwaltung von Xfce war schon aus (`/xfce4-power-manager/dpms-enabled false`).

Geprüft nach Neustart: `xset q` zeigt `timeout: 0`, `pgrep light-locker` findet nichts. Rückgängig: beide Dateien löschen und neu anmelden.
