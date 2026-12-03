# 08 – Schnittstelle Kern–Fenster

Stand: 2026-12-03 (P17b-3: Version 26, eine Farbwahl für alles; P17b-1: Version 25, Modus «Fest» des Reglers; P17 G2 bis V3: Versionen 23 und 24, Chat-Laufrichtung, Durchlauf, Abschnitt «Farbfläche»; P16 G2 bis V3: Versionen 20 bis 22, Abschnitte «Chat-Quelle», «Anbindung an YouTube», «Hintergrund und Farbwahl»; 2026-11-17: P14 b3, t und d zusammengeführt, z1b, e2-2; P15 d2, e4, f1, f2a ohne neue Version). Version der Schnittstelle: **26** (seit P17b-3; davor 25 seit P17b-1, 25 enthält alles aus 24; seit P17: G2 brachte 23, B1 brachte 24; 24 enthält alles aus 23; davor seit P16 V1 22, Spur A brachte 21, Spur B 22). Massgebend ist der Code: Nachrichten in `src/common/protocol.h/.cpp` (Aktionssystem in `src/common/actionprotocol.h/.cpp`, Kern-Seite in `src/core/actionservice.cpp`, seit P14 b3; Kamera-Dienst in `src/common/cameraprotocol.h/.cpp`, Verbindung in `src/camera/`, seit P15 d2), Kern in `src/core/coreservice.cpp`, Ereignisfluss und Typenliste in `src/events/` (seit P13), Fenster-Seite in `src/common/coreclient.cpp`, verzögertes Speichern in `src/common/savescheduler.h/.cpp`, Overlay-Server in `src/server/`, Seite der Browserquelle in `web/`, Anbindung an OBS in `src/obs/`, Ton der Videos in `src/core/videoaudio.cpp`, `src/audio/` und `src/media/audiodecoder.cpp` (seit P12b). Tests: `tst_protocol` und `tst_aenderungen` (alle Nachrichten lesen und schreiben, Abweisungen, Zusammenfassen, ohne Qt Gui), `tst_kernverbindung` und `tst_bearbeiten` (Kern als eigener Prozess, Zusammenspiel, zwei Fenster, Neustart), `tst_kerneinstellungen` (kern.ini ohne Kern), `tst_medienliste` (`medien.json` ohne Kern, seit P10b), `tst_medien` (Medienliste, Videoformate und `dss-cli` mit Kern als eigenem Prozess), `tst_uebernehmen` (Übernehmen von Dateien im eigenen Thread), `tst_overlayserver` (Overlay-Server ohne Fenster), `tst_browserquelle` (Seite in Qt WebEngine über die Adresse im Heimnetz, Stufe 1), `tst_obsprotokoll`, `tst_obsverbindung`, `tst_obspasswort`, `tst_obsquellen` (Anbindung an OBS gegen einen Testserver auf `127.0.0.1`, seit P10c), `tst_tondecoder`, `tst_tonmischer` (ohne Gerät), `tst_tonausgang` (PipeWire mit einer virtuellen Senke), `tst_kernton` (Kern als eigener Prozess mit Ersatzausgang, seit P12b), `tst_ereignisfluss` (Fluss ohne Kern, seit P13), `tst_kernaktionen` (Aktionssystem mit Kern und `dss-cli` als eigenen Prozessen, seit P14 b3), `tst_zuschauerimport` (Zuschauer-Import ohne Kern, seit P14 z1b auch über Kern, `dss-cli` und `scripts/zuschauer-import.sh`), `tst_laufzustand` (Laufzustand, Platzhalter, Profilbilder gegen einen Testserver auf `127.0.0.1`, Kern und `dss-cli live…`, seit P14 d), `tst_kameradienst` (Verbindung zum Kamera-Dienst ohne Kern) und `tst_kernkamera` (Nachrichten, feste Liste, Kern und `dss-cli kamera-…` gegen den Kamera-Dienst in der Attrappe auf `127.0.0.1`, seit P15 d2); dazu `scripts/tonpruefung.py` (ganzer Weg Seite → Kern → PipeWire, unhörbar, nicht in `ctest`).

Seit P08 kann das Fenster über die Schnittstelle **ändern** (Abschnitt «Änderungen»). Jede Änderung geht als Nachricht an den Kern; nur der Kern schreibt Dateien (K-03). Der **Token** eines Overlays steht seit P10 nur in der Adresse der Browserquelle (`browser_source`), und die bekommt nur die Verbindung, die danach fragt; geändert wird er mit `new_token`. In Overlays, Listen und im Protokoll steht er nie (CLAUDE.md Regel 12).

### Version 26 (P17b-3)

Es gibt nur noch eine Farbwahl für alle Hintergründe und Farbflächen (Entscheid des Nutzers 2026-12-03): `changes.background` in `update_source` kennt `hue_mode` und `hue` nicht mehr (unbekanntes Feld, `invalid_message`), Overlays haben sie nicht mehr (Format 8, `docs/06-overlay-format.md`). `color_vote` und `event: hue` schicken `fixed_hue`, `fixed_from_hue` und `fixed_elapsed_ms` in jedem Modus (Pflicht, nie `null`): Der feste Farbton ist auch im Modus «Kanalpunkte» die Farbe, solange niemand gewählt hat (Abschnitt «Modus Fest»). Ein Fenster der Version 25 würde die Felder ausser bei `fixed` als Fehler werten. Darum stieg die Version.

### Version 25 (P17b-1)

Der Regler kennt den dritten Modus «Fest» (Abschnitt «Hintergrund und Farbwahl», «Modus Fest»). `color_mode` in `settings` und `update_settings` und `mode` in `color_vote` und `event: hue` nehmen dazu `fixed`; `settings` hat das Pflichtfeld `color_fixed_hue`, `update_settings` kennt es; `color_vote` und `event: hue` haben die Pflichtfelder `fixed_hue`, `fixed_from_hue` und `fixed_elapsed_ms` (ausser bei `fixed` `null`). Ein Fenster der Version 24 weist `fixed` ab und kennt die neuen Felder nicht, ein Fenster der Version 25 verlangt sie. Darum stieg die Version; 25 enthält alles aus 24.

### Version 24 (P17 B1)

Der Regler kann automatisch durch den Farbkreis laufen (Abschnitt «Hintergrund und Farbwahl», «Durchlauf»). `settings` hat die Pflichtfelder `color_mode` und `color_cycle_min`, `update_settings` kennt sie; `color_vote` hat die Pflichtfelder `mode`, `cycle_ms`, `anchor_hue`, `anchor_elapsed_ms`, `clock_ms` und `rewards_paused`, `event: hue` dieselben ohne `rewards_paused`. Ein Fenster der Version 23 zeigt den Durchlauf nicht, ein Kern der Version 23 kennt die neuen Felder in `update_settings` nicht, und ein Fenster der Version 24 verlangt die neuen Pflichtfelder. Darum stieg die Version. Spur B setzte gleich 24 (Plan P17, 8.2); 24 enthält alles aus 23.

### Version 23 (P17 G2)

Overlays kommen im Format 7 mit der Art `color_area` (Farbfläche) und dem Feld `chat.newest_at` (`docs/06-overlay-format.md`) in `overlay` und `overlay_changed`; ein Fenster der Version 22 würde ein solches Overlay als ungültig verwerfen. Neu ist die Änderung `add_color_area_source`, `update_source` kennt `changes.chat.newest_at` und das Objekt `changes.color_area` (Abschnitt «Änderungen»); ein Kern der Version 22 kennt sie nicht. Die Seite der Browserquelle lädt dazu `regler.js` und `farbflaeche.js`, und `event: hue` geht auch an Overlays mit Farbfläche (Abschnitt «Overlay-Server»). Darum stieg die Version.

### Version 22 (P16 B2)

Neu ist `background_files` (Kern → Fenster, Abschnitt «Hintergrund und Farbwahl»); ein Fenster der Version 20 kennt die Nachricht nicht. Die Seite bekommt die Bilder des Nutzers unter `…/hintergrund/` (Abschnitt «Overlay-Server»). Spur B setzt die Nummer gleich auf 22, 21 ist für Spur A vergeben (Plan P16, 3.1); nach dem Zusammenführen enthält 22 auch alles aus 21. Darum stieg die Version. Seit P16 B6 gibt es `color_vote` (Kern → Fenster, nach `hello` und bei jeder Änderung an alle), `color_vote_reset`, `color_rewards_create`, die Felder `color_vote_*` in `settings` und `update_settings` und für die Seite `event: hue`; seit P16 B7 kennt `update_source` das Objekt `changes.background` (Abschnitt «Hintergrund und Farbwahl»). Seit P16 V1 ist Spur A zusammengeführt: Ein Kern der Version 22 hat alles aus Version 21; der Probelauf Farbe (`dss-cli probelauf-farbe`) geht über `demo_event` aus P16 A9.

### Version 21 (P16 A5)

Neu ist `overlay_chat` (Kern → Fenster, Abschnitt «Chat-Quelle»): der fertige Stand jeder Chat-Quelle, nach `hello` und bei jeder Änderung an alle. Ein Fenster der Version 20 übergeht die Nachricht und zeigt keinen Chat; die Seite bekommt denselben Stand als `event: chat`. Darum stieg die Version. Seit P16 A8 kennt `update_source` das Objekt `changes.chat` (ein Kern der Version 20 weist es als unbekannt ab). Seit P16 A9 gibt es mit `dss-core --vorfuehrung` die Anfragen `demo_event` und `get_demo_emotes` (Antwort `demo_emotes`) und die Marke `demo` an Ereignissen (Abschnitt «Chat-Quelle», «Probelauf»). Seit P16 A12 gibt es `youtube_status` (nach `hello` und bei jeder Änderung an alle), `youtube_login_start`, `youtube_login_cancel`, `youtube_logout`, die Felder `youtube_*` in `settings` und `update_settings` und den echten Zustand in `connections.youtube` (Abschnitt «Anbindung an YouTube»).

### Version 20 (P16 G2)

Overlays kommen im Format 6 mit den Arten `chat` und `background` (`docs/06-overlay-format.md`) in `overlay` und `overlay_changed`; ein Fenster der Version 19 würde ein solches Overlay als ungültig verwerfen. Neu sind die Änderungen `add_chat_source` und `add_background_source` (Abschnitt «Änderungen»); ein Kern der Version 19 kennt sie nicht. Die Seite der Browserquelle lädt dazu `chat.js` und `hintergrund.js` (Abschnitt «Overlay-Server»). Darum stieg die Version.

### Version 19 (P15 d2)

Neu ist die Anbindung an den Kamera-Dienst auf dem Streaming-PC (Abschnitt «Kamera-Dienst»): nach `hello` und bei jeder Änderung `camera_service`, die Ereignisse des Dienstes als `camera_event`, die Anfrage `camera_call` mit der Antwort `camera_result`, in `settings` und `update_settings` die Felder `camera_enabled`, `camera_host`, `camera_port` (Abschnitt `[kamera-dienst]` in `kern.ini`) und auf dem Ereignisfluss `camera.state_changed` und `light.changed`. Ein Kern der Version 18 würde `camera_call` mit `unknown_type` beantworten, und `parseSettings` eines Fensters der Version 19 verlangt die neuen Pflichtfelder. Darum stieg die Version.

### Version 18 (P14 e2-2)

Neu ist die Anfrage `chat_send`: Das Fenster sendet als Bot oder als Kanal in den Chat (Abschnitt «Aktionen», «Chat senden aus dem Fenster»). Ein Kern der Version 17 kennt sie nicht und würde sie abweisen. Darum stieg die Version.

Ebenfalls in Version 18 (P14 e2-4b): `actions_status` hat das Feld `enabled` (Hauptschalter aus `aktionen.json`) in jedem Zustand, damit das Fenster bei `muted` den echten Stand zeigt.

### Version 17 (P14 z1b)

Neu ist der Zuschauer-Import aus Streamer.bot (Abschnitt «Aktionen», Plan P14 9.4): die Anfrage `viewer_import` und die Antwort `viewer_import_result`. Ein Kern der Version 16 würde die Anfrage mit `unknown_type` beantworten. Darum stieg die Version.

### Version 16 (P14 t und d)

P14 t und d entstanden parallel zu P13 und P14 b3 mit der vorläufigen Nummer 14. Beim Zusammenführen der Spuren bekamen P13 die 14 und P14 b3 die 15; die Änderungen von P14 t und d kamen als Letzte dazu und tragen darum die 16. Ein Kern oder Fenster der Version 15 kennt sie nicht.

`media_list` kennt die Art `audio` (Medienart «Ton»: `mp3`, `wav`, `ogg`, `m4a`) und das Pflichtfeld `files[].duration_ms`. Ein Fenster der Version 15 würde eine Medienliste mit einem Ton als ungültig verwerfen (unbekannte Art), und einer Medienliste eines Kerns der Version 15 fehlte das neue Pflichtfeld. Darum stieg die Version. Dazu kommt der Zweck `aktionen` (Töne des Chat-Bots, Abschnitt `[ton-aktionen]`) in `audio_outputs.routes`, `settings.audio_routes` und `update_settings.audio_routes`; die Felder bleiben dieselben.

Seit P14 d (gleiche Nummer): Laufzustand der Overlays (Abschnitt «Laufzustand»), neu `overlay_live` (nach `hello` und bei jeder Änderung an alle), `overlay_live_set` und `overlay_live_reset`. Ein Kern der Version 15 würde die Anfragen mit `unknown_type` beantworten. Der Overlay-Server hat dazu das Ereignis `live` und den Pfad `…/live/<name>`. Die Typen stehen in `src/common/overlaylive.h`, nicht in `protocol.h`.

### Version 15 (P14 b3)

Neu ist das Aktionssystem des Kerns (Abschnitt «Aktionen»): nach `hello` `actions_config` und `actions_status`, die Anfragen `actions_set_enabled` bis `test_event` und die Ereignisse `actions.run_started`, `actions.run_changed`, `actions.run_finished`. Ein Kern der Version 14 würde die Anfragen mit `unknown_type` beantworten. Darum stieg die Version.

### Version 14 (P13)

Neu ist der Ereignisfluss des Kerns (Punkt 92, Abschnitt «Ereignisfluss»): `subscribe_events`, `event_history`, `event` und `events_dropped`. Ereignisse gehen nur an Verbindungen, die sie bestellt haben; ein Fenster der Version 13 bestellt nicht und bekommt nichts. Ein Kern der Version 13 würde `subscribe_events` mit `unknown_type` beantworten. Darum stieg die Version.

Ebenfalls in Version 14 (P13, Commit 7, Abschnitt «Anbindung an Twitch»): `twitch_status`, `twitch_login_start`, `twitch_login_cancel`, `twitch_logout`; `settings` trägt zusätzlich `twitch_enabled`, `twitch_client_id` und `twitch_client_secret_set`, `update_settings` zusätzlich `twitch_enabled`, `twitch_client_id` und `twitch_client_secret`. `connections.twitch` zeigt den echten Zustand des Kanals.

### Version 13 (P12b b5)

`overlay` und `overlay_changed` tragen Overlays im Dateiformat 5 (Pflichtfelder `video.volume` und `video.muted`, `docs/06-overlay-format.md`), die ein Fenster der Version 12 als ungültig verwerfen würde. Dazu kommen die Felder `changes.video.volume` und `changes.video.muted` in `update_source` (ein Kern der Version 12 weist sie als unbekannt ab).

### Version 12 (P12b b3)

Neu ist der Ton der Videos (E-20, E-21): `audio_outputs` (Ausgänge von PipeWire und Zustand je Zweck, nach `hello` und bei jeder Änderung an alle), in `settings` die Felder `audio_routes`, `audio_offset_min_ms` und `audio_offset_max_ms`, in `update_settings` das Feld `audio_routes` (Abschnitt «Einstellungen»). Dem `settings` eines Kerns der Version 11 fehlten die neuen Pflichtfelder. Darum stieg die Version. Der Overlay-Server hat seit P12b b4 die Pfade `…/clock` und `…/events/<page>` und seit dem Rückfall nach M3 das Ereignis `obs_active` (Abschnitt «Overlay-Server»); das betrifft die Seite, nicht die Schnittstelle zum Fenster.

### Version 11 (P10c)

Neu ist die Anbindung an OBS (T-05, E-29): `obs_status` (Einzelheiten der Verbindung, nach `hello` und bei jeder Änderung an alle), `obs_sources` (Quellen in OBS je Overlay, ebenso), `obs_create_source` und `obs_add_to_scene`. `settings` trägt zusätzlich `obs_enabled`, `obs_host`, `obs_port` und `obs_password_set`, `update_settings` zusätzlich dieselben Werte und `obs_password` (Abschnitt «Einstellungen»). `connections.obs` zeigt seit P10c den echten Zustand. Neue Codes: `obs_not_connected`, `obs_name_taken`, `obs_source_missing`, `obs_timeout`. Ein Kern der Version 10 würde die neuen Anfragen mit `unknown_type` beantworten, und seinem `settings` fehlten die neuen Pflichtfelder. Darum stieg die Version.

### Version 10 (P10b)

Neu sind die Medienliste (E-28): `media_list` (Namen, Ordner, Grösse, Videoformat und Verwendung aller Dateien in `media/`, nach `hello` und nach jeder Änderung an alle), `get_media_list`, `import_progress` (Stand der laufenden Übernahmen, Punkt 73) und die Änderungen `add_media`, `rename_media`, `move_media`, `remove_media`, `create_media_folder`, `rename_media_folder`, `remove_media_folder`, `move_media_folder`, `set_media_folder_expanded` und `cancel_import`. `add_image_source` und `add_video_source` nehmen seit Version 10 auch einen Verweis `media/…` (aus dem Dock «Medien», nichts wird kopiert) und die Felder `center_x`, `center_y` und `insert_index` (Ablegen an der Mausstelle). Neue Codes: `canceled` und `in_use`. Ein Fenster der Version 9 kennt `media_list` nicht und übergeht sie; ein Kern der Version 9 würde `get_media_list` und die neuen Änderungen mit `unknown_type` beantworten, und das Dock «Medien» bliebe leer. Darum stieg die Version. Seit Version 10 trägt der Kern eine leere Adresse im Heimnetz innerhalb von 2 s ein (Punkt 85, Abschnitt «Einstellungen»); das ändert kein Feld.

### Version 9 (P10)

Neu ist `reset_settings` (ungültige `kern.ini` zurücksetzen, Punkt 77). Ein Kern der Version 8 würde sie mit `unknown_type` beantworten, und der Knopf «Auf Standardwerte zurücksetzen» im Dialog «Einstellungen» bliebe ohne Antwort. Seit Version 9 nimmt der Kern als Adresse im Heimnetz nur noch Adressen dieses PCs an (Punkt 78); das ändert kein Feld.

### Version 8 (P10)

Neu ist `server_status` (Zustand des Overlay-Servers, nach `hello` und bei jeder Änderung an alle). Das Fenster der Version 8 zeigt daraus «Port belegt», «Adresse fehlt» und «ungültige Adresse benutzt».

### Version 7 (P10)

Neu sind die Änderung `new_token` sowie `get_browser_source` und `browser_source` (Adresse der Browserquelle mit Token). Ein Kern der Version 6 würde sie mit `unknown_type` beantworten.

### Version 6 (P10)

`overlay` und `overlay_changed` tragen Overlays im Dateiformat 4 (Pflichtfeld `output`, E-24, `docs/06-overlay-format.md`), die ein Fenster der Version 5 als ungültig verwerfen würde; dazu das Feld `output` in `overlay_list` und die Änderung `set_overlay_output`.

### Version 5 (P10-vor)

Die Version stieg von 4 auf 5 wegen der neuen Nachrichten `get_settings`, `settings` und `update_settings` (Abschnitt «Einstellungen»). Ein Kern der Version 4 würde `get_settings` mit `unknown_type` beantworten, und das Fenster der Version 5 erwartet die Einstellungen für den Dialog «Werkzeuge → Einstellungen …». Die übrigen Nachrichten sind unverändert. Neu ist auch, dass `change_result` für Änderungen mit einer neuen Datei später kommen kann und andere Nachrichten in der Zwischenzeit beantwortet werden (Abschnitt «Übernehmen von Dateien»); das ändert kein Feld.

### Version 4 (P09b)

Die Version stieg von 3 auf 4, weil `overlay` und `overlay_changed` jetzt Overlays im Dateiformat 3 tragen (Pflichtfelder `flip_horizontal` und `flip_vertical` je Quelle, `docs/06-overlay-format.md`), die ein Fenster der Version 3 als ungültig verwerfen würde. Dazu kommen das Pflichtfeld `media_sizes` in `overlay` und `overlay_changed` (Originalgrösse der Dateien) und die Felder `changes.flip_horizontal` und `changes.flip_vertical` in `update_source` (ein Kern der Version 3 weist sie als unbekannt ab).

### Version 3 (P09)

Die Version stieg von 2 auf 3, weil `overlay` und `overlay_changed` jetzt Overlays im Dateiformat 2 tragen (Pflichtfeld `video.hold_at_end`, `docs/06-overlay-format.md`), die ein Fenster der Version 2 als ungültig verwerfen würde. Dazu kommen die Änderung `set_overlay_size` (ein Kern der Version 2 antwortet `unknown_type`), das Feld `changes.video.hold_at_end`, das Feld `data_dir` im `hello` des Kerns und das Feld `warning` in `change_result`.

### Version 2 (P08)

Die Version stieg von 1 auf 2, weil sich `overlay_list` so geändert hat, dass ein Fenster der Version 1 die Nachricht als ungültig verwerfen würde (Feld `entries` mit Ordnern statt `overlays`, Reihenfolge der Liste statt nach Name). Dazu kommen die Änderungen, `change_result`, `get_fonts` und `font_list`, die ein Kern der Version 1 mit `unknown_type` beantworten würde. Die Regel «unbekannte Felder werden übergangen» reicht dafür nicht, weil Pflichtfelder wegfallen. Fenster und Kern werden immer zusammen gebaut; eine abweichende Version meldet das `hello` (unten, Ablauf Punkte 2 und 3).

## Verbindung

| Punkt | Festlegung |
|---|---|
| Art | Unix-Socket (`QLocalServer` / `QLocalSocket`), Datenstrom (`SOCK_STREAM`), kein Netzwerk |
| Pfad | Version im Einsatz: `$XDG_RUNTIME_DIR/dons-streaming-studio/kern.sock`, auf dem Studio-PC `/run/user/1000/dons-streaming-studio/kern.sock`. Version in Arbeit (Bau aus dem Repo, seit P10a): `$XDG_RUNTIME_DIR/dons-streaming-studio-entwicklung/kern.sock`. Anderer Pfad: `dss-core --verbindung PFAD`, `dss-app --verbindung PFAD` |
| Länge des Pfads | höchstens 107 Byte (`sun_path` hat 108 Byte mit abschliessender Null, unix(7)); sonst startet der Kern nicht und nennt den Grund |
| Zugriff | Ordner mit Rechten 0700, Socket mit `QLocalServer::UserAccessOption` (nur derselbe Benutzer). `XDG_RUNTIME_DIR` selbst hat 0700 |
| Mehrere Fenster | erlaubt; jedes bekommt alle Nachrichten an «alle» |
| Übrig gebliebener Socket | Findet der Kern beim Start eine Socket-Datei, verbindet er sich probehalber (500 ms). Antwortet dort ein Kern, beendet er sich mit Exit-Code 3; sonst entfernt er die Datei und öffnet sie neu |

Quellen: https://doc.qt.io/qt-6.8/qlocalserver.html (`SocketOption`, `removeServer`), https://doc.qt.io/qt-6.8/qlocalsocket.html, https://man7.org/linux/man-pages/man7/unix.7.html, https://doc.qt.io/qt-6.8/qstandardpaths.html (`RuntimeLocation`).

## Format

- Jede Nachricht ist **ein JSON-Objekt in einer Zeile** (UTF-8, kompakt), abgeschlossen mit `\n` (Byte 0x0A). Zeilenwechsel in Texten stehen im JSON als `\n` (zwei Zeichen), nie als Byte 0x0A.
- Jede Nachricht hat das Feld `type` (Text). Die übrigen Felder hängen vom Typ ab.
- Eine Zeile darf höchstens 16 MiB (16 777 216 Byte) lang sein. Eine längere Zeile beendet die Verbindung (Kern schickt vorher `error` mit `message_too_long`).
- **Pflichtfelder** müssen vorhanden sein und den richtigen Typ haben, sonst ist die Nachricht ungültig. **Unbekannte Felder** werden übergangen; so lassen sich später Felder ergänzen, ohne die Version zu erhöhen. Eine Änderung, die alte Gegenstellen falsch verstehen würden, erhöht die Version. Ausnahme: Im Objekt `changes` von `update_source` ist ein unbekanntes Feld ein Fehler, damit kein Tippfehler still verloren geht.
- Kennungen (`id`) sind UUID in Kleinbuchstaben ohne Klammern, wie in der Overlay-Datei.
- Zahlen: JSON-Zahlen. «ganze Zahl» heisst ohne Nachkommastellen.

## Ablauf

```
Fenster                                 Kern
   | ---- verbindet ---------------------> |
   | <--- hello (Kern) ------------------- |   sofort nach dem Verbinden
   | ---- hello (Fenster) ---------------> |   sofort nach dem Verbinden
   | <--- overlay_list ------------------- |   Antwort auf hello
   | <--- media_list --------------------- |   seit Version 10 (P10b)
   | <--- import_progress ---------------- |   nur wenn gerade etwas übernommen wird
   | <--- connections -------------------- |
   | <--- server_status ------------------ |   seit Version 8 (P10)
   | <--- obs_status --------------------- |   seit Version 11 (P10c)
   | <--- obs_sources -------------------- |   seit Version 11 (P10c)
   | <--- audio_outputs ------------------ |   seit Version 12 (P12b)
   | <--- camera_service ----------------- |   seit Version 19 (P15 d2)
   | <--- overlay_live ------------------- |   seit Version 16 (P14 d)
   | <--- overlay_chat ------------------- |   seit Version 21 (P16 A5)
   | <--- stats (letzte Messung) --------- |
   | <--- stats ------------------------- |   einmal pro Sekunde
   | ---- get_overlay {id} --------------> |
   | <--- overlay {overlay} -------------- |
   |                ...                    |
   | <--- overlay_changed {overlay} ------ |   bei jeder Änderung, an alle Fenster
   | <--- overlay_removed {id} ----------- |   an alle Fenster
   | <--- overlay_list ------------------- |   nach Änderungen, an alle Fenster
   |                ...                    |
   | ---- update_source {request_id 7} --> |   Änderung (P08)
   | <--- overlay_changed {overlay} ------ |   an alle Fenster, auch an dieses
   | <--- change_result {request_id 7} --- |   nur an dieses Fenster, zuletzt
   |                ...                    |
   | ---- add_media {request_id 11} -----> |   seit Version 10 (P10b)
   | <--- import_progress ---------------- |   an alle, höchstens alle 200 ms
   | <--- media_list --------------------- |   an alle, wenn fertig
   | <--- change_result {request_id 11} -- |   nur an dieses Fenster
   | <--- import_progress {imports []} --- |   an alle, keine Übernahme mehr
   |                ...                    |
   | ---- get_fonts ---------------------> |
   | <--- font_list ---------------------- |
   |                ...                    |
   | ---- get_settings ------------------> |   seit Version 5 (P10-vor)
   | <--- settings ----------------------- |
   | ---- update_settings {request_id 9} > |
   | <--- settings ----------------------- |   an alle Fenster, wenn geändert
   | <--- change_result {request_id 9} --- |   nur an dieses Fenster, zuletzt
   |                ...                    |
   | ---- get_browser_source {id} -------> |   seit Version 7 (P10)
   | <--- browser_source {url} ----------- |   nur an dieses Fenster, auch später von selbst
   |                ...                    |
   | ---- obs_create_source {request_id 12}> |   seit Version 11 (P10c)
   | <--- obs_sources -------------------- |   an alle
   | <--- change_result {request_id 12} -- |   nur an dieses Fenster, Antwort kann dauern
   |                ...                    |
   | ---- quit_request ------------------> |   normales Schliessen des Fensters
   | <--- quit_reply {accepted} ---------- |
   | ---- trennt -------------------------X|
```

1. Beide Seiten schicken ihr `hello` sofort nach dem Verbinden, ohne auf die andere zu warten.
2. Das Fenster gilt als verbunden, sobald das `hello` des Kerns mit `protocol_version` = 26 da ist. Bei einer anderen Version trennt das Fenster und zeigt «Kern hat Schnittstelle Version X, das Fenster kennt Version 26».
3. Der Kern prüft das `hello` des Fensters. Bei einer anderen Version schickt er `error` mit `protocol_version` und trennt. Andere Nachrichten vor dem `hello` beantwortet er mit `error` `hello_missing` und übergeht sie.
4. Nach dem `hello` schickt der Kern `overlay_list`, `media_list` (seit Version 10; hat sie sich seit der letzten geändert, zum Beispiel weil eine Datei in `media/` fehlt, an alle), `import_progress` (nur während einer Übernahme), `connections`, `server_status`, `obs_status`, `obs_sources` (beide seit Version 11), `audio_outputs` (seit Version 12), `camera_service` (seit Version 19, P15 d2), `actions_config` und `actions_status` (seit Version 15, P14 b3), `overlay_live` (seit Version 16, P14 d), `overlay_chat` (seit Version 21, P16 A5) und, falls schon gemessen, die letzte `stats`.
5. Danach schickt der Kern jede Sekunde `stats`, bei Änderungen `overlay_changed`, `overlay_removed`, `overlay_list`, `media_list` (wenn sich die Medienliste geändert hat, auch durch eine Änderung an einem Overlay: «verwendet in»), `import_progress` und (wenn eine neue Schriftdatei dazukam) `font_list` an **alle** begrüssten Verbindungen.
6. Unbekannte Typen: Der Kern antwortet mit `error` `unknown_type`. Das Fenster übergeht unbekannte Typen (Protokollzeile).
7. Verbindung getrennt: Der Kern vergisst die Verbindung. Das Fenster leert alle Daten vom Kern (Docks leer, Werte «–», Verbindungsknöpfe grau), zeigt «Kern-Dienst: nicht verbunden» und versucht es alle 2 s wieder.

### Verteilen von Änderungen (K-02)

Bei jeder Änderung schickt der Kern das **ganze** geänderte Overlay (`overlay_changed`) an alle Fenster, auch an solche, die es nie angefragt haben. Eine Änderung entsteht durch eine Änderungsnachricht eines Fensters (Abschnitt «Änderungen») oder wenn der Kern den Datenordner neu lädt (SIGHUP, zum Beispiel `systemctl --user reload dss-core.service`). In beiden Fällen vergleicht er jedes Overlay und die Liste mit dem Stand vorher und schickt in dieser Reihenfolge

- `overlay_changed` für jedes neue oder geänderte Overlay,
- `overlay_removed` für jedes Overlay, das es nicht mehr gibt,
- einmal `overlay_list`, wenn sich die Liste geändert hat (Reihenfolge, Ordner, Name, Adresse, Auflösung oder Anzahl Quellen eines Overlays).

Vor dem Neuladen speichert der Kern noch nicht gespeicherte Änderungen (Abschnitt «Speichern»). Waren die Schriften schon geladen, lädt er sie danach neu und schickt `font_list` an alle.

### Beenden (Entscheid 1 in P07)

- **Normales Schliessen** des Fensters (Datei → Beenden, Schliessknopf, SIGTERM/SIGINT an `dss-app`): Das Fenster schickt `quit_request`, wartet höchstens 1 s auf `quit_reply` und trennt. Der Kern zählt die **anderen** begrüssten Verbindungen mit `program` = `dss-app`. Sind es 0, antwortet er `accepted: true` und beendet sich mit Exit-Code 0 (systemd startet ihn dann nicht neu). Sonst antwortet er `accepted: false` und läuft weiter. Verbindungen anderer Programme (Tests, später Werkzeuge) zählen nicht.
- **Absturz des Fensters** (`kill -9`): Die Verbindung bricht ab, der Kern läuft weiter.
- **Absturz des Kerns**: systemd startet ihn nach 1 s neu (`Restart=on-failure`, `RestartSec=1s`); die Fenster verbinden sich von selbst wieder.

## Nachrichten Kern → Fenster

### `hello`

| Feld | Typ | Inhalt |
|---|---|---|
| `type` | Text | `hello` |
| `program` | Text | `dss-core` |
| `version` | Text | Version des Kerns, zum Beispiel `0.1.0` (aus `CMakeLists.txt`) |
| `protocol_version` | ganze Zahl ab 1 | Version der Schnittstelle, heute `17` |
| `data_dir` | Text, nicht immer da | seit Version 3 nur vom Kern: Datenordner als absoluter Pfad. Das Fenster liest dort die Dateien der Quellen (`media/…`) für den Zeichner der Leinwand; es schreibt nie hinein (K-03) |

```json
{"data_dir":"/home/benutzer/.local/share/dons-streaming-studio","program":"dss-core","protocol_version":17,"type":"hello","version":"0.1.0"}
```

### `overlay_list`

Liste aller geladenen Overlays **in der Reihenfolge der Liste** mit Ordnern (eine Ebene), wie sie in `<Datenordner>/liste.json` steht (`docs/06-overlay-format.md`, Abschnitt «Liste»). Geändert in Version 2 (vorher flache Liste nach Name).

| Feld | Typ | Inhalt |
|---|---|---|
| `entries` | Liste | Einträge der obersten Ebene, 0 oder mehr |
| `entries[].kind` | Text | `overlay` oder `folder` |
| `entries[].overlay` | Objekt | bei `overlay`: Eintrag eines Overlays (unten) |
| `entries[].id` | Text | bei `folder`: Kennung des Ordners |
| `entries[].name` | Text | bei `folder`: Name des Ordners |
| `entries[].expanded` | true/false | bei `folder`: aufgeklappt |
| `entries[].overlays` | Liste | bei `folder`: Einträge der Overlays im Ordner, 0 oder mehr |
| `list_error` | Text oder `null` | Meldung, wenn `liste.json` nicht gelesen werden konnte; die Liste steht dann nach Name, Änderungen an Reihenfolge und Ordnern werden abgewiesen (`rejected`), bis die Datei von Hand repariert ist. Anlegen, Kopieren und Löschen von Overlays gehen weiter |

Eintrag eines Overlays:

| Feld | Typ | Inhalt |
|---|---|---|
| `id` | Text | Kennung |
| `name` | Text | Name |
| `address` | Text | Adresse der Browserquelle |
| `width`, `height` | ganze Zahl | Auflösung (1 bis 7680 bzw. 1 bis 4320) |
| `source_count` | ganze Zahl ab 0 | Anzahl Quellen |
| `output` | true/false | seit Version 6 (P10, E-24): Ausgabe ein (Browserquelle zeigt das Overlay) oder aus (leer, durchsichtig) |

Jedes Overlay steht genau einmal in der Liste; jede Kennung (Overlay und Ordner) kommt nur einmal vor. Sonst ist die Nachricht ungültig.

```json
{"entries":[{"expanded":true,"id":"70fcf543-5e55-4028-ace3-1ddfed919ce5","kind":"folder","name":"Szenen","overlays":[{"address":"ueberblick-start","height":1080,"id":"9adf79a8-1420-4d18-94b1-d780afba49d8","name":"Überblick Start","output":true,"source_count":0,"width":1920}]}],"list_error":null,"type":"overlay_list"}
```

### `overlay` und `overlay_changed`

Ein ganzes Overlay. `overlay` ist die Antwort auf `get_overlay`, `overlay_changed` geht bei einer Änderung an alle.

| Feld | Typ | Inhalt |
|---|---|---|
| `overlay` | Objekt | Overlay **im Format der Overlay-Datei** (`docs/06-overlay-format.md`), mit allen Feldern einschliesslich `format_version`; gelesen wird es genauso streng wie die Datei. **Ohne Token.** |
| `media_sizes` | Objekt | seit Version 4 (P09b), Pflicht, darf leer sein: Originalgrösse der Bild- und Videodateien des Overlays, Schlüssel = Verweis `media/…`, Wert = `{"width": …, "height": …}` (ganze Pixel ab 1). Bild: so, wie es angezeigt wird (mit EXIF-Ausrichtung, 5 bis 8 vertauscht), Video: Grösse des ersten Bildes. Fehlt eine Datei darin, ist ihre Grösse nicht lesbar (oder der Kern ist ohne `DSS_MEDIA_SIZE` gebaut). Das Fenster braucht sie für das Seitenverhältnis an den Ecken, «Transformation zurücksetzen» und «Auf Leinwand einpassen» (P09b, Entscheide 3 und 5). Der Kern liest jede Datei einmal (die Dateien in `media/` sind nach Inhalt benannt und ändern sich nicht) |

```json
{"media_sizes":{"media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png":{"height":256,"width":256}},"overlay":{"address":"test-eins","format_version":3,"height":720,"id":"7be08f35-6885-4a95-9c32-939c45a688ea","name":"Test Eins","sources":[{"flip_horizontal":true,"flip_vertical":false,"height":720,"id":"0c1d2b7e-8a43-4c1e-9d47-1b5e6f3a2c90","image":{"file":"media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png"},"kind":"image","name":"bild1.png","rotation":0,"visible":true,"width":1280,"x":0,"y":0}],"width":1280},"type":"overlay"}
```

### `overlay_removed`

| Feld | Typ | Inhalt |
|---|---|---|
| `id` | Text | Kennung des Overlays, das es nicht mehr gibt |

```json
{"id":"7be08f35-6885-4a95-9c32-939c45a688ea","type":"overlay_removed"}
```

### `change_result`

Antwort auf eine Änderung, **nur** an das Fenster, das sie geschickt hat, und immer **nach** den Nachrichten an alle, die die Änderung auslöst. Kommt `change_result`, hat das Fenster den neuen Zustand also schon.

| Feld | Typ | Inhalt |
|---|---|---|
| `request_id` | ganze Zahl | `request_id` der Änderung |
| `ok` | true/false | `true`: übernommen |
| `id` | Text oder `null` | Kennung des neu angelegten Overlays, Ordners oder der neuen Quelle (`create_overlay`, `copy_overlay`, `create_folder`, `add_*_source`), sonst `null` |
| `code` | Text oder `null` | bei `ok: false` der Fehlercode (`invalid_message`, `unknown_overlay`, `unknown_source`, `unknown_folder`, `rejected`), sonst `null` |
| `message` | Text oder `null` | bei `ok: false` die Meldung auf Deutsch; das Fenster zeigt sie in der Statuszeile (Antworten auf `update_settings` und `reset_settings` seit P10 nur im Dialog «Einstellungen», Punkt 76). Sonst `null` |
| `warning` | Text oder `null` | seit Version 3: bei `ok: true` ein Hinweis, den das Fenster in der Statuszeile zeigt, zum Beispiel «Grösse von «bild.png» nicht lesbar (…), die Quelle bekommt die Grösse des Overlays 1920x1080.» Sonst `null` |

```json
{"code":null,"id":"9adf79a8-1420-4d18-94b1-d780afba49d8","message":null,"ok":true,"request_id":1,"type":"change_result","warning":null}
{"code":"rejected","id":null,"message":"Drehung 3600 ungültig, erlaubt sind 0 bis 3599 Zehntelgrad.","ok":false,"request_id":6,"type":"change_result","warning":null}
{"code":"invalid_message","id":null,"message":"Feld changes.breite ist unbekannt","ok":false,"request_id":7,"type":"change_result","warning":null}
```

### `browser_source` (seit Version 7, P10)

Adresse der Browserquelle des Overlays, nach dem das Fenster mit `get_browser_source` gefragt hat, **nur an diese Verbindung**. Der Kern schickt sie danach von selbst neu, wenn sie sich ändert (neuer Token, neuer Name mit neuer Adresse, neuer Port, neue Adresse im Heimnetz, Overlay gelöscht), auch nach dem Wiederverbinden (der `CoreClient` fragt nach `hello` erneut). Genau eines von `url` und `problem` ist gesetzt.

| Feld | Typ | Inhalt |
|---|---|---|
| `overlay_id` | Text | Kennung des Overlays |
| `url` | Text oder `null` | `http://<Adresse im Heimnetz>:<Port>/o/<adresse>/<token>/` (Abschnitt «Overlay-Server») |
| `problem` | Text oder `null` | warum es keine Adresse gibt: «Kein Overlay mit dieser Kennung.», «Das Overlay hat keinen Token. «Neuer Token» erzeugt einen.», «Der Kern hat keine Einstellungen.», «Keine Adresse im Heimnetz eingestellt (Dialog «Einstellungen»).» |

```json
{"overlay_id":"58de1c10-461d-43b7-bbeb-80532319b618","problem":null,"type":"browser_source","url":"http://192.0.2.9:24901/o/test-szene/<token>/"}
```

(aufgezeichnet am 2026-11-04 mit einem Kern mit eigenem Datenordner und Port 24901; Token hier ersetzt.)

### `server_status` (seit Version 8, P10)

Zustand des Overlay-Servers, nach dem `hello` und bei jeder Änderung an **alle** begrüssten Verbindungen.

| Feld | Typ | Inhalt |
|---|---|---|
| `enabled` | true/false | `false`, wenn der Kern ohne Server gebaut ist (`DSS_CORE_OVERLAY_SERVER=OFF`) |
| `listening` | Liste von Text | wo der Server lauscht, zum Beispiel `127.0.0.1:8081` |
| `problems` | Liste von Text | Meldungen auf Deutsch: Port belegt (mit dem Programm, Abschnitt «Overlay-Server»), Adresse im Heimnetz fehlt oder ist gerade nicht vorhanden, Lauschen fehlgeschlagen |
| `invalid_use` | Text oder `null` | Hinweis, dass eine Browserquelle eine ungültige Adresse benutzt (30 s lang nach der letzten solchen Anfrage), ohne Token: «Eine Browserquelle (192.0.2.116) benutzt eine ungültige Adresse (/o/szene/…). In OBS die Adresse aus «Kopieren» im Dock «Steuerung» eintragen.» |
| `pages` | Objekt | verbundene Seiten je Overlay: Schlüssel Kennung, Wert Anzahl (nur Overlays mit mindestens einer) |

```json
{"enabled":true,"invalid_use":null,"listening":["127.0.0.1:24901","192.0.2.9:24901"],"pages":{},"problems":[],"type":"server_status"}
```

### `media_list` (seit Version 10, P10b)

Medienliste (E-28): alle Dateien in `media/` mit Namen und Ordner aus `medien.json` (`docs/06-overlay-format.md`, «Medienliste»), nach `hello`, als Antwort auf `get_media_list` und nach jeder Änderung, die sie ändert, an **alle**. Der Kern vergleicht mit der zuletzt geschickten und schickt sie nur, wenn sie anders ist. Code: `src/common/medialibrary.h/.cpp`, `CoreService::mediaListData`.

| Feld | Typ | Inhalt |
|---|---|---|
| `folders` | Liste | Ordner in der Reihenfolge des Anlegens (das Dock sortiert selbst) |
| `folders[].id` | Text | Kennung (UUID) |
| `folders[].name` | Text | Name, nicht leer |
| `folders[].parent` | Text oder `null` | Elternordner; `null` = oberste Ebene. Ordner sind beliebig tief |
| `folders[].expanded` | true/false | im Dock aufgeklappt (gespeichert) |
| `files` | Liste | Dateien in der Reihenfolge des Übernehmens |
| `files[].file` | Text | Verweis `media/<SHA-256>.<Endung>` |
| `files[].name` | Text | Name im Dock: ursprünglicher Dateiname oder Ersatzname «Bild vom 2026-11-02» (Datei ohne Namen, zum Beispiel aus P10) |
| `files[].folder` | Text oder `null` | Ordner; `null` = oberste Ebene |
| `files[].kind` | Text | `image`, `video`, `font` oder seit Version 16 `audio` (aus der Endung) |
| `files[].bytes` | Zahl | Grösse der Datei in Byte |
| `files[].codec` | Text oder `null` | nur Video: Name des Formats in FFmpeg (`vp9`, `h264`, `hevc`, `mpeg4`, `prores`, …); `null` bei Bild, Schrift oder nicht lesbar |
| `files[].duration_ms` | Zahl oder `null` | seit Version 16, nur Ton: Länge in ms (ganze Zahl ab 1, aus den Angaben der Datei, `readMediaDuration`); `null` bei Bild, Video, Schrift oder nicht lesbar |
| `files[].browser_problem` | Text oder `null` | Hinweis, wenn die Browserquelle das Video nicht abspielt (HEVC, MPEG-4 Part 2, ProRes; Punkt 81, `src/common/videoformat.h`): «zaehler.mov (ProRes) wird in der Browserquelle nicht angezeigt. In H.264 oder VP9 umwandeln.» |
| `files[].used_in` | Liste | Verwendungen: `overlay_id`, `overlay_name`, `source_id`, `source_name` (Bild- und Videoquellen über die Datei, Textquellen über ihre Schrift). Leer = ungenutzt, darf gelöscht werden |
| `error` | Text oder `null` | `medien.json` ungültig: Meldung; die Dateien stehen trotzdem in der Liste (mit Ersatznamen), Umbenennen, Verschieben und Ordner werden abgewiesen (`rejected`), bis die Datei repariert ist. Sonst `null` |

```json
{"error":null,"files":[{"browser_problem":null,"bytes":19761,"codec":null,"file":"media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png","folder":null,"kind":"image","name":"Bild vom 2026-11-02","used_in":[{"overlay_id":"6f845017-9f86-4b8b-bc92-7fa1801c3165","overlay_name":"Neues Overlay","source_id":"7a296900-e03e-4e28-ab2b-f8231933b9ae","source_name":"bild1.png"}]},{"browser_problem":null,"bytes":2017015,"codec":"vp9","file":"media/09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm","folder":null,"kind":"video","name":"Video vom 2026-11-03","used_in":[]}],"folders":[{"expanded":true,"id":"a7f7b219-21e0-4964-9737-9ee50c64416e","name":"Logos","parent":null}],"type":"media_list"}
```

(aufgezeichnet am 2026-11-04 mit einem Kern auf einer Kopie der echten Daten, gekürzt auf 2 von 10 Dateien)

### `import_progress` (seit Version 10, P10b)

Stand aller laufenden Übernahmen (Punkt 73, Abschnitt «Übernehmen von Dateien»), an **alle**: beim Beginn, danach höchstens alle 200 ms, solange sich ein Wert ändert, und einmal mit leerer Liste, wenn die letzte fertig oder abgebrochen ist. Eine neue Verbindung bekommt sie nach `hello`, wenn gerade etwas übernommen wird.

| Feld | Typ | Inhalt |
|---|---|---|
| `imports` | Liste | laufende Übernahmen, nach `import_id`; abgebrochene fehlen sofort |
| `imports[].import_id` | ganze Zahl ab 1 | Nummer für `cancel_import`, vom Kern vergeben |
| `imports[].name` | Text | ursprünglicher Dateiname |
| `imports[].folder` | Text oder `null` | Ordner der Medienliste (nur `add_media`); `null` = oberste Ebene oder Übernahme für eine Quelle |
| `imports[].percent` | ganze Zahl 0 bis 100 | kopierter Anteil |

```json
{"imports":[{"folder":null,"import_id":2,"name":"gross-1024mib.png","percent":37}],"type":"import_progress"}
{"imports":[],"type":"import_progress"}
```

(aufgezeichnet am 2026-11-04 mit einer Datei von 1 GiB; zwischen den beiden Zeilen kamen die Werte 0 bis 99 in Schritten von 1 bis 2)

### `font_list`

Auswahl der Schriften für Textquellen (P08, Teil F), Antwort auf `get_fonts`. Der Kern lädt die Liste beim ersten `get_fonts` (ohne zu blockieren: `fc-list`, dann `fc-query` für die mitgelieferte Be Vietnam Pro und die Schriftdateien im Datenordner; auf dem Studio-PC 13 ms) und behält sie. Kommt durch eine Änderung eine neue Schriftdatei in den Datenordner, schickt er `font_list` an **alle**.

| Feld | Typ | Inhalt |
|---|---|---|
| `faces` | Liste | Schnitte, sortiert: Mitgelieferte zuerst, dann nach Familie (ohne Gross-/Kleinschreibung), Gewicht, kursiv |
| `faces[].family` | Text | Familie, zum Beispiel `DejaVu Sans` |
| `faces[].style` | Text | Name des Schnitts laut Datei, zum Beispiel `Bold Oblique` |
| `faces[].weight` | ganze Zahl 100 bis 900 | Gewicht wie in der Overlay-Datei |
| `faces[].italic` | true/false | kursiv oder schräg |
| `faces[].file` | Text | `builtin` und `system`: absoluter Pfad auf dem Studio-PC; `media`: Verweis `media/<SHA-256>.<Endung>` |
| `faces[].origin` | Text | `builtin` (Be Vietnam Pro im Repo), `system` (installiert), `media` (Kopie im Datenordner) |
| `error` | Text oder `null` | Meldung, wenn ein Teil fehlt (zum Beispiel `fc-list` nicht ausführbar); die übrigen Schnitte sind trotzdem da |

```json
{"error":null,"faces":[{"family":"Be Vietnam Pro","file":"/home/benutzer/DoNs_Streaming_Studio/src/common/schriften/be-vietnam-pro/BeVietnamPro-Thin.ttf","italic":false,"origin":"builtin","style":"Thin","weight":100},{"family":"DejaVu Sans","file":"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf","italic":false,"origin":"system","style":"Bold","weight":700},{"family":"DejaVu Sans","file":"media/a4c5bc453ca281d90ea079e596da7ae0dfeb5777497c29ec254e76d97ff6f890.ttf","italic":false,"origin":"media","style":"Bold","weight":700}],"type":"font_list"}
```

(gekürzt: auf dem Studio-PC 133 Schnitte am 2026-11-03)

### `stats`

Leistungswerte des Studio-PCs, einmal pro Sekunde (Teil E). `null` heisst «nicht bekannt»; das Fenster zeigt dann «–».

| Feld | Typ | Inhalt |
|---|---|---|
| `cpu_percent` | Zahl 0 bis 100 oder `null` | CPU-Auslastung aller Kerne seit der letzten Messung. `null` bei der ersten Messung |
| `ram_used_kib` | ganze Zahl oder `null` | belegt = `MemTotal` − `MemAvailable`, in KiB |
| `ram_total_kib` | ganze Zahl oder `null` | `MemTotal` in KiB |
| `lan` | Objekt oder `null` | `null` ohne Standardroute (zum Beispiel Kabel gezogen), bei der ersten Messung und wenn die Karte der Standardroute gewechselt hat |
| `lan.interface` | Text | Netzwerkkarte der Standardroute, zum Beispiel `enp3s0` |
| `lan.rx_kbit_s` | Zahl ab 0 | empfangen, kbit/s (1 kbit = 1000 bit) |
| `lan.tx_kbit_s` | Zahl ab 0 | gesendet, kbit/s |

```json
{"cpu_percent":2.5,"lan":{"interface":"enp3s0","rx_kbit_s":1.11,"tx_kbit_s":0.42},"ram_total_kib":32809248,"ram_used_kib":3692468,"type":"stats"}
{"cpu_percent":null,"lan":null,"ram_total_kib":32809248,"ram_used_kib":3694676,"type":"stats"}
```

Herkunft der Werte (proc(5)):

| Wert | Datei | Rechnung |
|---|---|---|
| CPU | `/proc/stat`, Zeile `cpu` | belegt = user + nice + system + irq + softirq + steal; gesamt = belegt + idle + iowait; Auslastung = Δbelegt / Δgesamt × 100. `guest` und `guest_nice` werden nicht gezählt, weil der Kernel sie schon in `user` bzw. `nice` einrechnet (Annahme, in proc_stat(5) nicht beschrieben) |
| RAM | `/proc/meminfo` | `MemTotal`, `MemAvailable` (Einheit kB = KiB) |
| Karte der Standardroute | `/proc/net/route` | Zeile mit `Destination` = `00000000`, `Mask` = `00000000` und Flag `RTF_UP` (0x0001); bei mehreren die kleinste `Metric` |
| LAN | `/proc/net/dev` | erste Zahl nach `Name:` = empfangene Bytes, neunte Zahl = gesendete Bytes; kbit/s = ΔBytes × 8 / 1000 / Δt |

Quellen: https://man7.org/linux/man-pages/man5/proc_stat.5.html, https://man7.org/linux/man-pages/man5/proc_meminfo.5.html, https://man7.org/linux/man-pages/man5/proc_pid_net.5.html (`/proc/net` ist seit Linux 2.6.25 ein Verweis auf `/proc/self/net`), `/usr/include/linux/route.h` (Paket `linux-libc-dev` 6.12.113-1) für `RTF_UP`.

### `connections`

Zustand der vier Verbindungen im Kopfbereich. Seit P10c zeigt `obs` den echten Zustand (`error` auch während der Wiederholungen, `connecting` nur beim ersten Versuch nach dem Start oder einer Änderung der Einstellungen, Entscheid F9); die anderen drei bleiben `off`, weil es sie noch nicht gibt. Werte wie die Eigenschaft `state` der Knöpfe: `off` (grau), `error` (rot), `connecting` (orange), `connected` (grün), siehe `docs/01-festlegungen.md`, «Verbindungsanzeige im Kopfbereich».

| Feld | Typ | Inhalt |
|---|---|---|
| `twitch`, `youtube`, `obs`, `ndi` | Text | Zustand, alle vier Pflicht |

```json
{"ndi":"off","obs":"off","twitch":"off","type":"connections","youtube":"off"}
```

### `obs_status` (seit Version 11, P10c)

Einzelheiten der Verbindung zu OBS. Die Farbe des Knopfes steht weiter in `connections`. Geht nach `hello` an die neue Verbindung und bei jeder Änderung an alle.

| Feld | Typ | Inhalt |
|---|---|---|
| `message` | Text oder `null` | Meldung zum Zustand, zum Beispiel «OBS hat das Passwort abgelehnt. Im Dialog «Einstellungen» neu eingeben.» |
| `obs_version`, `websocket_version` | Text oder `null` | Versionen, sobald verbunden |
| `current_scene` | Objekt (`uuid`, `name`) oder `null` | aktuelle Szene (`CurrentProgramSceneChanged`), nur verbunden |
| `scenes` | Liste von Objekten (`uuid`, `name`) | alle Szenen, nur verbunden, sonst leer |

```json
{"current_scene":{"name":"Live","uuid":"scene-live"},"message":null,"obs_version":"33.0.1","scenes":[{"name":"Live","uuid":"scene-live"},{"name":"Pause","uuid":"scene-pause"}],"type":"obs_status","websocket_version":"5.7.6"}
```

Das Passwort steht in keiner Nachricht an das Fenster, nur `obs_password_set` in `settings`.

### `twitch_status` (seit Version 14, P13)

Einzelheiten der Anbindung an Twitch. Die Farbe des Knopfes steht in `connections.twitch` und folgt nur dem Kanal: `off` (aus, ohne Client-ID, nicht angemeldet), `connecting` (Prüfung der Anmeldung oder Verbindung zu EventSub läuft), `connected` (alle Abos aktiv), `error` (Anmeldung abgelaufen oder ungültig, Rechte fehlen, Abo abgewiesen, Netz). Geht nach `hello` an die neue Verbindung und bei jeder Änderung an alle.

| Feld | Typ | Inhalt |
|---|---|---|
| `enabled` | wahr/falsch | `false`: Kern ohne Twitch gebaut (Schalter `DSS_CORE_TWITCH`) |
| `message` | Text oder `null` | Zustand des Kanals und von EventSub, zum Beispiel «Kanal nicht angemeldet. Im Dialog «Einstellungen» anmelden.» |
| `live` | wahr/falsch | Stream läuft (EventSub, auch beim Start, Plan 2.5) |
| `subscriptions` | Liste von Objekten (`type`, `ok`, `problem` Text oder `null`) | Abos von EventSub |
| `accounts` | Objekt mit `channel` und `bot` | je `state` (`off`, `checking`, `ok`, `expired`, `error`), `message`, `login`, `user_id` (Text oder `null`), `missing_scopes` (Liste), `login_pending` (Objekt mit `user_code`, `verification_uri`, `expires_at` in UTC, oder `null`) |
| `badge_problem` | Text oder `null` | «Abzeichen nicht aktiv: …»; `null`, wenn der Bot mit Abzeichen «Chat Bot» sendet |

Token, Refresh-Token, `device_code` und Client Secret stehen in keiner Nachricht an das Fenster; `user_code` nur während einer Anmeldung.

```json
{"accounts":{"bot":{"login":null,"login_pending":null,"message":null,"missing_scopes":[],"state":"off","user_id":null},"channel":{"login":"<kanal>","login_pending":null,"message":null,"missing_scopes":[],"state":"ok","user_id":"<id>"}},"badge_problem":"Abzeichen nicht aktiv: Bot nicht angemeldet.","enabled":true,"live":false,"message":null,"subscriptions":[{"ok":true,"problem":null,"type":"channel.follow"}],"type":"twitch_status"}
```

### `obs_sources` (seit Version 11, P10c)

Stand der Quellen in OBS. Geht nach `hello` an die neue Verbindung und bei jeder Änderung an alle. Die Liste enthält nur Overlays mit Zuordnung; ein Overlay ohne Eintrag hat keine Quelle in OBS. Die Adresse mit Token steht nicht darin.

| Feld | Typ | Inhalt |
|---|---|---|
| `sources[].overlay_id` | Text | Kennung des Overlays |
| `sources[].state` | Text | `present` (Quelle da, oder zuletzt da und OBS gerade nicht verbunden), `missing` (in OBS nicht mehr gefunden, Zuordnung bleibt, Entscheid F7), `none` |
| `sources[].input_name` | Text | Name der Quelle in OBS, zuletzt bekannt |

```json
{"sources":[{"input_name":"Handtest P10c","overlay_id":"db7f47a9-dee3-4de5-b056-40b5b3507607","state":"present"}],"type":"obs_sources"}
```

### `audio_outputs` (seit Version 12, P12b)

Ausgänge für den Ton und Zustand je Zweck (`video`, Ton der Videos; seit P14 t `aktionen`, Töne des Chat-Bots). Geht nach `hello` an die neue Verbindung und bei jeder Änderung an alle (Ausgang erschienen oder verschwunden, Zustand geändert). Das Dock «Steuerung» zeigt daraus die Zeilen «Ton Videos» und «Ton Chat-Bot» (Auswahlliste, Hinweis «Ausgang fehlt»). Die Liste `devices` kommt vom Ausgang der Videos; beide Ausgänge sehen dieselben Geräte von PipeWire.

| Feld | Typ | Inhalt |
|---|---|---|
| `enabled` | true/false | Der Kern ist mit Ton gebaut (Schalter `DSS_CORE_AUDIO`); `false`: Liste leer, keine Zwecke |
| `devices` | Liste von Objekten | Ausgänge von PipeWire (`media.class` «Audio/Sink»): `name` (`node.name`, Wert für `audio_routes.*.output`), `description` (Name wie im System), `default` (Standardausgang) |
| `routes` | Objekt | je Zweck `state` (`no_pipewire`, `no_target` = kein Ausgang gewählt, `missing` = gewählter Ausgang fehlt, `connecting`, `playing`, `error`) und `detail` (Text oder `null`) |

```json
{"devices":[{"default":true,"description":"Gerät Analog Stereo","name":"alsa_output.<gerät>.analog-stereo"}],"enabled":true,"routes":{"aktionen":{"detail":null,"state":"no_target"},"video":{"detail":null,"state":"no_target"}},"type":"audio_outputs"}
```

Ein fehlender oder verschwundener Ausgang ergibt `missing`: Der Kern spielt dann nichts und weicht auf kein anderes Gerät aus (`target.object`, `node.dont-reconnect`, `node.dont-fallback`, `node.dont-move`); kommt der Ausgang wieder, spielt er ohne Neustart weiter. Hängt der Strom an einem fremden Knoten, gibt er Stille aus und bleibt auf `error`, bis der Ausgang neu gewählt wird. Code: `src/audio/pwoutput.cpp`.

### `quit_reply`

| Feld | Typ | Inhalt |
|---|---|---|
| `accepted` | true/false | `true`: Der Kern beendet sich jetzt |
| `other_windows` | ganze Zahl ab 0 | Anzahl anderer verbundener Fenster (`program` = `dss-app`) |

```json
{"accepted":false,"other_windows":1,"type":"quit_reply"}
```

### `error`

| Feld | Typ | Inhalt |
|---|---|---|
| `code` | Text | Fehlercode, siehe unten |
| `message` | Text | Beschreibung auf Deutsch |
| `request` | Text oder `null` | Typ der Anfrage, auf die sich der Fehler bezieht; `null`, wenn keiner bekannt ist |

```json
{"code":"unknown_overlay","message":"Kein Overlay mit der Kennung 00000000-0000-4000-8000-000000000000","request":"get_overlay","type":"error"}
```

## Nachrichten Fenster → Kern

| Typ | Felder | Antwort des Kerns |
|---|---|---|
| `hello` | `program` (Text, Fenster: `dss-app`, Werkzeug: `dss-cli`), `version` (Text), `protocol_version` (ganze Zahl, `21`) | `overlay_list`, `media_list`, `import_progress` (nur während einer Übernahme), `connections`, `server_status`, `obs_status`, `obs_sources`, `audio_outputs`, `camera_service`, `overlay_live`, `overlay_chat`, `actions_config`, `actions_status`, `stats` |
| `get_overlay_list` | – | `overlay_list` |
| `get_overlay` | `id` (Text, Kennung) | `overlay` oder `error` `unknown_overlay` |
| `get_fonts` | – | `font_list` |
| `get_media_list` | – (seit Version 10) | `media_list` |
| `quit_request` | – | `quit_reply` |
| `get_settings` | – (seit Version 5) | `settings` |
| `update_settings` | siehe Abschnitt «Einstellungen» (seit Version 5) | `settings` an alle (wenn geändert), dann `change_result` |
| `reset_settings` | `request_id` (seit Version 9, Abschnitt «Einstellungen») | `settings` an alle, dann `change_result` |
| `get_browser_source` | `overlay_id` (Text oder `null` = keine Adresse mehr schicken; seit Version 7) | `browser_source` an diese Verbindung, danach bei jeder Änderung von selbst |
| `obs_create_source` | `request_id`, `overlay_id`, `scene_uuid`, `name` (seit Version 11) | legt eine Browserquelle in OBS an und fügt sie in die Szene ein: `obs_sources` an alle, dann `change_result`. Die Antwort kommt später, OBS antwortet über das Netz |
| `obs_add_to_scene` | `request_id`, `overlay_id`, `scene_uuid` (seit Version 11) | fügt die vorhandene Quelle in eine weitere Szene ein, dann `change_result` |
| `overlay_live_set` | `request_id`, `overlay_id`, `mode`, `elements`, `duration_ms`, `arguments` (seit Version 16, Abschnitt «Laufzustand») | `overlay_live` an alle (wenn geändert), dann `change_result`; mit Profilbild erst nach dem Laden |
| `overlay_live_reset` | `request_id`, `overlay_id`, `sources` (seit Version 16) | `overlay_live` an alle (wenn geändert), dann `change_result` |
| `camera_call` | `request_id`, `method`, `path`, `body` (seit Version 19, Abschnitt «Kamera-Dienst») | `camera_result` nur an diese Verbindung; die Antwort kommt über das Netz und kann bis 15 s dauern |
| `subscribe_events` | `types` (Liste von Filtern, leer = abbestellen), `history` (true/false) (seit Version 14, Abschnitt «Ereignisfluss») | bei `history` `event_history` an diese Verbindung, danach `event` für jedes neue passende Ereignis; ungültiger Filter: `error` `invalid_message`, die bisherige Bestellung bleibt |
| Änderungen | siehe Abschnitt «Änderungen» | Nachrichten an alle, dann `change_result` |

```json
{"program":"dss-app","protocol_version":17,"type":"hello","version":"0.1.0"}
{"type":"get_fonts"}
{"type":"get_overlay_list"}
{"id":"db7f47a9-dee3-4de5-b056-40b5b3507607","type":"get_overlay"}
{"type":"quit_request"}
{"type":"get_settings"}
{"type":"get_media_list"}
{"type":"get_browser_source","overlay_id":"58de1c10-461d-43b7-bbeb-80532319b618"}
{"history":true,"type":"subscribe_events","types":["twitch.","obs.scene_changed"]}
```

## Ereignisfluss (P13, seit Version 14)

Der Kern hat einen Ereignisfluss (`src/events/`, Regel 14): Module veröffentlichen dort, was geschehen ist (`twitch.chat_message`, `obs.scene_changed`, …), und abonnieren, was sie brauchen. Über den Fluss laufen nur Ereignisse, keine Befehle. Jeder Typ steht mit seinen Pflichtfeldern und den Namen der Argumente für das Aktionssystem in `src/events/eventtypes.h`; der Kern weist ein Ereignis ab, das nicht dazu passt (unbekannter Typ, falsche Herkunft, fehlendes oder zusätzliches Feld), und schreibt eine Warnung mit Typ und Grund ins Protokoll, nie den Inhalt. Der Verlauf hält die letzten 200 Ereignisse, nur im Speicher.

Ein Ereignis in `event` und `event_history`:

| Feld | Typ | Inhalt |
|---|---|---|
| `id` | Text (Kennung) | vom Kern vergeben |
| `type` | Text | Typ, zum Beispiel `obs.scene_changed` |
| `origin` | Text | Herkunft: `twitch`, `obs` |
| `time` | Text | Zeitpunkt in UTC (ISO 8601 mit Millisekunden), laut Herkunft, sonst Empfang |
| `origin_id` | Text | Kennung bei der Herkunft (Twitch: `message_id`), leer wenn keine |
| `data` | Objekt | Felder je Typ, nie Rohdaten oder Token |

Typen in Version 14: die Typen von Twitch aus `docs/archiv/prompts/P13-twitch.md`, Abschnitt 1.3, mit den Namen nach Schritt 0 (`src/events/eventtypes.h`; sie kommen von Twitch, Abschnitt «Anbindung an Twitch»), und `obs.scene_changed` mit `scene_uuid` und `scene_name`. Dieser kommt beim Wechsel der aktuellen Szene in OBS, auch für die erste Szene nach dem Verbinden; ohne Szene (getrennt) kommt nichts. Der Adapter steht in `src/core/obsevents.cpp`, `dss_obs` kennt den Fluss nicht.

Seit Version 15 (P14 b3): `actions.run_started`, `actions.run_changed` und `actions.run_finished` (Herkunft `actions`) mit `run_id`, `action_id`, `action_name`, `trigger_type`, `queue_name`, `dry_run`, `state`, `message`, `step_index`, `step_count`, ohne Chat-Texte und ohne Zuschauernamen. Sie bleiben **nicht** im Verlauf des Flusses (ein Lauf mit vielen Schritten würde die Ereignisse von Twitch verdrängen); die letzten Läufe gibt `get_action_runs`.

Seit P14 c1a (Version unverändert, nur neue Typen): Ergebnis des Schritts «Chat senden» (Plan 4.1), Herkunft `twitch`, kein Auslöser. `twitch.chat_sent` mit `message_id`, `account` (`bot` oder `broadcaster`), `user_id` (Absender), `text` (wie gesendet, nach dem Kürzen auf 500), `reply_to` (`message_id` oder `null`), `truncated`; `twitch.chat_dropped` mit `account`, `user_id` (leer, wenn das Konto nicht angemeldet ist), `text`, `reply_to`, `truncated`, `code` (`unavailable`, `queue_full`, `expired`, `failed` oder `drop_reason.code` von Twitch) und `message` (Grund). Ins Journal kommt nur Konto und `code`, kein Text.

Seit P14 Emotes (Version unverändert, nur Felder in den Fragmenten): Fragmente in `twitch.chat_message` und `twitch.first_message` tragen neben `type`, `text` und `emote_id` auch `emote_format` (Liste aus `emote.format` von Twitch, `static` und/oder `animated`; ohne Emote `null`), `gif_id` und `gif_url` (aus `gif.id`, sonst `gif_id`, und `gif.url` unverändert; ohne GIF `null`). Die Prüfung der Ereignisse prüft nur die Felder in `data`, nicht die in einem Fragment; ein älteres Fenster liest die neuen Felder nicht.

Seit Version 19 (P15 d2): `camera.state_changed` (Herkunft `camera`, Feld `cameras`) und `light.changed` (Herkunft `light`, Feld `lights`), je die ganze Liste wie in `GET status` des Kamera-Dienstes (`docs/09-kamera-dienst.md`). Der Kern bildet sie aus den Ereignissen `status` und `lights` des Dienstes, aber nur, wenn sich die Liste gegenüber dem letzten Ereignis geändert hat; beim Verbinden (auch nach einem Neustart des Dienstes) schickt der Dienst seinen Stand, das gibt nur bei einem neuen Stand ein Ereignis. Kein Auslöser im Aktionssystem.

Seit P16 A1 (Version unverändert, nur neue Typen): Moderation im Chat, Herkunft `twitch`, kein Auslöser. `twitch.chat_message_deleted` mit `message_id` und `user_id` (eine Nachricht gelöscht, aus `channel.chat.message_delete`), `twitch.chat_user_cleared` mit `user_id` (Bann oder Timeout: alle Nachrichten des Zuschauers weg, aus `channel.chat.clear_user_messages`) und `twitch.chat_cleared` ohne Felder (ganzer Chat geleert, aus `channel.chat.clear`). `user_id` ist `target_user_id` von Twitch.

Seit P16 A11 (Version unverändert, nur neue Typen): Live-Chat von YouTube, Herkunft `youtube`, kein Auslöser. `youtube.chat_message` mit `message_id`, `user_id` (Kanal-ID des Zuschauers), `user_name`, `text`, `is_owner`, `is_moderator`, `is_member`, `is_verified` und `super_chat` (Betrag als Text wie `amountDisplayString` oder `null`; aus `textMessageEvent` und `superChatEvent`), `youtube.message_deleted` mit `message_id` der gelöschten Nachricht (aus `messageDeletedEvent`) und `youtube.user_banned` mit `user_id`, `ban_type` (`permanent` oder `temporary`) und `duration_s` (nur bei `temporary`, sonst `null`; aus `userBannedEvent`). `origin_id` ist die Kennung der Nachricht bei YouTube, `time` ihr `publishedAt`. Angebunden an den Kern wird der Live-Chat erst in A12.

Seit P16 A9 (Version unverändert): Marke `demo` in `data`. Sie darf an jedem Typ stehen, nur mit dem Wert `true` (sonst abgewiesen), und kennzeichnet ein Ereignis des Probelaufs (`demo_event`, Abschnitt «Chat-Quelle», «Probelauf»). Das Aktionssystem übergeht solche Ereignisse (kein Auslöser, kein Lauf, kein Eintrag in `zuschauer.json`), ebenso das Merken der Zuschauer für `twitch.first_message`.

**Bestellen:** Ohne `subscribe_events` schickt der Kern einer Verbindung keine Ereignisse. Filter sind genaue Typen oder Vorsilben mit Punkt am Ende (`twitch.`); ein Filter, zu dem es keinen Typ gibt, wird abgewiesen. Eine neue Bestellung ersetzt die alte. Mit `history: true` kommt zuerst `event_history` mit den passenden Ereignissen aus dem Verlauf (älteste zuerst); ein Ereignis aus diesem Verlauf kommt danach nicht noch einmal als `event`.

**Gegendruck:** Liegen bei einer Verbindung mehr als 1 MiB ungesendet (`bytesToWrite`), verwirft der Kern weitere Ereignisse für sie und schreibt «Ereignisse: <Programm> liest nicht …» ins Protokoll. Sobald sie wieder unter 1 MiB ist, schickt er einmal `events_dropped` mit der Anzahl und danach wieder `event`. Ein hängendes Fenster bremst den Kern so nicht. Andere Nachrichten (`overlay_changed`, `stats`, …) verwirft er nicht.

```json
{"events":[{"data":{"scene_name":"Szene","scene_uuid":"<uuid>"},"id":"3f1c2a4e-5b6d-4e7f-8a9b-0c1d2e3f4a5b","origin":"obs","origin_id":"","time":"2026-11-15T14:03:07.125Z","type":"obs.scene_changed"}],"type":"event_history"}
{"event":{"data":{"scene_name":"test 2","scene_uuid":"<uuid>"},"id":"6a0f…","origin":"obs","origin_id":"","time":"2026-11-15T14:03:09.500Z","type":"obs.scene_changed"},"type":"event"}
{"count":17,"type":"events_dropped"}
```

**Werkzeug:** `dss-cli ereignisse [--folgen] [--typ FILTER]` zeigt den Verlauf als eine JSON-Zeile je Ereignis, mit `--folgen` danach neue Ereignisse, bis der Kern trennt. `--typ` ist mehrmals möglich, ohne gelten alle Typen. Verworfene Ereignisse meldet es auf stderr.

## Aktionen (P14 b3, seit Version 15)

Das Aktionssystem (Chat-Bot, Plan `docs/archiv/prompts/P14-chatbot.md`, Abschnitte 3 und 5) läuft im Kern (`ActionService`, Schalter `DSS_CORE_ACTIONS`, Standard ein). Ist er aus, schickt der Kern nach `hello` nur `actions_status` mit `state` `unavailable` und beantwortet alle Anfragen unten mit `change_result` `actions_unavailable`.

**Kern → Fenster**, nach `hello` und bei jeder Änderung an alle:

| Nachricht | Felder |
|---|---|
| `actions_config` | `config` (ganzer Inhalt von `aktionen.json`, Format `docs/06`; `null` bei ungültiger Datei), `file_error` (Text oder `null`) |
| `actions_status` | `state` (`unavailable`, `file_error`, `muted`, `off`, `on`), `message` (zum Beispiel «stumm: Version im Einsatz läuft»), `enabled` (Hauptschalter aus `aktionen.json`, in jedem Zustand, auch bei `muted`; bei `file_error` und `unavailable` `false`, ab Version 18), `running`, `queues` (je `id` oder `null` für «Standard», `name`, `blocking`, `paused`, `waiting`, `running`), `accounts` (je `account` `bot` oder `broadcaster`, `can_send`, `message` mit dem Grund, zum Beispiel «Twitch nicht verbunden», «Kanal nicht angemeldet», «Bot nicht angemeldet»; neu gesendet bei jeder Änderung der Anmeldung) |

**Fenster → Kern**, jede mit `request_id`. Antwort `change_result` (`ok`, `code`, `message`, `id`) nur an die fragende Verbindung; Abfragen bekommen eine eigene Nachricht mit derselben `request_id`, bei einem Fehler `change_result`.

| Anfrage | Felder | Antwort |
|---|---|---|
| `actions_set_enabled` | `enabled` | `change_result`, danach `actions_config` und `actions_status` an alle |
| `action_put`, `command_put`, `timer_put`, `queue_put`, `group_put` | `action`, `command`, `timer`, `queue` bzw. `group` (ganzes Objekt wie in `aktionen.json`) | `change_result`; `id` = Kennung, wenn neu angelegt |
| `action_remove`, `command_remove`, `timer_remove`, `queue_remove`, `group_remove` | `action_id`, `command_id`, `timer_id`, `queue_id` bzw. `group_id` | `change_result` |
| `action_copy` | `action_id` | `change_result` mit `id` der Kopie («<Name> (Kopie)», gleich nach dem Original) |
| `action_reset` | genau eines von `action_id` (mitgelieferte Aktion nach der Vorlage zurücksetzen, Kennung und Platz bleiben) und `template_id` (gelöschte mitgelieferte Aktion am Ende wieder anlegen) (P14 f1, gleiche Version) | `change_result`; bei `template_id` `id` der neuen Aktion (die Kennung der Vorlage, wenn frei). Fehlende Befehle, Zeitnachrichten und Warteschlangen der Vorlage kommen mit; eine Warteschlange gleichen Namens wird benutzt. Auslöser und Schritte bekommen neue Kennungen. Abgewiesen (`rejected`): eigene Aktion, schon vorhanden, unbekannte Vorlage |
| `queue_control` | `queue_id` (`null` = «Standard»), `control` (`pause`, `resume`, `clear`) | `change_result`; gilt bis zum Neustart |
| `variable_set` | `scope` (`global`, `user`), `user_id` (nur bei `user`), `name`, `persisted`, `value` (Text oder Zahl) | `change_result` |
| `variable_remove` | wie `variable_set` ohne `value` | `change_result` |
| `quote_put` | `index` (-1 = neu am Ende), `quote` (Objekt) | `change_result`; schreibt `zitate.json` sofort |
| `quote_remove` | `index` | `change_result` |
| `action_test` | `action_id`, `arguments` (Objekt), `dry_run` | `change_result` mit `id` des Laufs. Probelauf: Twitch, OBS, Kamera und Licht nur gemeldet, Variablen im eigenen flüchtigen Satz (Plan 3.6). Stumm: nur Probelauf |
| `action_run_cancel` | `run_id` | `change_result` (`unknown_run`, wenn er nicht mehr läuft) |
| `chat_send` | `text`, `account` (`bot`, `broadcaster`), `reply_to` (`message_id` oder `null`) (seit Version 18) | `change_result`; `ok` heisst nur «angenommen». Ergebnis als Ereignis `twitch.chat_sent` bzw. `twitch.chat_dropped`. Abschnitt «Chat senden aus dem Fenster» |
| `action_run_details` | `run_id` | `action_run` mit `run` (Kurzform und `log`: je `time`, `step_id`, `type`, `path`, `depth`, `result` `ok`/`error`/`skipped`/`dry_run`/`note`, `message`) |
| `get_action_runs` | – | `action_runs` mit `runs` (Kurzform: `run_id`, `action_id`, `action_name`, `trigger_type`, `trigger_id`, `queue_id`, `queue_name`, `dry_run`, `state`, `message`, `queued_at`, `started_at`, `finished_at`, `step_index`, `step_count`, `steps_executed`), wartende, laufende und die letzten 200 beendeten |
| `get_variables` | – | `variables` mit `persisted` (wie `variablen.json`, mit Herkunft), `volatile_global`, `volatile_users`, `file_error` |
| `get_viewers` | `user_ids` (Liste von Twitch-IDs) | `viewers` mit `viewers` (nur bekannte: `login`, `display_name`, …) |
| `get_quotes` | – | `quotes` mit `quotes` |
| `viewer_import` | `path` (absoluter Pfad des Exports von Streamer.bot, meist `<Datenordner>/import/export`), `dry_run`, `overwrite` (seit Version 17) | `viewer_import_result` mit `dry_run`, `report` (Bericht auf Deutsch, nur Anzahlen und Namen von Variablen, keine Namen, IDs oder Werte von Zuschauern), `written` (geschriebene Dateien, Probelauf leer), `backup` (Ordner der Sicherung relativ zum Datenordner, zum Beispiel `import/sicherung-20261116-120000`, oder `null`). Abschnitt «Zuschauer-Import» |
| `test_event` | `event` (wie in `event`) | nur mit `dss-core --testereignisse` (Tests): legt das Ereignis auf den Fluss; sonst `change_result` `unknown_type` |
| `demo_event` | `event` (wie in `event`) | seit P16 A9, nur mit `dss-core --vorfuehrung` (Probelauf ohne Konten): setzt `data.demo` = `true` und legt das Ereignis auf den Fluss; sonst `change_result` `unknown_type`. Abschnitt «Chat-Quelle», «Probelauf» |
| `get_demo_emotes` | – | seit P16 A9, nur mit `dss-core --vorfuehrung`: `demo_emotes` mit `names` (Namen der globalen Emotes von BTTV, 7TV und FFZ, wie der Kern sie erkennt, animierte zuerst, ohne Zero-Width, höchstens 40; leer, solange keine Liste geladen ist); sonst `change_result` `unknown_type` |

Codes: `rejected` (ungültig), `actions_file_error` (Datei ungültig), `save_failed`, `unknown_action`, `unknown_run`, `actions_unavailable`, `invalid_message` (Feld fehlt oder falsche Art).

**Speichern:** Jede Änderung prüft den ganzen Stand wie beim Lesen (Kennungen über die Datei eindeutig) und schreibt `aktionen.json` sofort und atomar. Eine ungültige Datei wird nie überschrieben: Der Bot bleibt aus, `actions_config` trägt `file_error`, Änderungen werden mit `actions_file_error` abgewiesen. Fehlt die Datei, legt der Kern die mitgelieferten Aktionen aus der eingebauten Vorlage `src/actions/vorlage/aktionen.json` an und schreibt sie, Hauptschalter aus (P14 f1, Plan 7); eine vorhandene Datei bleibt immer unberührt. Variablen (`variablen.json`) und Zuschauer (`zuschauer.json`, nachgeführt aus `twitch.chat_message`) schreibt der Kern zusammengefasst und beim Beenden. `SIGHUP` liest alle Dateien neu.

**Läufe:** Ereignisse `twitch.*` vom Fluss, Befehle und Zeitnachrichten starten Läufe (Plan 3.1 bis 3.3). Ins Protokoll kommen nur Name der Aktion, Ergebnis, Grund und die Nummer und der Typ fehlerhafter Schritte, keine Chat-Texte und keine Zuschauernamen (Plan 3.5).

**Abbruch beim Abschalten (P14 e2-1, Entscheid Nutzer 2026-11-16, gleiche Version):** Schaltet `action_put` eine Aktion ab (`enabled` von an auf aus) oder löscht `action_remove` sie (das Fenster löscht eine Gruppe mit einzelnen `action_remove`), bricht der Kern nach dem Speichern ihre laufenden Läufe sofort ab und verwirft ihre wartenden, auch Probeläufe, wie `action_run_cancel` (Töne des Laufs verstummen). `actions_set_enabled` mit `false` tut dasselbe für alle Läufe. `actions.run_finished` meldet `state` `cancelled` mit `message` «abgebrochen: Aktion abgeschaltet», «abgebrochen: Aktion gelöscht» bzw. «abgebrochen: Chat-Bot aus».

**Chat senden aus dem Fenster (P14 e2-2, seit Version 18, Plan P14 4.1 und 5):** `chat_send` ist Handarbeit des Nutzers und darum auch bei «Chat-Bot aus» erlaubt (Entscheid Nutzer 2026-11-16). Der Kern legt den Text in dieselbe Sendeschlange wie der Schritt «Chat senden» (`ChatOutbox`: Grenze je Konto, Warteschlange 10, verworfen nach 30 s), aber ohne Ersatzkonto und ohne Kürzen. Abgewiesen mit `rejected` und Grund: «Die Nachricht ist leer» (auch nur Leerzeichen), «Die Nachricht ist länger als 500 Zeichen» (UTF-16-Einheiten wie beim Schritt), «Twitch-Befehle sind nicht möglich» (beginnt nach Leerzeichen mit `/` oder `.`), «account muss bot oder broadcaster sein», «stumm: Version im Einsatz läuft» und der Grund des Kontos wie in `actions_status.accounts` (zum Beispiel «Bot nicht angemeldet»). Ein falsches Feld gibt `invalid_message`. Der Text kommt nicht ins Protokoll (Plan 3.5).

**Schritte «Kamera-Position» und «Licht-Preset» (P15 f1, gleiche Version):** `camera_preset` und `light_preset` (Format `docs/06`, Verhalten `docs/03-funktionen-entwurf.md`, «Kameras und Licht») bringen keine neue Nachricht. Der Kern ruft das Preset selbst über seinen Kamera-Client ab (`CameraActions` in `src/core/cameraactions.h`, feste Liste wie `camera_call`), nicht über `camera_call`; es gilt dieselbe Reihenfolge je Ziel (Abschnitt «Kamera-Dienst»). Die Auswahl im Fenster füllt sich aus den Listen in `camera_service` (`camera_presets`, `light_presets`). Ins Protokoll kommt nur «Aktionen: Kamera-Dienst: <Methode> <Pfad>: <Status> <Code>» bzw. die Anzahl der Meldungen, nie ein Inhalt. Kern ohne `DSS_CORE_CAMERA`: Schritt «nicht verfügbar».

**Stumm (Plan 3.4):** Der Kern der Version in Arbeit prüft beim Start und alle 2 s, ob unter der Verbindung der Version im Einsatz (`$XDG_RUNTIME_DIR/dons-streaming-studio/kern.sock`, für Tests `--einsatz-verbindung PFAD`) ein Kern mit `hello` antwortet. Dann startet er keine Läufe aus Ereignissen, Befehlen und Zeitnachrichten (Eintrag `muted`), `actions_status` ist `muted`, und `action_test` geht nur als Probelauf. Die Version im Einsatz prüft nicht.

```json
{"action_id":"<uuid>","arguments":{"user":"Testname"},"dry_run":true,"request_id":12,"type":"action_test"}
{"code":null,"id":"<run-uuid>","message":null,"ok":true,"request_id":12,"type":"change_result","warning":null}
```

**Werkzeug:** `dss-cli aktionen`, `aktion-setzen DATEI.json`, `aktion-loeschen AKTION`, `aktion-test AKTION [--echt] [ARG=WERT …]`, `laeufe [--folgen]`, `warteschlange NAME anhalten|fortsetzen|leeren`, `variablen [--zaehlen]`, `zuschauer-import ORDNER [--endgueltig] [--ueberschreiben]` (über den laufenden Kern, `--verbindung` wählt ihn).

**Zuschauer-Import (P14 z1b, seit Version 17, Plan P14 9.4):** `viewer_import` liest den Export (`src/actions/viewerimport.h`) und ordnet ihn dem Stand im Speicher des Kerns zu (Variablen, Zuschauer, Zitate, Benutzergruppen aus `aktionen.json`; das Archiv `streamerbot-archiv.json` aus der Datei). `dry_run` (Standard in `dss-cli`) schreibt nichts. Endgültig schreibt der Kern zuerst ungespeicherte Variablen und Zuschauer, sichert dann die betroffenen Dateien nach `<Datenordner>/import/sicherung-<zeit>/` und schreibt erst danach; der neue Stand gilt sofort im Speicher (bei geänderten Gruppen `actions_config` an alle). Werte aus Streamer.bot ersetzen gleichnamige, im Studio geänderte (`origin` `studio`) bleiben ausser mit `overwrite`, nur im Studio vorhandene bleiben immer. Ist eine der Dateien ungültig, gibt es keinen Import (`actions_file_error`); ein nicht lesbarer Export gibt `rejected`. Das Protokoll des Kerns nennt nur Probelauf oder endgültig, die geschriebenen Dateien und die Sicherung. Für den Nutzer: `scripts/zuschauer-import.sh` (Probelauf, dann Rückfrage).

## Änderungen (P08)

Jede Änderung ist eine eigene Nachricht mit dem Feld `request_id` (ganze Zahl 0 bis 2^53, vom Fenster gewählt, kommt in `change_result` zurück). Der Kern prüft sie mit dem Modell (dieselben Prüfungen wie beim Lesen der Overlay-Datei, `docs/06-overlay-format.md`), übernimmt sie und schickt den neuen Zustand an alle Fenster (Abschnitt «Verteilen von Änderungen»), danach `change_result` an das Fenster, das sie geschickt hat. Eine abgewiesene Änderung ändert nichts; der Kern schreibt sie als Warnung ins Protokoll.

Das Fenster übernimmt den Zustand **nur** aus `overlay_changed`, `overlay_removed` und `overlay_list`, nie aus der eigenen Änderung. So sehen alle Fenster immer dasselbe.

Kennungen: `overlay_id`, `source_id`, `folder_id` sind Text (UUID). `folder_id` meint bei den Änderungen der Overlay-Liste einen Ordner aus `liste.json`, bei den Änderungen der Medien (seit Version 10) einen Ordner aus `medien.json`. `file` ist ein absoluter Pfad auf dem Studio-PC (Fenster und Kern laufen auf demselben Rechner); bei `set_text_font`, seit Version 10 auch bei `add_image_source` und `add_video_source`, ein Verweis `media/…` auf eine Kopie im Datenordner (dann wird nichts kopiert); bei `rename_media`, `move_media` und `remove_media` immer ein Verweis. Der Kern kopiert jede Datei nach `media/<SHA-256>.<Endung>`; gleicher Inhalt gibt eine Kopie (K-03).

| Typ | Felder | Wirkung | `id` in `change_result` |
|---|---|---|---|
| `create_overlay` | `name`, `width`, `height` (ganze Zahlen) | neues Overlay ohne Quellen, Adresse aus dem Namen, eigener Token; ans Ende der Liste | Overlay |
| `set_overlay_size` | `overlay_id`, `width`, `height` (ganze Zahlen, 1 bis 7680 bzw. 4320) | seit Version 3 (P09): neue Auflösung; die Quellen behalten ihre Pixelwerte | – |
| `rename_overlay` | `overlay_id`, `name`, `change_address` (true/false) | neuer Name; bei `true` auch neue Adresse aus dem Namen (eindeutig gemacht) | – |
| `copy_overlay` | `overlay_id` | Kopie mit neuen Kennungen, Name «<Name> Kopie», eigener Adresse und neuem Token; direkt nach dem Original in der Liste | Overlay |
| `remove_overlay` | `overlay_id` | löscht das Overlay (Datei und Eintrag in der Liste) | – |
| `move_overlay` | `overlay_id`, `folder_id` (Text oder `null` = oberste Ebene), `index` (ganze Zahl ab 0) | setzt das Overlay an die Stelle `index` im Ziel; `index` zählt nach dem Herausnehmen | – |
| `create_folder` | `name` | neuer Ordner (aufgeklappt, leer) am Ende der Liste | Ordner |
| `rename_folder` | `folder_id`, `name` | neuer Name | – |
| `remove_folder` | `folder_id` | löscht den Ordner; seine Overlays kommen an seiner Stelle auf die oberste Ebene | – |
| `move_folder` | `folder_id`, `index` | setzt den Ordner an die Stelle `index` der obersten Ebene | – |
| `set_folder_expanded` | `folder_id`, `expanded` (true/false) | auf- oder zugeklappt (wird gespeichert) | – |
| `add_image_source` | `overlay_id`, `file`; seit Version 10 wahlweise `center_x`, `center_y` (ganze Zahlen, beide oder keines) und `insert_index` (ganze Zahl ab 0), je fehlend oder `null` | neue Bildquelle in der Grösse der Datei (seit P09; nicht lesbar: Grösse des Overlays und `warning`). Ohne die neuen Felder zuoberst an Lage 0/0. Mit `center_x`/`center_y` liegt ihre Mitte dort (Pixel des Overlays; `x` = `center_x` − Breite/2, ganzzahlig abgerundet), mit `insert_index` steht sie an dieser Stelle der Zeichenreihenfolge (wie `move_source`). Name der Quelle: ursprünglicher Dateiname, bei einem Verweis der Name in der Medienliste. Die Fenster bekommen ein `overlay_changed` mit dem Endstand. Gelingt Lage oder Stelle nicht, bleibt die Quelle trotzdem, und `warning` nennt den Grund («Quelle an Lage 0/0 hinzugefügt: …») | Quelle |
| `add_video_source` | wie `add_image_source` | neue Videoquelle wie oben (Grösse des ersten Bildes), «Wiederholen» und «Am Ende anhalten» aus. Seit Version 10 bei HEVC, MPEG-4 Part 2 und ProRes mit `warning` (Text wie `browser_problem`) | Quelle |
| `add_text_source` | `overlay_id` | neue Textquelle wie oben, Inhalt «Text», Schrift Be Vietnam Pro Regular | Quelle |
| `add_chat_source` | `overlay_id` | seit Version 20 (P16 G2): neue Quelle «Chat» zuoberst, rechts unten 520 × 640 (ist das Overlay schmaler oder niedriger: halbe Breite rechts, ganze Höhe; `chatSourceDefaultRect`), `font_file` Be Vietnam Pro Regular, `name_font_file` Be Vietnam Pro SemiBold (beide nach `media/`, ohne eigenen Thread, unter 200 KiB), übrige Felder mit den Standardwerten des Formats | Quelle |
| `add_background_source` | `overlay_id` | seit Version 20 (P16 G2): neue Quelle «Hintergrund» über das ganze Overlay an Stelle 0 (ganz hinten), Standardwerte des Formats | Quelle |
| `add_color_area_source` | `overlay_id` | seit Version 23 (P17 G2): neue Quelle «Farbfläche» zuoberst, 664 × 384 mittig (ist das Overlay schmaler oder niedriger: ganzes Overlay bei 0, 0; `colorAreaSourceDefaultRect`), Standardwerte des Formats (Rahmen, Rand 12, Radius 16, ohne Glow) | Quelle |
| `remove_source` | `overlay_id`, `source_id` | entfernt die Quelle (die Kopie im Datenordner bleibt) | – |
| `move_source` | `overlay_id`, `source_id`, `index` | Stelle in der Zeichenreihenfolge, 0 = ganz hinten | – |
| `update_source` | `overlay_id`, `source_id`, `changes` (Objekt, unten) | ändert die angegebenen Eigenschaften, alle zusammen oder keine | – |
| `set_text_font` | `overlay_id`, `source_id`, `file`, `weight` (100 bis 900 oder `null`), `italic` (true/false oder `null`) | Schriftdatei, Gewicht und kursiv zusammen; `null` = aus der Datei lesen (`fc-query`, für «Datei wählen …») | – |
| `replace_image_file` | `overlay_id`, `source_id`, `file` | neues Bild für eine Bildquelle; Lage und Grösse bleiben | – |
| `set_overlay_output` | `overlay_id`, `output` (true/false) | seit Version 6 (P10, E-24): Ausgabe ein/aus, gespeichert in der Overlay-Datei (`output`); aus = Browserquelle leer und durchsichtig, bleibt verbunden; der Editor bleibt bearbeitbar | – |
| `new_token` | `overlay_id` | seit Version 7 (P10, Teil A 8): neuer Token; die alte Adresse gilt sofort nicht mehr (offene Seiten bekommen `gone` und laden die leere Seite), die neue kommt mit `browser_source`. Protokoll ohne Token: «Neuer Token für Overlay «Name» (adresse): die alte Adresse gilt nicht mehr» | – |
| `add_media` | `file` (Pfad), `folder_id` (Text oder `null`) | seit Version 10: übernimmt die Datei in die Medienliste (Ordner der Medienliste), ohne Quelle. Name = ursprünglicher Dateiname. Ist der Inhalt schon da, bleiben Name und Ordner, `warning` «x.png ist schon in der Medienliste (als «Logo»), Name und Ordner bleiben.». Erlaubt: Endungen der Bilder, Videos und Schriften (`docs/06-overlay-format.md`, «media/»); bei HEVC, MPEG-4 Part 2, ProRes `warning` wie `browser_problem` | – |
| `rename_media` | `file` (Verweis), `name` | neuer Name in der Medienliste, nicht leer; die Datei und die Namen der Quellen bleiben | – |
| `move_media` | `file`, `folder_id` (Text oder `null`) | in einen anderen Ordner der Medienliste | – |
| `remove_media` | `file` | löscht die Datei in `media/` und ihren Eintrag; nur wenn keine Quelle sie nutzt, sonst `in_use` mit «verwendet in» | – |
| `create_media_folder` | `name`, `parent_id` (Text oder `null`) | neuer Ordner, aufgeklappt | Ordner |
| `rename_media_folder` | `folder_id`, `name` | neuer Name | – |
| `remove_media_folder` | `folder_id` | löscht den Ordner; Dateien und Unterordner kommen eine Ebene höher (in den Elternordner), keine Datei wird gelöscht | – |
| `move_media_folder` | `folder_id`, `parent_id` (Text oder `null`) | in einen anderen Ordner; nicht in sich selbst oder einen eigenen Unterordner (`rejected`) | – |
| `set_media_folder_expanded` | `folder_id`, `expanded` (true/false) | auf- oder zugeklappt (gespeichert) | – |
| `cancel_import` | `import_id` (aus `import_progress`) | bricht die Übernahme ab; deren Änderung bekommt `change_result` `canceled`. Unbekannte oder fertige Nummer: `rejected` «Keine laufende Übernahme mit der Nummer 1 (schon fertig?).» | – |

Objekt `changes` (nur angegebene Felder ändern sich, mindestens eines; unbekannte Felder sind ein Fehler):

| Feld | Typ | Inhalt |
|---|---|---|
| `name` | Text | Name der Quelle, nicht leer |
| `x`, `y` | ganze Zahl | Lage in Pixeln der Overlay-Auflösung, auch negativ |
| `width`, `height` | ganze Zahl | Grösse in Pixeln, ab 1 |
| `rotation` | ganze Zahl | Drehung in Zehntelgrad, 0 bis 3599 |
| `flip_horizontal`, `flip_vertical` | true/false | seit Version 4 (P09b): Inhalt waagrecht bzw. senkrecht gespiegelt |
| `visible` | true/false | sichtbar |
| `video.loop` | true/false | nur Video: wiederholen |
| `video.hold_at_end` | true/false | nur Video, seit Version 3: am Ende anhalten |
| `video.volume` | ganze Zahl | nur Video, seit Version 13: Lautstärke in Prozent, 0 bis 100 |
| `video.muted` | true/false | nur Video, seit Version 13: Ton stumm |
| `text.content` | Text | nur Text: Inhalt, mehrzeilig |
| `text.font_size` | ganze Zahl | nur Text: Schriftgrösse in Pixeln, ab 1 |
| `text.color` | Text | nur Text: `#RRGGBBAA` |
| `text.align` | Text | nur Text: `left`, `center`, `right` |
| `chat.platforms` | Text | nur Chat, seit Version 21 (P16 A8): `twitch`, `youtube`, `both` |
| `chat.font_size` | ganze Zahl | nur Chat: Schriftgrösse in Pixeln, 8 bis 200 |
| `chat.max_messages` | ganze Zahl | nur Chat: höchstens so viele Nachrichten, 0 bis 50, 0 = so viele wie passen |
| `chat.fade_after_s` | ganze Zahl | nur Chat: Ausblenden nach Sekunden, 0 bis 3600, 0 = nie |
| `chat.text_color` | Text | nur Chat: `#RRGGBBAA` |
| `chat.shadow`, `chat.platform_icon` | true/false | nur Chat: Schatten, Symbol der Plattform vor dem Namen |
| `background.saturation`, `background.glow` | ganze Zahl | nur Hintergrund, seit Version 22: Prozent, 0 bis 200 bzw. 0 bis 100 |
| `background.bar` | true/false | nur Hintergrund, seit Version 22: Farbleiste zeigen |
| `background.bar_height` | ganze Zahl | nur Hintergrund, seit Version 22: Höhe der Leiste in Pixeln, 4 bis 100. `background.hue_mode` und `background.hue` (Version 22 bis 25) gibt es seit Version 26 nicht mehr (unbekanntes Feld) |
| `chat.newest_at` | Text | nur Chat, seit Version 23 (P17 G2): `bottom` (neue Nachrichten unten) oder `top` (oben) |
| `color_area.shape` | Text | nur Farbfläche, seit Version 23 (P17 G2): `frame` (Rahmen) oder `fill` (Fläche) |
| `color_area.border` | ganze Zahl | nur Farbfläche, seit Version 23: Randbreite in Pixeln, 1 bis 500 |
| `color_area.radius` | ganze Zahl | nur Farbfläche, seit Version 23: Eckenrundung in Pixeln, 0 bis 2000 |
| `color_area.glow` | true/false | nur Farbfläche, seit Version 23: Glow mit Lichtlauf |

Grenzen und Meldungen kommen aus dem Modell (`docs/06-overlay-format.md`). Eine Eigenschaft, die es bei der Art der Quelle nicht gibt, wird abgewiesen («Wiederholen gibt es nur bei Quellen der Art Video.»).

```json
{"type":"create_overlay","request_id":1,"name":"Überblick Start","width":1920,"height":1080}
{"type":"create_folder","request_id":2,"name":"Szenen"}
{"type":"move_overlay","request_id":3,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","folder_id":"70fcf543-5e55-4028-ace3-1ddfed919ce5","index":0}
{"type":"add_text_source","request_id":4,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8"}
{"type":"update_source","request_id":5,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","source_id":"c520a200-5230-438f-8a5e-72685bc804aa","changes":{"x":40,"y":900,"text":{"content":"Willkommen","font_size":72}}}
{"type":"set_overlay_size","request_id":9,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","width":1280,"height":720}
{"type":"update_source","request_id":10,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","source_id":"b814d820-5d53-42a8-9683-ef3419cf4d7e","changes":{"video":{"hold_at_end":true}}}
{"type":"update_source","request_id":11,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","source_id":"b814d820-5d53-42a8-9683-ef3419cf4d7e","changes":{"video":{"volume":35,"muted":true}}}
{"type":"update_source","request_id":12,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","source_id":"5f0c1d2e-8a7b-4c3d-9e6f-1a2b3c4d5e6f","changes":{"chat":{"platforms":"twitch","fade_after_s":0}}}
{"type":"set_overlay_output","request_id":1,"overlay_id":"58de1c10-461d-43b7-bbeb-80532319b618","output":false}
{"type":"new_token","request_id":3,"overlay_id":"58de1c10-461d-43b7-bbeb-80532319b618"}
{"type":"set_text_font","request_id":8,"overlay_id":"9adf79a8-1420-4d18-94b1-d780afba49d8","source_id":"c520a200-5230-438f-8a5e-72685bc804aa","file":"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf","weight":700,"italic":false}
```

Seit Version 10 (aufgezeichnet am 2026-11-04 mit einem Kern auf einer Kopie der echten Daten, Pfade gekürzt; Antwort jeweils darunter):

```json
{"type":"create_media_folder","request_id":1,"name":"Logos","parent_id":null}
{"code":null,"id":"a7f7b219-21e0-4964-9737-9ee50c64416e","message":null,"ok":true,"request_id":1,"type":"change_result","warning":null}
{"type":"add_media","request_id":2,"file":"/…/09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm","folder_id":"a7f7b219-21e0-4964-9737-9ee50c64416e"}
{"code":null,"id":null,"message":null,"ok":true,"request_id":2,"type":"change_result","warning":"09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm ist schon in der Medienliste (als «Video vom 2026-11-03»), Name und Ordner bleiben."}
{"type":"remove_media","request_id":5,"file":"media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png"}
{"code":"in_use","id":null,"message":"«Bild vom 2026-11-02» lässt sich nicht löschen, verwendet in Overlay «Neues Overlay» (Quelle «bild1.png»).","ok":false,"request_id":5,"type":"change_result","warning":null}
{"type":"add_image_source","request_id":6,"overlay_id":"6f845017-9f86-4b8b-bc92-7fa1801c3165","file":"media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png","center_x":960,"center_y":540,"insert_index":0}
{"code":null,"id":"0ef8a20d-cd56-46a8-9a2d-45f83ef63920","message":null,"ok":true,"request_id":6,"type":"change_result","warning":null}
{"type":"add_media","request_id":7,"file":"/…/gross-1024mib.png","folder_id":null}
{"type":"cancel_import","request_id":8,"import_id":1}
{"code":null,"id":null,"message":null,"ok":true,"request_id":8,"type":"change_result","warning":null}
{"code":"canceled","id":null,"message":"Übernehmen von gross-1024mib.png abgebrochen.","ok":false,"request_id":7,"type":"change_result","warning":null}
```

Die neue Quelle aus `request_id` 6 (256x256) liegt danach an 832/412 mit dem Namen «Bild vom 2026-11-02» und ist die erste der Zeichenreihenfolge (`overlay_changed` vor `change_result`).

(aufgezeichnet am 2026-11-03 mit einem Kern mit eigenem Datenordner; die Antworten stehen oben unter `change_result`. Die Zeilen mit `request_id` 9 und 10 sind in P09 von Hand ergänzt, die mit `request_id` 11 in P12b b6, Form wie `tst_aenderungen` sie prüft. `set_overlay_output` und `new_token` aufgezeichnet am 2026-11-04, Antwort jeweils `change_result` `ok: true`.)

Ungültige Änderung (Pflichtfeld fehlt, falscher Typ): Hat sie eine gültige `request_id`, antwortet der Kern mit `change_result` `ok: false`, `code: invalid_message`; sonst mit `error` `invalid_message`.

### Übernehmen von Dateien (P10-vor, Punkt 67)

Änderungen mit einer neuen Datei (`add_image_source`, `add_video_source`, `replace_image_file`, `add_text_source` mit Schrift, `set_text_font` mit einem Pfad statt `media/…`) prüft der Kern zuerst (Overlay und Quelle vorhanden). Dann rechnet er SHA-256 und kopiert die Datei in einem **eigenen Thread** (höchstens 2 gleichzeitig, `MediaImporter` in `src/common/mediaimport.h/.cpp`), stückweise zu 1 MiB, mit `QSaveFile`. Die Hauptschleife beantwortet in der Zwischenzeit alle Nachrichten und schickt `stats` weiter. Erst wenn die Kopie fertig ist, ändert der Kern das Overlay (in der Hauptschleife, wie jede Änderung), verteilt es und schickt `change_result`. Gemessen in `tst_uebernehmen` (2026-11-03, 256 MiB): Antwortzeit auf `get_overlay_list` während des Übernehmens höchstens 25 ms.

- Nur der Kern schreibt Dateien; Änderungen an Overlays und `liste.json` bleiben in der Hauptschleife.
- Zwei Änderungen mit derselben Datei gleichzeitig: Die zweite wartet auf die erste und findet dann die Kopie vor (eine Kopie, Protokoll «war schon vorhanden»).
- Wird das Overlay oder die Quelle während des Übernehmens gelöscht, antwortet der Kern mit `change_result` `unknown_overlay` bzw. `unknown_source`; die Kopie bleibt in `media/` (gleicher Inhalt wird später wieder verwendet).
- Beim Beenden (SIGTERM, SIGINT, `quit_request`) bricht der Kern laufende Übernahmen ab; die vorläufige Datei verschwindet (`QSaveFile::cancelWriting`), unter dem endgültigen Namen bleibt nichts. Protokoll: «N Übernahmen abgebrochen (… ms)».
- Seit Version 10 (P10b) auch `add_media`. Jede Übernahme bekommt eine Nummer und erscheint in `import_progress` (Punkt 73). `cancel_import` bricht sie ab (`MediaImporter::cancel`): Die vorläufige Datei verschwindet; war die Kopie schon fertig und neu, löscht der Kern sie, sobald keine Übernahme mehr läuft und keine Quelle sie nutzt. In `media/` bleibt nichts zurück (geprüft in `tst_uebernehmen` und `tst_fensterbearbeiten`). Die Änderung bekommt `change_result` `canceled`, `cancel_import` selbst `ok: true`.
- Nach jeder Übernahme trägt der Kern die Datei mit ihrem ursprünglichen Namen in `medien.json` ein (auch bei `add_image_source` usw.); war der Inhalt schon da, bleiben Name und Ordner.
- Schalter `DSS_CORE_IMPORT_THREAD` (Standard ON). OFF: wie bis P10a in der Hauptschleife, ohne `import_progress` und ohne Abbrechen.

Vorläufige Dateien, die nach einem Absturz übrig bleiben könnten (`<SHA-256>.<Endung>.XXXXXX`), löscht der Kern beim Start nach dem Nehmen der Sperre (Protokoll «Aufräumen media/: N vorläufige Dateien von QSaveFile gelöscht (… Byte)»). Muster und Quellen in `src/common/mediaimport.h`.

### Häufige Änderungen zusammenfassen

Hält der Nutzer eine Pfeiltaste in einem Zahlenfeld gedrückt, entstehen viele Änderungen pro Sekunde. Zwei Stufen verhindern, dass der Kern überlastet wird oder die Datei bei jedem Schritt schreibt:

1. **Fenster** (`CoreClient::sendChange` mit Schlüssel, zum Beispiel Feld und Quelle; beim Ziehen auf der Leinwand seit P09 ein `update_source` mit `x`, `y`, `width`, `height`, `rotation` (seit P09b auch `flip_horizontal`, `flip_vertical`; ebenso die Befehle «Transformieren») unter dem Schlüssel «<Quelle>/geometry», Auflösung unter «<Overlay>/size»): Je Schlüssel ist höchstens eine Änderung unterwegs. Eine neue Änderung, bevor `change_result` da ist, wird zurückgehalten und ersetzt eine schon zurückgehaltene; nach der Antwort geht die letzte los. Gemessen in `tst_bearbeiten` (2026-11-03): 200 Schritte → 3 Änderungen an den Kern, der letzte Wert kommt an.
2. **Kern** (Abschnitt «Speichern»): Jede Änderung gilt sofort im Speicher und geht sofort an alle Fenster; die Datei schreibt er später.

### Speichern

| Punkt | Festlegung |
|---|---|
| Overlay-Dateien | nach 300 ms ohne weitere Änderung, spätestens 1000 ms nach der ersten noch nicht gespeicherten Änderung (`SaveScheduler`); atomar (`QSaveFile`) |
| Sofort geschrieben | Anlegen, Kopieren, Löschen eines Overlays, `liste.json`, `medien.json` (seit P10b), Kopien im Datenordner |
| Beim Beenden | vor dem Ende (`quit_request`, SIGTERM, SIGINT) und vor dem Neuladen (SIGHUP) speichert der Kern alles Offene |
| `kill -9` / Absturz | höchstens etwa die Änderungen der letzten Sekunde gehen verloren |
| Fehler | Kann eine Datei nicht geschrieben werden, schreibt der Kern das ins Protokoll (kritisch), schickt `error` `save_failed` an alle und versucht es mit der nächsten Änderung und beim Beenden wieder. Im Speicher bleibt die Änderung gültig |

## Einstellungen (P10-vor)

Einstellungen des Kerns stehen in `kern.ini` im Ordner der Einstellungen der Version: `~/.config/dons-streaming-studio/kern.ini` (Version im Einsatz), `~/.config/dons-streaming-studio-entwicklung/kern.ini` (Version in Arbeit); anderer Pfad: `dss-core --einstellungen PFAD`. Nur der Kern schreibt die Datei, atomar (`QSaveFile`). Code: `src/common/coresettings.h/.cpp`. Seit P10 wirken beide Werte sofort: Der Overlay-Server startet mit den neuen Werten neu, und die Adresse der Browserquelle ändert sich (`browser_source`).

```ini
[overlay-server]
port=8081
adresse-im-heimnetz=192.0.2.9

[obs]
aktiv=nein
adresse=
port=4455
[ton-video]
ausgang=
versatz_ms=0
[ton-aktionen]
ausgang=
versatz_ms=0
[twitch]
aktiv=nein
client-id=
[kamera-dienst]
aktiv=nein
adresse=
port=8093
[youtube]
aktiv=nein
client-id=
kontingent=10000
[farbwahl]
kosten=250
halbwertszeit_min=30
```

| Wert | Festlegung |
|---|---|
| `port` | Port des Overlay-Servers. Standard 8080 im Einsatz, 8081 in Arbeit (beide Versionen können gleichzeitig laufen). Gültig **1024 bis 32767**: Ports unter 1024 darf unter Linux nur ein Prozess mit besonderen Rechten öffnen (`/proc/sys/net/ipv4/ip_unprivileged_port_start` = 1024); ab 32768 vergibt Linux Ports für ausgehende Verbindungen (`/proc/sys/net/ipv4/ip_local_port_range` = 32768 60999), ein Port dort kann beim Start des Servers zufällig belegt sein. Werte gemessen auf dem Studio-PC am 2026-11-03 mit `cat`. Quelle: ip(7), https://man7.org/linux/man-pages/man7/ip.7.html |
| `adresse-im-heimnetz` | IPv4-Adresse des Studio-PCs, vier Zahlen 0 bis 255 ohne führende Nullen; nicht 0.0.0.0, 127.x.x.x und ab 224.0.0.0. Leer erlaubt. Ist sie leer (beim Start oder später, zum Beispiel ohne Kabel beim Start), prüft der Kern seit P10b (Punkt 85) alle 2 s die Standardroute und trägt, sobald es eine gibt, die Adresse ihrer Netzwerkkarte ein, schreibt die Datei, schickt `settings` an alle und startet den Overlay-Server mit der Adresse neu (`HomeAddressWatcher` in `src/common/coresettings.h`); ein Neustart ist nicht nötig. Eine eingetragene Adresse ermittelt er nie neu. Bei ungültiger Datei trägt er nichts ein. Standardroute: die erste Zeile in `/proc/net/route` mit `Destination` und `Mask` 00000000 und gesetztem Flag `RTF_UP` (0x0001, `/usr/include/linux/route.h`) (wie die LAN-Anzeige, `defaultRouteInterface` in `src/common/systemstats.h`; Quelle: proc_pid_net(5), https://man7.org/linux/man-pages/man5/proc_pid_net.5.html, und route(8)), Adresse: die erste IPv4-Adresse dieser Karte, die nicht 127.x.x.x und nicht 169.254.x.x ist (`QNetworkInterface::interfaceFromName`, https://doc.qt.io/qt-6.8/qnetworkinterface.html). Ohne IPv4-Standardroute bleibt der Wert leer (Warnung im Protokoll), neuer Versuch nach 2 s. Seit P10 (Punkt 78) nimmt `update_settings` nur eine Adresse an, die eine Netzwerkkarte dieses PCs gerade hat (`QNetworkInterface::allAddresses`, IPv4 ohne 127.x.x.x), sonst «192.0.2.1 gehört nicht zu diesem PC. Adressen dieses PCs: 192.0.2.9.»; die bisherige Adresse darf bleiben, auch wenn sie gerade fehlt (Kabel) |
| `[obs] aktiv` | `ja` oder `nein`, Standard `nein`. «Mit OBS verbinden» im Dialog; braucht eine Adresse (P10c) |
| `[obs] adresse` | Adresse von obs-websocket auf dem Streaming-PC: Buchstaben, Ziffern, `.` und `-`, leer erlaubt. Nicht auf Adressen dieses PCs beschränkt, die Tests nutzen `127.0.0.1` |
| `[obs] port` | Port von obs-websocket, 1 bis 65535, Standard 4455 |
| `[ton-video] ausgang` | seit P12b b3: Ausgang für den Ton der Videos, `node.name` in PipeWire (wie `audio_outputs.devices[].name`); leer = kein Ausgang, kein Ton (Standard, ein neuer Kern hat «Kein Ausgang», Entscheid 6 vom 2026-11-12). Höchstens so lang wie im Code (`kAudioOutputMaxLength`), ohne Steuerzeichen und ohne Leerzeichen am Rand. Ein Name, den es gerade nicht gibt, ist erlaubt (Zustand `missing`) |
| `[ton-video] versatz_ms` | seit P12b b3: Versatz in ms, −500 bis +500, Standard 0. Bedeutung: Weg des Tons hinter dem Ausgang (Mischpult, Streaming-PC); so viel früher spielt der Kern. Vorzeichen und Bereich sind eine Annahme bis zum Handtest H2 |
| `[twitch] aktiv` | seit P13: `ja` oder `nein`, Standard `nein`. «Mit Twitch verbinden» im Dialog; braucht die Client-ID |
| `[twitch] client-id` | seit P13: Client-ID der bei Twitch registrierten App, eine für Kanal und Bot. Nur Buchstaben und Ziffern, höchstens 64 Zeichen (`kTwitchClientIdMaxLength`), leer erlaubt. Eintragen mit `scripts/twitch-einrichten.sh` oder `dss-cli einstellung-twitch-client-id`; eine neue Client-ID lädt die Anbindung neu (laufende Anmeldungen enden). Das Client Secret steht nicht hier, sondern in `twitch-client-secret.cred` |

| `[ton-aktionen] ausgang` | seit P14 t: Ausgang für die Töne des Chat-Bots, Regeln wie `[ton-video] ausgang`, Standard leer. Eigener Strom (`dss_core_ton_aktionen` bzw. `dss_core_entwicklung_ton_aktionen`), nur offen, solange ein Ausgang gewählt ist |
| `[ton-aktionen] versatz_ms` | wird gelesen und geschrieben wie bei `[ton-video]`, wirkt aber nicht (Töne ohne Bild) |
| `[kamera-dienst] aktiv` | seit P15 d2: `ja` oder `nein`, Standard `nein`. Braucht eine Adresse |
| `[kamera-dienst] adresse` | seit P15 d2: Adresse des Kamera-Dienstes auf dem Streaming-PC, Regeln wie `[obs] adresse` (Tests nutzen `127.0.0.1`) |
| `[kamera-dienst] port` | seit P15 d2: 1 bis 65535 wie `[obs] port`, Standard 8093. Neue Werte wirken sofort (neuer Versuch der Verbindung) |
| `[youtube] aktiv` | seit P16 A12: `ja` oder `nein`, Standard `nein`. «Mit YouTube verbinden» im Dialog; braucht die Client-ID |
| `[youtube] client-id` | seit P16 A12: Client-ID der App bei Google (Typ «Desktop-App»). Buchstaben, Ziffern, `.`, `_`, `-`, höchstens 128 Zeichen (`kYouTubeClientIdMaxLength`), leer erlaubt. Schreibweise mit Bindestrich wie `[twitch] client-id`. Eine neue Client-ID lädt die Anbindung neu (eine laufende Anmeldung endet). Das Client Secret steht nicht hier, sondern in `youtube-client-secret.cred` |
| `[youtube] kontingent` | seit P16 A12: Tagesgrenze in Einheiten, 100 bis 1 000 000, Standard 10 000 (`kYouTubeQuotaDefault`). Ab 95 % hält der Kern die Abfragen bis zum nächsten Tag nach Pazifikzeit an (`YouTubeQuota`) |
| `[farbwahl] kosten` | seit P16 B6: Kosten der sechs Belohnungen «Farbe: …» in Kanalpunkten, 1 bis 1 000 000, Standard 250 (Abschnitt «Hintergrund und Farbwahl») |
| `[farbwahl] halbwertszeit_min` | seit P16 B6: Halbwertszeit des Gewichts in Minuten, 1 bis 1440, Standard 30 |
| `[farbwahl] modus` | seit P17 B1: `kanalpunkte` (Standard) oder `automatisch` (Durchlauf, Abschnitt «Hintergrund und Farbwahl») |
| `[farbwahl] runde_min` | seit P17 B1: Minuten für eine Runde durch den Farbkreis im Modus `automatisch`, 1 bis 10, Standard 5 |

Ein Abschnitt je Zweck: `[ton-video]` (Kennung des Zwecks in der Schnittstelle: `video`) und seit P14 t `[ton-aktionen]` (`aktionen`, Töne des Chat-Bots, Plan P14 Abschnitt 4.3). Weitere Zwecke (Musikplayer) kommen als eigene Abschnitte dazu (Antwort 2 des Nutzers vom 2026-11-09). Ein Kern vor P14 t liest eine `kern.ini` mit `[ton-aktionen]` nicht («unbekannter Abschnitt»). Programme vor P12b lesen eine `kern.ini` mit `[ton-video]` nicht («unbekannter Abschnitt»); das betrifft nur das Zurückgehen auf eine ältere Version.

Das Passwort von OBS steht nicht in `kern.ini` (Regel 12), sondern verschlüsselt in `obs-passwort.cred` neben ihr, Rechte 0600, je Version getrennt (`src/obs/obssecretstore.h`, `systemd-creds --user`, Entscheid F1). Der Kern ruft `systemd-creds` über `QProcess` mit stdin und stdout auf, das Passwort steht nie in der Befehlszeile. Quelle: https://www.freedesktop.org/software/systemd/man/latest/systemd-creds.html. Grenze: Andere Programme desselben Benutzers könnten es ebenfalls entschlüsseln, und der Host-Schlüssel liegt auf derselben Platte.

Ist die Datei ungültig (unbekannte Angabe oder Abschnitt, doppelte Angabe, ungültiger Wert), gelten die Standardwerte, der Kern schreibt eine Warnung ins Protokoll, überschreibt die Datei nicht und weist `update_settings` ab, bis sie von Hand repariert oder mit `reset_settings` zurückgesetzt ist (unten).

### `settings` (Kern → Fenster)

Antwort auf `get_settings` und nach jeder Änderung an **alle** begrüssten Verbindungen.

| Feld | Typ | Bedeutung |
|---|---|---|
| `port` | ganze Zahl | Port |
| `home_address` | Text | Adresse im Heimnetz, leer = nicht gesetzt |
| `port_min`, `port_max` | ganze Zahlen | gültiger Bereich (1024, 32767); das Fenster stellt sein Zahlenfeld danach ein |
| `file` | Text | Pfad von `kern.ini` |
| `settings_error` | Text oder `null` | Meldung, wenn die Datei ungültig ist |
| `obs_enabled`, `obs_host`, `obs_port` | wahr/falsch, Text, ganze Zahl | Abschnitt `[obs]`, seit Version 11 |
| `obs_password_set` | wahr/falsch | Ein Passwort ist gespeichert. Der Wert selbst geht nie an ein Fenster (Regel 12), seit Version 11 |
| `audio_routes` | Objekt | seit Version 12: je Zweck (`video`, seit Version 16 auch `aktionen`) ein Objekt mit `output` (Text, leer = kein Ausgang) und `offset_ms` (ganze Zahl) aus `[ton-video]` bzw. `[ton-aktionen]` |
| `audio_offset_min_ms`, `audio_offset_max_ms` | ganze Zahlen | seit Version 12: gültiger Bereich des Versatzes (−500, 500); das Fenster stellt sein Feld «Versatz» danach ein |
| `twitch_enabled`, `twitch_client_id` | wahr/falsch, Text | Abschnitt `[twitch]`, seit Version 14 |
| `twitch_client_secret_set` | wahr/falsch | Ein Client Secret von Twitch ist gespeichert; der Wert geht nie an ein Fenster, seit Version 14 |
| `camera_enabled`, `camera_host`, `camera_port` | wahr/falsch, Text, ganze Zahl | Abschnitt `[kamera-dienst]`, seit Version 19 |
| `youtube_enabled`, `youtube_client_id`, `youtube_quota` | wahr/falsch, Text, ganze Zahl | Abschnitt `[youtube]`, seit Version 21 (P16 A12) |
| `youtube_client_secret_set` | wahr/falsch | Ein Client Secret von Google ist gespeichert; der Wert geht nie an ein Fenster, seit Version 21 |
| `youtube_quota_min`, `youtube_quota_max` | ganze Zahlen | gültiger Bereich des Kontingents (100, 1 000 000), seit Version 21 |
| `color_vote_cost`, `color_vote_half_life_min` | ganze Zahlen | Abschnitt `[farbwahl]`, seit Version 22 (P16 B6); auch in `update_settings` |
| `color_mode`, `color_cycle_min` | Text, ganze Zahl | `[farbwahl] modus` als `points` oder `auto` (seit Version 25 auch `fixed` für `fest`) und `runde_min`, seit Version 24 (P17 B1); auch in `update_settings` (Teiländerung; ein anderer Text als `points`/`auto`/`fixed` ist `invalid_message`, eine Runde ausserhalb 1 bis 10 lehnt der Kern ab) |
| `color_fixed_hue` | Zahl | `[farbwahl] farbton`, fester Farbton in Grad im Modus `fixed`, 0 bis 359,5 in Schritten von 0,5 (Standard 195), seit Version 25 (P17b-1); auch in `update_settings` (Teiländerung; keine Zahl ist `invalid_message`, einen Wert ausserhalb lehnt der Kern ab) |

```json
{"audio_offset_max_ms":500,"audio_offset_min_ms":-500,"audio_routes":{"aktionen":{"offset_ms":0,"output":""},"video":{"offset_ms":0,"output":""}},"camera_enabled":false,"camera_host":"","camera_port":8093,"file":"/home/benutzer/.config/dons-streaming-studio-entwicklung/kern.ini","home_address":"<Adresse im Heimnetz>","obs_enabled":false,"obs_host":"","obs_password_set":false,"obs_port":4455,"port":8081,"port_max":32767,"port_min":1024,"settings_error":null,"twitch_client_id":"","twitch_client_secret_set":false,"twitch_enabled":false,"type":"settings","youtube_client_id":"","youtube_client_secret_set":false,"youtube_enabled":false,"youtube_quota":10000,"youtube_quota_max":1000000,"youtube_quota_min":100}
```

### `update_settings` (Fenster → Kern)

Felder: `request_id` (wie bei Änderungen), dazu mindestens eines von `port` (ganze Zahl), `home_address` (Text, leer erlaubt) und seit Version 11 `obs_enabled`, `obs_host`, `obs_port` und `obs_password` (Text: fehlt = behalten, leer = löschen), seit Version 12 `audio_routes` (je Zweck ein Objekt mit `output` und/oder `offset_ms`, mindestens eines; unbekannter Zweck: `rejected` «Unbekannter Zweck des Tons «x».»), seit Version 14 `twitch_enabled`, `twitch_client_id` (Buchstaben und Ziffern, höchstens 64; eingeschaltet nicht leer) und `twitch_client_secret` (wie `obs_password`; verschlüsselt nach dem Passwort, vor `kern.ini`), seit Version 19 `camera_enabled`, `camera_host`, `camera_port` (eingeschaltet braucht es eine Adresse; gleiche Werte lassen die Verbindung unberührt, ein neuer Versuch kommt ohnehin alle 2 s), seit Version 21 (P16 A12) `youtube_enabled`, `youtube_client_id`, `youtube_quota` und `youtube_client_secret` (wie `twitch_client_secret`; verschlüsselt nach dem Secret von Twitch, vor `kern.ini`; ein Kern ohne YouTube weist es ab). Nur angegebene Werte ändern sich. Ein neuer Ausgang oder Versatz wirkt sofort, ohne Neustart. Steht `obs_enabled` darin, versucht der Kern die Verbindung zu OBS auch bei gleichen Werten neu: Damit wirkt «OK» nach einem Abbruch durch OBS. Das Passwort wird zuerst verschlüsselt, danach erst `kern.ini` geschrieben; `change_result` kann also später kommen. Der Kern prüft alle Werte; ist einer ungültig, ändert sich nichts und `change_result` hat `ok: false`, `code: rejected` und die Meldung, zum Beispiel «Port 80 ungültig, erlaubt sind 1024 bis 32767.». Sonst schreibt er die Datei, schickt `settings` an alle (auch an den Absender) und dann `change_result` `ok: true`. Ohne Wert oder mit falschem Typ: `change_result` `invalid_message` (bzw. `error`, wenn `request_id` fehlt).

```json
{"type":"update_settings","request_id":9,"port":8090}
{"type":"update_settings","request_id":10,"home_address":"192.0.2.9"}
{"type":"update_settings","request_id":11,"audio_routes":{"video":{"output":"alsa_output.<gerät>.analog-stereo","offset_ms":-40}}}
```

### `reset_settings` (Fenster → Kern, seit Version 9)

Punkt 77 (Entscheid 2026-11-03): Knopf «Auf Standardwerte zurücksetzen» im Dialog «Einstellungen», nur bei ungültiger Datei frei. Feld: `request_id`. Der Kern benennt die ungültige Datei in `kern.ini.ungueltig-<JJJJ-MM-TT_hh-mm-ss>` um (Ortszeit, 24 Stunden), schreibt eine neue mit den Standardwerten, trägt die Adresse im Heimnetz wieder aus der Standardroute ein, schickt `settings` an alle und dann `change_result` `ok: true` mit `warning` «Auf Standardwerte zurückgesetzt. Die ungültige Datei heisst jetzt kern.ini.ungueltig-2026-11-04_00-53-07.». Abgewiesen (`rejected`): Datei gültig («… ist gültig; nichts zurückgesetzt.»), Name schon vergeben, Umbenennen oder Schreiben fehlgeschlagen (dann bleibt alles wie vorher).

```json
{"type":"reset_settings","request_id":4}
```

`dss-cli einstellungen`, `einstellung-port PORT`, `einstellung-adresse ADRESSE` und seit Version 14 `einstellung-twitch-client-id ID` nutzen dieselben Nachrichten (`hello` mit `program` `dss-cli`, `src/common/coresession.h`). Läuft der Kern nicht, zeigt `einstellungen` die Datei an; ändern geht dann nicht (Exit-Code 4). Das Passwort von OBS lässt sich über `dss-cli` nicht setzen. Ausgang und Versatz des Tons zeigt `dss-cli einstellungen` noch nicht (offen, `docs/04-offene-punkte.md`); Lautstärke und Stumm der Videos zeigt `dss-cli quelle-liste` seit P12b b6.

### `twitch_login_start`, `twitch_login_cancel`, `twitch_logout` (Fenster → Kern, seit Version 14)

Felder: `request_id` und `account` (`channel` oder `bot`). Antwort `change_result`: `ok: true`, wenn angenommen (der Code kommt danach in `twitch_status`); `rejected`, wenn Twitch aus ist, die Client-ID fehlt oder der Kern ohne Twitch gebaut ist; `invalid_message` bei anderem `account`. Abmelden geht auch bei ausgeschaltetem Twitch und löscht die Datei des Kontos (`twitch-token.cred` bzw. `twitch-bot-token.cred`); beim Kanal trennt es EventSub.

```json
{"type":"twitch_login_start","request_id":5,"account":"bot"}
```

## Anbindung an Twitch (P13)

Der Kern hält die Anbindung in `TwitchService` (`src/twitch/twitchservice.h`): Anmeldung von Kanal und Bot mit Gerätecode, Helix, EventSub und «erste Nachricht im Stream» (`twitch-sitzung.json` im Datenordner). Die Ereignisse gehen auf den Ereignisfluss. Standardmässig aus (`kern.ini [twitch] aktiv=nein`). Token und Client Secret liegen verschlüsselt neben `kern.ini` (`twitch-token.cred`, `twitch-bot-token.cred`, `twitch-client-secret.cred`, `systemd-creds --user`). Mit Client Secret holt der Kern ein App-Token (Client Credentials, nur im Speicher) für das Abzeichen «Chat Bot». Für Tests ersetzt `dss-core --twitch-testserver http://127.0.0.1:PORT` alle Adressen von Twitch; jede andere Adresse bricht den Start mit Exit-Code 1 ab.

Ergänzt mit dem Bericht P13 (`docs/archiv/berichte/P13-bericht.md`); Einzelheiten und Quellen in den Kommentaren von `src/twitch/twitchauth.h`, `eventsubconnection.h` und `twitchservice.h`:

- **Anmeldung (je Konto, `TwitchAuth`):** Gerätecode über `POST /oauth2/device`, danach `POST /oauth2/token` im Abstand `interval`, bis der Nutzer bestätigt, der Code abläuft oder er abbricht. Vor dem Ablegen prüft `validate` Konto und Rechte. Rechte: Kanal alle Namen aus https://dev.twitch.tv/docs/authentication/scopes/ ausser denen für IRC (Entscheid «alles lesen und schreiben»), Bot `user:write:chat`, `user:bot`, `moderator:manage:announcements`. Ist ein Client Secret gespeichert, geht es beim Tausch und beim Erneuern mit.
- **Erneuern und Prüfen:** Erneuern 10 min vor Ablauf und nach 401 bei Helix (einmal, danach Wiederholung der Anfrage); das neue Refresh-Token wird sofort abgelegt. Abgewiesen: Zustand «abgelaufen», kein weiterer Versuch bis zur neuen Anmeldung. Netzfehler: neuer Versuch nach 2 s bis 60 s, ±20 %. `validate` beim Start und stündlich (Pflicht laut Twitch); fehlende Rechte erscheinen in `missing_scopes`. Bei 429 wartet Helix bis `Ratelimit-Reset` und wiederholt einmal.
- **EventSub (`EventSubConnection`, nur solange der Kanal angemeldet ist):** nach `session_welcome` die 10 Abos von P13 (`channel.chat.message`, `channel.follow`, `channel.subscribe`, `channel.subscription.message`, `channel.subscription.gift`, `channel.cheer`, `channel.raid`, `channel.channel_points_custom_reward_redemption.add`, `stream.online`, `stream.offline`) und die 3 von P16 A1 (`channel.chat.message_delete`, `channel.chat.clear_user_messages`, `channel.chat.clear`, Bedingung wie `channel.chat.message`: `broadcaster_user_id` und `user_id` des Kanals, Recht `user:read:chat`) parallel; dazu einmal `GET /helix/streams` für den Stream-Zustand beim Start (`twitch.stream_online` mit `at_start: true`, nur einmal je Start des Kerns). Keepalive von Twitch plus 5 s, sonst neu verbinden; bei `session_reconnect` schliesst der Kern die alte Verbindung erst nach dem Welcome der neuen. `revocation` mit `authorization_revoked` setzt die Anmeldung des Kanals auf «abgelaufen». Doppelte `message_id` (die letzten 500) werden übergangen. Verlorene Ereignisse liefert Twitch nicht nach.
- **Abzeichen «Chat Bot»:** aktiv nur mit App-Token (Client Credentials aus Client-ID und Secret, nur im Speicher, erneuert 10 min vor Ablauf und nach 401), `user:bot` beim Bot und `channel:bot` beim Kanal; sonst nennt `badge_problem` den Grund. Gesendet wird erst mit P14.
- **Protokoll:** nie Token, Secret, `device_code` oder `user_code`, keine Chat-Texte; Meldungen nennen nur Typ, Feld oder Grund.

## Anbindung an YouTube (P16 A12, seit Version 21)

Der Kern hält die Anbindung in `YouTubeCore` (`src/core/youtubecore.h/.cpp`, nur mit dem Schalter `DSS_CORE_YOUTUBE`): Anmeldung (`YouTubeAuth`, P16 A10), Live-Chat (`YouTubeLiveChat`, P16 A11) und Kontingent (`YouTubeQuota`) zusammen. Standardmässig aus (`kern.ini [youtube] aktiv=nein`). Aus oder ohne Client-ID ist alles angehalten; die Dateien bleiben. Token und Client Secret liegen verschlüsselt neben `kern.ini` (`youtube-token.cred`, `youtube-client-secret.cred`, `systemd-creds --user`, Namen `dss-youtube-token` und `dss-youtube-client-secret`). Für Tests ersetzt `dss-core --youtube-testserver http://127.0.0.1:PORT` alle Adressen von Google; jede andere Adresse bricht den Start mit Exit-Code 1 ab.

- **Kontingent (Entscheid A12):** Der Verbrauch des Tages liegt in `youtube-kontingent.json` im Datenordner (`{"day":"JJJJ-MM-TT","used":N,"quota_exceeded":wahr/falsch}`, Tag nach Pazifikzeit), damit ein Neustart am selben Tag nicht bei 0 beginnt; ein fremder Tag zählt nicht. Geschrieben bei jeder Änderung des Zustands, sonst höchstens alle 60 s und beim Beenden. Die Abfragen buchen ohne Änderung des Zustands; der Kern prüft darum alle 5 s, ob sich der Verbrauch geändert hat, und schickt dann `youtube_status`. `channels.list` der Anmeldung zählt mit.
- **`connections.youtube`:** `off` (aus, ohne Client-ID, nicht angemeldet), `connecting` (Prüfung der Anmeldung läuft oder der Live-Chat wartet noch auf sie), `connected` (angemeldet, Suche nach dem Stream oder Live-Chat verbunden), `error` (Anmeldung abgelaufen oder ungültig, Abfragen wegen Kontingent angehalten, Fehler des Live-Chats). Kein aktiver Stream gilt als verbunden.
- **Protokoll:** nie Token, Secret, Adresse der Zustimmung oder `state`, keine Chat-Texte; die Zeile «Einstellungen YouTube: …» nennt nur ein/aus, ob die Client-ID gesetzt ist, und das Kontingent.
- **Chat-Quelle (P16 A13):** `youtube.chat_message`, `youtube.message_deleted` und `youtube.user_banned` vom Live-Chat gehen wie die Twitch-Typen an die Chat-Quellen, deren `platforms` YouTube einschliesst (`youtube` oder `both`); Symbol, Namensfarbe und Moderation im Abschnitt «Chat-Quelle». Ohne Anmeldung oder ohne aktiven Stream kommen keine YouTube-Nachrichten; `dss-cli probelauf-chat --plattform youtube` stellt sie nach.

### `youtube_status` (Kern → Fenster)

Geht nach `hello` an die neue Verbindung und bei jeder Änderung an alle. Ein Kern ohne YouTube schickt `enabled: false` und die Meldung «Kern ohne Anbindung an YouTube gebaut».

| Feld | Typ | Inhalt |
|---|---|---|
| `enabled` | wahr/falsch | Kern mit Anbindung an YouTube gebaut (ob sie eingeschaltet ist, steht in `settings` und in den Zuständen) |
| `account.state` | Text | `off`, `checking`, `ok`, `expired`, `error` (wie Twitch) |
| `account.message` | Text oder `null` | Meldung zum Zustand |
| `account.channel_id`, `account.channel_title` | Text oder `null` | Kanal aus `channels.list`, nur angemeldet |
| `account.login_pending` | Objekt oder `null` | laufende Anmeldung: `authorization_url` (Adresse der Zustimmung mit PKCE und `state`, nur für das Fenster) und `expires_at` (UTC, ISO 8601) |
| `chat.state` | Text | `off`, `no_login`, `searching`, `live`, `quota_stop`, `error` |
| `chat.message`, `chat.broadcast_title` | Text oder `null` | Meldung; Titel der Sendung, nur `live` |
| `quota.used`, `quota.limit`, `quota.stop_at` | ganze Zahlen | Verbrauch heute, Tagesgrenze, Grenze für den Halt (95 %) |
| `quota.stopped` | wahr/falsch | Abfragen angehalten |
| `quota.reset_at` | Text oder `null` | Beginn des nächsten Tages nach Pazifikzeit (UTC, ISO 8601), `null` nur ohne YouTube im Kern |

```json
{"account":{"channel_id":"UC123","channel_title":"Kanal","login_pending":null,"message":null,"state":"ok"},"chat":{"broadcast_title":null,"message":null,"state":"searching"},"enabled":true,"quota":{"limit":10000,"reset_at":"2026-12-03T08:00:00Z","stop_at":9500,"stopped":false,"used":12},"type":"youtube_status"}
```

### `youtube_login_start`, `youtube_login_cancel`, `youtube_logout` (Fenster → Kern)

Feld: `request_id`. Antwort `change_result`: `ok: true`, wenn angenommen (die Adresse der Zustimmung kommt danach in `youtube_status`, das Fenster öffnet sie im Browser); `rejected` «YouTube ist aus oder die Client-ID fehlt.» bzw. «Kern ohne Anbindung an YouTube gebaut.». Abmelden geht auch bei ausgeschaltetem YouTube, widerruft das Token bei Google und löscht `youtube-token.cred`.

```json
{"type":"youtube_login_start","request_id":7}
```

`dss-cli youtube-status` zeigt Anmeldung, Live-Chat und Kontingent (ohne die Adresse der Zustimmung).

## Kamera-Dienst (P15 d2, seit Version 19)

Der Kern hält die Verbindung zum Kamera-Dienst auf dem Streaming-PC (`docs/09-kamera-dienst.md`, Plan `docs/archiv/prompts/P15-kamera.md` Abschnitt 7) in `CameraServiceClient` (`src/camera/`, `dss_camera`, ohne Qt Gui und ohne `protocol.h`); angebunden an einer Stelle, `CoreService::setCameraService`. Schalter `DSS_CORE_CAMERA` (Standard ON, Regel 8: steuert Geräte an einem anderen PC). Standardmässig aus (`kern.ini [kamera-dienst] aktiv=nein`). Ablauf: `GET status`, dann der Ereignisstrom `GET events`; endet er, Zustand `error` und neuer Versuch nach 2 s. `connecting` nur beim ersten Versuch nach neuen Einstellungen, danach `error`, bis es klappt (wie OBS). Zwei Versionen (Einsatz und Arbeit) dürfen gleichzeitig verbunden sein. Code der Nachrichten: `src/common/cameraprotocol.h/.cpp`.

### `camera_service` (Kern → Fenster)

Nach `hello` und bei jeder Änderung von Zustand, Meldung oder Stand an alle.

| Feld | Typ | Inhalt |
|---|---|---|
| `state` | Text | `off` (aus), `connecting`, `connected`, `error`, `unavailable` (Kern ohne Kamera-Dienst gebaut, `DSS_CORE_CAMERA` aus) |
| `message` | Text oder `null` | Meldung zum Zustand, zum Beispiel «Kamera-Dienst unter 192.0.2.30:8093 nicht erreichbar. Neuer Versuch läuft.», bei `off` «Nicht eingerichtet oder abgeschaltet»; `null`, wenn verbunden |
| `status` | Objekt | letzter Stand von `GET status` des Dienstes, nachgeführt mit seinen Ereignissen `status`, `presets` (Listen nur mit `id` und `name`) und `lights`; bleibt bei `error` erhalten, leer bei `off`, nach neuen Einstellungen und bei `unavailable` |

```json
{"message":null,"state":"connected","status":{"api_version":1,"camera_presets":[{"id":"totale","name":"Totale"}],"cameras":[…],"fake":false,"light_presets":[],"lights":[…],"ok":true,"service_version":"…"},"type":"camera_service"}
```

### `camera_event` (Kern → Fenster)

Jedes Ereignis des Dienstes an alle, unverändert: `name` (`status`, `config`, `controls`, `presets`, `lights`) und `data` (ganzer neuer Stand des Teils, Aufbau in `docs/09-kamera-dienst.md`, «Ereignisse»). Ein Fenster, das die Bildwerte oder die ganzen Presets braucht, nimmt sie von hier; `camera_service` hat nur die Listen.

```json
{"data":{"camera":"bbbb:0002:SERIE0001","controls":[…]},"name":"controls","type":"camera_event"}
```

### `camera_call` und `camera_result` (Fenster → Kern → Fenster)

`camera_call`: `request_id`, `method` (`GET`, `PUT`, `POST`, `DELETE`), `path` (relativ zu `/api/v1/`, zum Beispiel `camera-presets/totale/recall`), `body` (Objekt oder `null`/fehlt = ohne Inhalt). Der Kern reicht die Anfrage nur weiter, wenn Methode und Pfad in der **festen Liste** stehen (`checkCameraCall` in `cameraprotocol.h`; Plan Abschnitt 4 und `docs/09-kamera-dienst.md`, «Anfragen»):

`GET status`; `GET`, `PUT cameras/*/controls`; `GET`, `PUT cameras/*/config`; `POST cameras/*/move`, `…/stop`, `…/step`, `…/home`, `…/wake`, `…/sleep`; `POST camera-presets`; `GET`, `PUT`, `DELETE camera-presets/*`; `POST camera-presets/*/save-current`, `…/recall`; `PUT lights/*` (auch `lights/all`); `POST lights`; `POST lights/check` (P15 e4); `PUT lights/*/config`; `DELETE lights/*`; dasselbe für `light-presets` wie für `camera-presets`; `GET export`. `*` ist genau ein Teil des Pfads aus Buchstaben, Ziffern und `. _ ~ : % -`, nicht `.` oder `..`. `GET events` fehlt absichtlich: Den Strom hält der Kern selbst. Den Inhalt prüft der Dienst; kommt dort ein Feld dazu, bleibt diese Schnittstelle gleich.

`camera_result` nur an den Absender: `request_id`, `status` (HTTP-Status des Dienstes), `body` (Antwort des Dienstes, auch bei Fehlern mit `ok`, `code`, `message`), `error` (Text oder `null`). `status` 0 heisst «keine Antwort des Dienstes»: nicht erlaubte Anfrage (dann geht nichts an den Dienst, Warnung im Protokoll), nicht verbunden, Zeitgrenze (15 s, Wecken der Tiny 2 dauert bis 10 s), Kern ohne Kamera-Dienst gebaut; der Grund steht in `error`, `body` ist leer. Fehlt `request_id`, antwortet der Kern mit `error` `invalid_message`; sonst kommt ein ungültiges `camera_call` als `camera_result` mit `status` 0. Ins Protokoll kommen nur Methode, Pfad, Status und `code`, nie der Inhalt; Antworten 200 nicht (Bewegungen kommen alle 200 ms).

**Reihenfolge (P15 f2a, Punkt 129; Format unverändert, Version 19):** Der Kern schickt je Ziel die nächste schreibende Anfrage erst, wenn die vorige beantwortet ist (oder nach ihrer Zeitgrenze). Ziele: eine Lampe (`lights/<id>`, `lights/<id>/config`), «Licht» als Ganzes (`lights/all`, `POST lights`, alles unter `light-presets/`; wartet auf jede Lampe und jede Lampe darauf), eine Kamera (`cameras/<id>/…`), «Kamera» als Ganzes (alles unter `camera-presets/`). Ohne Warten: `GET`, `POST lights/check`, `move` und `stop` (Bewegen beim Halten darf nicht stocken; ohne `move` hält der Dienst nach 500 ms an). Wartet schon eine `PUT` mit gleichem Pfad und gleichen Feldern, ersetzt die neue deren Inhalt; beide `camera_result` kommen mit der Antwort des neuen Werts (kein falscher Fehler, nur der letzte Wert geht an den Dienst). Nicht zusammengefasst werden andere Felder, `"toggle"`, `POST` und `DELETE`. Dasselbe gilt für die Schritte «Kamera-Position» und «Licht-Preset» des Aktionssystems (`CameraActions`), sie laufen über denselben Kamera-Client.

```json
{"body":null,"method":"POST","path":"camera-presets/totale/recall","request_id":4,"type":"camera_call"}
{"body":{"ok":true},"error":null,"request_id":4,"status":200,"type":"camera_result"}
{"body":{},"error":"Anfrage «GET events» an den Kamera-Dienst ist nicht erlaubt.","request_id":5,"status":0,"type":"camera_result"}
```

**Werkzeug:** `dss-cli kamera-status` (Zustand, Meldung, `status` als JSON), `kamera-preset ID` und `licht-preset ID` (`POST camera-presets/ID/recall` bzw. `light-presets/ID/recall`), `kamera-aufruf METHODE PFAD [JSON]` (Pfad mit oder ohne `/api/v1/`, Methode auch klein; dieselbe feste Liste, sonst Exit-Code 2). Ausgabe: `body` als JSON; Exit-Code 1 bei `status` 0 oder ausserhalb 200–299.

## Hintergrund und Farbwahl (P16 B, seit Version 22)

Code im Kern: `src/core/colorcore.cpp` (Teil von `CoreService`); Prüfen der Bilder in `src/common/backgroundfiles.h/.cpp` (ohne Qt Gui). Tests: `tst_overlayserver` (Prüfen, Liefern, Nachführen), `tst_protocol` (Nachricht), `tst_configpaths` (Ort). Seit B6: `tst_kernfarbwahl` (Kern als Prozess gegen den Testserver von Twitch), `tst_kerneinstellungen` (`[farbwahl]`), `tst_overlayserver` (`event: hue`), `tst_protocol` (`color_vote`), Helix in `src/twitch/helixrewards.h/.cpp`, Modell in `src/common/colorvote.h/.cpp`.

### Bilder des Nutzers (P16 B2)

Ort: `~/.config/dons-streaming-studio/hintergrund/` (`userBackgroundDir()`, `src/common/configpaths.h`) für beide Versionen, nur lesen, wie `symbole/`. Dateien: `bild.jpg` (JPEG), `maske-wellen.png` und `maske-glow.png` (PNG mit Alpha: Farbtyp 4 oder 6 oder Chunk `tRNS`). Sie kommen nie ins Repo. Der Kern prüft beim Start und alle 10 s; eine Datei wird nur neu gelesen, wenn sich Änderungszeit oder Grösse geändert haben. Geprüft werden die ersten Bytes (nicht die Endung), höchstens 20 MiB, Masse 1 bis 8192 Pixel je Seite (JPEG aus dem ersten `SOFn`, PNG aus `IHDR`). Quellen: PNG https://www.w3.org/TR/png-3/, JPEG ITU-T T.81 https://www.w3.org/Graphics/JPEG/itu-t81.pdf. Protokoll (Info): «Hintergrund: bild.jpg 1920 × 1080, SHA-256 …», «… fehlt», bei ungültiger Datei eine Warnung mit der Meldung.

### `background_files` (Kern → Fenster)

Nach `hello` und bei jeder Änderung an alle:

```json
{"type":"background_files",
 "image":{"present":true,"sha256":"<64 Zeichen 0-9a-f>","width":1920,"height":1080,"error":null},
 "waves":{"present":true,"sha256":null,"width":0,"height":0,"error":"maske-wellen.png: PNG ohne Alpha (Maske braucht Durchsichtigkeit)"},
 "glow":{"present":false,"sha256":null,"width":0,"height":0,"error":null}}
```

Gültig ist eine Datei mit `present` true und `error` null; nur dann stehen `sha256`, `width` und `height` (je über 0). Fehlt sie, ist alles leer; ist sie ungültig, steht nur die Meldung. Widersprüchliche Angaben weist `parseBackgroundFiles` ab. Fehlt eine Datei oder ist sie ungültig, zeichnen beide Zeichner die Grundfarbe `#0d0b0a` und die Leiste (Plan P16, 5.1).

### Farbwahl mit Kanalpunkten (P16 B6)

Sechs Belohnungen «Farbe: Rot», «Orange», «Grün», «Türkis», «Blau», «Violett» (Farbton 25, 60, 145, 195, 255, 305 Grad, OKLCH). Jede Einlösung legt ihre Kosten auf ihre Farbe; das Gewicht verblasst mit der Halbwertszeit. Ziel «Spitze mit Nachbarn» (Plan P16, 5.3). Neu gerechnet bei jeder Einlösung und jede Minute; ein neues Ziel gilt erst ab 2 Grad Änderung und beginnt einen Übergang von 4 s ab dem gerade gezeigten Farbton (das erste Ziel ohne früheres: seit P17b-3 ab dem festen Farbton `[farbwahl] farbton`, davor ohne Übergang). Ohne Stimme zeigt der Regler im Modus «Kanalpunkte» den festen Farbton (seit P17b-3; davor den Farbton der Quelle).

- **Stand:** `<Datenordner>/farbwahl.json` (Format in `colorvote.h`), atomar, 1 s nach einer Änderung und beim Beenden. Ungültige Datei: Meldung im Protokoll und in `color_vote.file_error`, leerer Stand, die Datei wird nie überschrieben; Zurücksetzen und Anlegen werden dann abgewiesen.
- **Einstellungen:** `kern.ini [farbwahl]` mit `kosten` (1 bis 1 000 000, Standard 250) und `halbwertszeit_min` (1 bis 1440, Standard 30); in `settings` und `update_settings` als `color_vote_cost` und `color_vote_half_life_min`. Neue Kosten gehen bei «OK» auch an die Belohnungen auf Twitch, die das Studio angelegt hat (nur wo die Kosten dort anders sind).
- **Einlösungen:** `twitch.reward_redeemed` mit der Kennung einer der sechs Belohnungen wird gezählt (Zeitpunkt des Ereignisses), danach bei eigenen Belohnungen auf Twitch erledigt (`FULFILLED`), auch wenn die Einlösung schon gezählt war. Fremde Belohnungen (gleicher Titel, von einem anderen Programm angelegt) zählen, werden aber nicht erledigt: Twitch erlaubt das nur der App, die die Belohnung angelegt hat.
- **Nachholen:** Sobald der Kanal angemeldet ist, liest der Kern je eigene Belohnung die offenen Einlösungen (`UNFULFILLED`, bis 10 Seiten zu 50), zählt sie mit ihrem Zeitpunkt und erledigt sie. Die letzten 500 gezählten Kennungen verhindern doppeltes Zählen.
- **Anlegen** nur auf `color_rewards_create` (Knopf des Nutzers): Zuerst alle Belohnungen des Kanals; was es mit bekannter Kennung schon gibt, bleibt; gleicher Titel ohne bekannte Kennung gilt als fremd; die übrigen legt der Kern an (Kosten aus `[farbwahl]`, `background_color` = Farbe der Leiste, Text «Färbt den Hintergrund. Der Regler wandert dorthin, wo am meisten Kanalpunkte liegen.», ohne Eingabe, `should_redemptions_skip_request_queue` false).
- **Helix** (Token des Kanals, Recht `channel:manage:redemptions`): `GET`/`POST`/`PATCH /helix/channel_points/custom_rewards`, `GET`/`PATCH /helix/channel_points/custom_rewards/redemptions`. Quellen in `src/twitch/helixrewards.h`.
- **`dss-cli farbwahl`** zeigt Ziel, Punkte je Farbe, Belohnungen, Kosten und Halbwertszeit, seit P17 B1 auch Modus und Runde (im Durchlauf mit dem Farbton beim Senden, seit P17b-1 im Modus «Fest» mit dem festen Farbton); **`dss-cli farbwahl-modus kanalpunkte|automatisch|fest [--runde MIN] [--farbton GRAD]`** (seit P17 B1, `fest` und `--farbton` seit P17b-1) ändert `[farbwahl] modus`, `runde_min` und `farbton` über `update_settings` und zeigt danach Modus, Runde und Farbton (Exit-Code 2 bei falschem Modus, einer Runde ausserhalb 1 bis 10, einem Farbton ausserhalb 0 bis 359,5 oder nicht in Schritten von 0,5, `--farbton` ohne `fest`; 4 ohne Kern; Komma oder Punkt als Dezimalzeichen); **`dss-cli farbwahl-zuruecksetzen`** leert Punkte und Ziel ohne Rückfrage (Exit-Code 4, wenn der Kern nicht läuft).
- **Probelauf (P16 B9):** `dss-cli probelauf-farbe FARBE [PUNKTE] [--anzahl N] [--abstand MS]` legt nachgestellte `twitch.reward_redeemed` mit `"demo": true` in `data` auf den Fluss (Kennung der Belohnung `vorfuehrung-<Farbe>`, zum Beispiel `vorfuehrung-red`; ohne PUNKTE die Kosten aus `[farbwahl]`). Nur mit `dss-core --vorfuehrung`. Einlösungen mit `demo` zählt der Kern wie echte (auch mit diesen festen Kennungen), erledigt sie aber nie auf Twitch (kein `PATCH`). Die Marke `demo` ist bei jedem Typ erlaubt, nur mit dem Wert `true`. Seit P16 V1 geht der Probelauf über `demo_event` aus P16 A9 (Abschnitt «Chat-Quelle», «Probelauf»), das nur `--vorfuehrung` erlaubt.

### Durchlauf (P17 B1, seit Version 24)

Im Modus «Automatisch» (`[farbwahl] modus=automatisch`) läuft der Regler gleichmässig durch den Farbkreis, eine Runde (360 Grad) in `runde_min` Minuten: Farbton = normalize(`anchor_hue` + 360 × Alter des Ankers / `cycle_ms`) (`reglerHue` in `src/common/reglerstate.h`, gleich in `web/regler.js`). Der Kern schickt nur bei einer Änderung (Moduswechsel, neue Runde, neues Ziel, Zurücksetzen), nie im Takt; die Zeichner rechnen den Durchlauf selbst aus dem Anker.

- **«Kanalpunkte» → «Automatisch»** und **neue Runde** im Durchlauf: neuer Anker beim gerade gezeigten Farbton (auch mitten in einem Übergang), also ohne Sprung. Ohne Stimme beginnt der Durchlauf beim festen Farbton (seit P17b-3; davor bei 195 Grad).
- **«Automatisch» → «Kanalpunkte»:** Hat eine Farbe Gewicht oder gibt es ein Ziel, fährt der Regler mit dem Übergang von 4 s vom gezeigten Farbton zum Ziel der Abstimmung (ohne die Schwelle von 2 Grad); gibt es nur ein Ziel ohne Gewicht, wird der gezeigte Farbton das Ziel, der Regler bleibt stehen. Ohne jede Stimme fährt er seit P17b-3 in 4 s zum festen Farbton (davor blieb er stehen).
- **Einlösungen im Durchlauf** zählen weiter (Gewicht, Verblassen, `counted`, Erledigen auf Twitch), wirken aber nicht: Ein neues Ziel ändert den Anker nicht, und `event: hue` geht dafür nicht an die Seiten (die Fenster bekommen `color_vote` mit den neuen Punkten). Beim Wechsel zurück zählt der Stand von dann.
- **Neustart** im Modus «Automatisch»: Der Durchlauf beginnt beim gespeicherten Ziel (`hue` in `farbwahl.json`), sonst beim festen Farbton (seit P17b-3; davor bei 195 Grad). `farbwahl.json` ändert sein Format nicht.
- **Belohnungen pausieren** (P17 B2): Im Modus «Automatisch» sind die eigenen Belohnungen (`created`) auf Twitch pausiert (`is_paused` true, Twitch nimmt dann keine Einlösungen an), im Modus «Kanalpunkte» freigegeben. Der Kern gleicht das bei jedem Wechsel, beim Anmelden des Kanals und nach dem Anlegen ab, zusammen mit den Kosten: `GET`, dann je Belohnung höchstens ein `PATCH` mit den abweichenden Feldern `cost` und `is_paused`. Fremde Belohnungen (`foreign`) bleiben unberührt (Twitch erlaubt Änderungen nur der App, die sie angelegt hat). Mit `dss-core --vorfuehrung` nie pausieren oder freigeben. Scheitert ein `PATCH`, steht der Grund in `rewards.<farbe>.message` («Pause nicht geändert: …»).

### Modus «Fest» (P17b-1, seit Version 25)

Im Modus «Fest» (`[farbwahl] modus=fest`) steht der Regler still auf `[farbwahl] farbton` (0 bis 359,5 in Schritten von 0,5, Standard 195). Alle Hintergründe und Farbflächen haben diesen Farbton (seit P17b-3 gibt es keine Einstellung je Quelle mehr). Im Modus «Kanalpunkte» ist derselbe Farbton die Farbe, solange niemand gewählt hat (kein Ziel in `farbwahl.json`), mit demselben Übergang bei einer Änderung; im Modus «Automatisch» wirkt er nicht. Farbton am Regler = `transitionHue(fixed_from_hue, fixed_hue, Alter)`, ohne Farbstufen (`ReglerState::setFixed` in `src/common/reglerstate.h`, gleich in `web/regler.js`).

- **Wechsel nach «Fest»** (aus «Kanalpunkte» oder «Automatisch») und **neuer Farbton** im Modus «Fest»: Übergang von 4 s auf dem kürzesten Weg vom gerade gezeigten Farbton (auch mitten in einem Übergang) zum festen (seit P17b-3 auch aus «Kanalpunkte» ohne Stimme, dort ist der gezeigte Farbton der feste).
- **«Fest» → «Automatisch»:** neuer Anker beim gezeigten Farbton, wie aus «Kanalpunkte». **«Fest» → «Kanalpunkte»:** wie «Automatisch» → «Kanalpunkte» (Übergang zum Ziel mit Gewicht, ohne jede Stimme beim festen Farbton).
- **Zurücksetzen** im Modus «Kanalpunkte» (seit P17b-3): Übergang von 4 s vom gezeigten Farbton zum festen.
- **Einlösungen** zählen weiter und wirken erst nach dem Wechsel zurück auf «Kanalpunkte», wie im Durchlauf; `event: hue` geht für ein neues Ziel nicht an die Seiten.
- **Belohnungen** sind auf Twitch pausiert wie im Durchlauf (nur im Modus «Kanalpunkte» freigegeben; mit `--vorfuehrung` nie).
- **Neustart** im Modus «Fest»: gleich beim festen Farbton, ohne Übergang (`fixed_from_hue` = `fixed_hue`, `fixed_elapsed_ms` 4000). Protokoll des Kerns: «Farbwahl: fest auf 195.0 Grad», bei Wechseln «Farbwahl: fest, von 25.0 nach 100.0 Grad».

### `color_vote` (Kern → Fenster)

Nach `hello` und bei jeder Änderung an alle (Punkte ganzzahlig gerundet; das Verblassen ändert sie höchstens einmal pro Minute):

```json
{"type":"color_vote","hue":145.0,"from_hue":25.0,"transition_ms":4000,"elapsed_ms":1200,
 "points":{"red":250,"orange":0,"green":250,"turquoise":0,"blue":0,"violet":0},
 "rewards":{"red":{"state":"created","message":null},"green":{"state":"foreign","message":null},…},
 "half_life_min":30,"cost":250,"file_error":null,
 "mode":"auto","cycle_ms":300000,"anchor_hue":61.3,"anchor_elapsed_ms":2500,"clock_ms":8123456,
 "rewards_paused":false,"fixed_hue":195.0,"fixed_from_hue":195.0,"fixed_elapsed_ms":4000}
```

Seit Version 25 (P17b-1): `mode` auch `fixed`; dann `anchor_hue`, `anchor_elapsed_ms` `null`. `fixed_hue` (0 bis unter 360), `fixed_from_hue` (0 bis unter 360) und `fixed_elapsed_ms` (Alter des Übergangs beim Senden, höchstens 4000) sind seit Version 26 (P17b-3) in jedem Modus Pflicht (in Version 25 ausser bei `fixed` `null`). Im Modus `fixed` gelten `hue`, `from_hue` und `elapsed_ms` für die Abstimmung.

`hue` ist `null` ohne Stimme (dann gilt der feste Farbton, seit P17b-3; davor der Farbton der Quelle). Seit Version 24 (P17 B1): `mode` `points` oder `auto`; `cycle_ms` eine Runde laut `runde_min` (auch bei `points`); `anchor_hue` (0 bis unter 360) und `anchor_elapsed_ms` (Alter des Ankers beim Senden) nur bei `auto`, sonst `null`; `clock_ms` monotone Uhr des Kerns beim Senden (für den Lichtlauf der Farbflächen, alle Zeichner im Gleichtakt); `rewards_paused` true, wenn es eigene Belohnungen gibt und alle laut Twitch pausiert sind (zuletzt gelesener oder geänderter Stand, seit P17 B2). Im Modus `auto` gelten `hue`, `from_hue` und `elapsed_ms` für die Abstimmung, die Zeichner nehmen den Farbton aus dem Anker. `rewards.<farbe>.state`: `missing` (keine), `created` (vom Studio), `foreign` (fremd, wird nicht erledigt), `error` (Anlegen gescheitert, `message` mit dem Grund). `message` kann auch bei `created` stehen (Kosten oder Pause nicht geändert).

### `color_vote_reset` und `color_rewards_create` (Fenster → Kern)

Je `{"type": …, "request_id": N}`, Antwort `change_result`. `color_vote_reset` leert Gewichte und Ziel (die Rückfrage stellt das Fenster); Belohnungen und gezählte Kennungen bleiben. `color_rewards_create` braucht den angemeldeten Kanal (sonst `rejected`, «Der Kanal ist nicht bei Twitch angemeldet.»); scheitert eine Farbe, ist `ok` false und `message` nennt Farbe und Grund.

## Anbindung an OBS (P10c, T-05, E-29)

Code: `src/obs/` (`dss_obs`, ohne Qt Gui, bindet `protocol.h` nicht ein). Protokoll obs-websocket 5.x, RPC 1, Unterprotokoll `obswebsocket.json`, über Qt WebSockets. Quelle: https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md. Geprüft in `ctest` gegen einen Testserver auf `127.0.0.1` (`tests/obstestserver.h`), gegen das echte OBS nur im Handtest.

- **Verbinden:** `ObsConnection` verbindet sich, wenn `[obs] aktiv=ja`. Nach einem Fehlschlag neuer Versuch nach 2 s, Grenze je Versuch 5 s, Ping alle 5 s, ohne Antwort nach 10 s gilt die Verbindung als tot. Schliesst OBS mit 4009 (Anmeldung), 4010 oder 4011 (Version), versucht es der Kern nicht mehr, bis die Einstellungen sich ändern oder «OK» gedrückt wird; Knopf rot, Meldung in `obs_status`. OBS beschäftigt (Status 207): dieselbe Anfrage höchstens fünfmal nach je 1 s.
- **Ereignisfluss (Regel 14):** nicht gebaut, Punkt 92. `ObsConnection` gibt nach aussen nur `stateChanged` und `currentSceneChanged` mit eigenen Werten; verbunden an einer Stelle, `CoreService::setObsConnection`.
- **Quellen:** `ObsSources` hält die Zuordnung in `obs-quellen.json` (`docs/06-overlay-format.md`). Beim Verbinden und bei Änderungen in OBS gleicht der Kern ab (`GetInputList` mit `browser_source`, `GetInputSettings` je Quelle): Name nachführen, Quelle mit genau der richtigen Adresse übernehmen (Entscheid F10), Adresse und Grösse bei Unterschied mit `SetInputSettings` nachführen, auch nachträglich nach einem Neustart von OBS (F11). Fehlt eine Quelle, bleibt die Zuordnung auf `missing`; nichts wird von selbst angelegt (F7). Während eines Wechsels der Szenensammlung zählt `InputRemoved` nicht. Die Lage in der Szene fasst das Studio nie an. Es löscht nichts in OBS; beim Löschen eines Overlays kommt eine Warnung (F8).
- **Token:** Die Adresse mit Token steht in der Szenensammlung von OBS im Klartext, wie beim Eintragen von Hand. Sie steht nicht in `obs-quellen.json`, nicht in `obs_sources` und nicht im Protokoll.

## Overlay-Server (P10)

Der Kern liefert jedem Overlay eine Webseite für die Browserquelle in OBS (E-12, zweiter Zeichner K-01 bis K-08). Code: `src/server/` (`dss_server`, Schalter `DSS_CORE_OVERLAY_SERVER`, Standard ON), Seite: `web/overlay.html`, `web/overlay.js`. Begründung der Technik im Bericht `docs/archiv/berichte/P10-bericht.md`.

| Punkt | Festlegung |
|---|---|
| Technik | eigener kleiner HTTP/1.1-Server auf `QTcpServer` (Qt Network ist schon da; Qt HttpServer und Qt WebSockets sind nicht installiert, Regel 5). Änderungen als Server-Sent Events (`text/event-stream`): Der Kern schickt nur zur Seite, `EventSource` verbindet sich von selbst neu (https://html.spec.whatwg.org/multipage/server-sent-events.html). HTTP/1.1 nach RFC 9110 und RFC 9112 (https://www.rfc-editor.org/rfc/rfc9110, https://www.rfc-editor.org/rfc/rfc9112) |
| Adressen | nur IPv4: ein `QTcpServer` je Adresse, auf `127.0.0.1` und der «Adresse im Heimnetz» aus `kern.ini`, nie `QHostAddress::Any` (das nimmt auch IPv6 an). Port aus `kern.ini`. Gemessen am 2026-11-04 mit `ss -ltnH "sport = :24901"`: `192.0.2.9:24901` und `127.0.0.1:24901`; `ss -ltn6H` leer |
| Neue Einstellungen | Port oder Adresse geändert: Server schliesst alle Verbindungen und lauscht neu |
| Port belegt | Meldung in `server_status.problems` und im Protokoll (Warnung), zum Beispiel «Port 8081 ist belegt, vermutlich von DoNs Streaming Studio in Arbeit (/home/benutzer/DoNs_Streaming_Studio/build/src/core/dss-core) (Prozess 1234). Die Browserquelle ist nicht erreichbar. Anderen Port im Dialog «Einstellungen» wählen oder das Programm beenden.» Das Programm findet der Kern über `/proc/net/tcp` und `/proc/net/tcp6` (Zeilen im Zustand `0A` = LISTEN mit dem Port, Inode) und die Links `/proc/<pid>/fd/*` → `socket:[<inode>]`; heisst das Programm (`/proc/<pid>/exe`) `dss-core` und liegt unter `~/.local/opt/dons-streaming-studio/`, heisst es «im Einsatz», ein anderer `dss-core` «in Arbeit (Pfad)», sonst «von «Dateiname»»; ohne Zugriff (Prozess eines anderen Benutzers) «von einem Programm, das sich nicht feststellen lässt». Neuer Versuch alle 2 s. Quellen: https://docs.kernel.org/networking/proc_net_tcp.html, proc_pid_fd(5) https://man7.org/linux/man-pages/man5/proc_pid_fd.5.html, proc_pid_exe(5) https://man7.org/linux/man-pages/man5/proc_pid_exe.5.html |
| Adresse fehlt | Ist die Adresse im Heimnetz leer oder gerade auf keiner Karte (Kabel), lauscht der Server nur auf `127.0.0.1`, meldet das in `server_status.problems` und prüft alle 2 s, ob sie da ist; dann lauscht er von selbst auch dort (Protokoll «Overlay-Server: Adresse im Heimnetz … ist da») |

### Pfade

Alles liegt unter `/o/<adresse>/<token>/` (`<adresse>` aus der Overlay-Datei, `<token>` 43 Zeichen Base64url, `docs/06-overlay-format.md`). Code: `src/common/browsersource.h`.

| Pfad | Methode | Antwort |
|---|---|---|
| `/o/<adresse>/<token>` | GET | 302 nach `…/` (sonst gingen die relativen Verweise der Seite ins Leere) |
| `/o/<adresse>/<token>/` | GET, HEAD | `overlay.html` |
| `…/overlay.js` | GET, HEAD | Zeichner der Seite |
| `…/chat.js`, `…/hintergrund.js` | GET, HEAD | seit P16 G2: Zeichner der Arten `chat` und `background` (`overlay.html` lädt sie vor `overlay.js`); `chat.js` zeichnet seit P16 A7 (Abschnitt «Chat-Quelle», «Zeichnen»), `hintergrund.js` bis zur Spur B leer (die Quelle bleibt durchsichtig) |
| `…/regler.js`, `…/farbflaeche.js` | GET, HEAD | seit P17 G2: gemeinsame Rechnung des Reglers (`window.dssRegler`, für `hintergrund.js` und `farbflaeche.js`) und Zeichner der Art `color_area` (`overlay.html` lädt beide nach `hintergrund.js`, vor `overlay.js`); die Seite zeichnet die Farbfläche seit P17 F3 (Abschnitt «Farbfläche») |
| `…/events` | GET | Server-Sent Events: zuerst `retry: 1000`, dann `event: overlay` mit `data: {"overlay": <Overlay im Dateiformat ohne Token>, "media": {"media/…": {"orientation": 1 bis 8}}, "fonts": {"media/….ttf": {"units_per_em", "ascent", "descent", "leading"}}}` bei jeder Änderung (immer das ganze Overlay, K-02), ein neues `overlay` nur, wenn sich die Daten geändert haben; alle 15 s eine Kommentarzeile `:` (tote Verbindungen erkennen) |
| `…/media/<sha256>.<endung>` | GET, HEAD | nur Dateien, die das Overlay benutzt; `Range` (206, 416), `Cache-Control: max-age=31536000, immutable` (Dateien heissen nach ihrem Inhalt). Bei JPEG/PNG steht die EXIF-Ausrichtung in den gelieferten Bytes auf 1 (PNG mit neuer CRC des Blocks `eXIf`), bei MP4/MOV die Matrix in `mvhd` und `tkhd` auf der Einheitsmatrix, bei WebM (Matroska) `ProjectionPoseYaw` und `ProjectionPoseRoll` jeder Videospur auf 0.0 (nur Projektion «rechteckig», gleiche Länge, seit P11, Punkt 80): Die Seite dreht selbst nach `media[…].orientation`, unabhängig davon, ob die Chromium-Version es selbst täte. Die Datei im Datenordner bleibt unverändert |
| `…/events` (Laufzustand) | GET | seit P14 d: nach `overlay` und bei jeder Änderung `event: live` mit `data: {"elements": {"<quelle>": {"visible": true|false|null, "text": Text|null, "image": "media/…"|"live/…"|null}}, "media": {"media/…"|"live/…": {"orientation": 1 bis 8}}}`; `null` = wie im Overlay. Neue Verbindungen bekommen `live` nur, wenn der Laufzustand nicht leer ist; nach dem Zurücksetzen kommt ein leeres `elements` (Abschnitt «Laufzustand») |
| `…/events` (Chat) | GET | seit P16 A5: nur in Overlays mit Chat-Quelle nach `overlay` und `live` und bei jeder Änderung `event: chat` mit `data: {"sources": {"<quelle>": {"messages": […]}}}`, je Quelle wie in `overlay_chat`, aber ohne `images` (Abschnitt «Chat-Quelle»). Jede Änderung schickt neu (`age_ms` ist jedes Mal anders) |
| `…/chat-bild/<key>` | GET, HEAD | seit P16 A3: Emote oder GIF einer Nachricht, `<key>` = SHA-256 der echten Adresse (64 Zeichen hex, klein), nur in Overlays mit Chat-Quelle und nur, solange eine Nachricht das Bild zeigt und es geladen ist (sonst 404). Typ nach den ersten Bytes; Emotes `Cache-Control: max-age=86400`, GIFs `no-store` (nur im Arbeitsspeicher des Kerns) |
| `…/symbol/twitch-farbig.svg`, `…/symbol/youtube-farbig.svg` | GET, HEAD | seit P16 A3: Plattform-Symbol, zuerst aus `~/.config/dons-streaming-studio/symbole/`, dann das mitgelieferte; nur in Overlays mit Chat-Quelle, andere Namen 404 |
| `…/events` (Farbwahl) | GET | seit P16 B6: nur an Overlays mit Hintergrund-Quelle (seit P17 G2 auch mit Farbfläche), beim Verbinden, nach jeder Änderung des Overlays und bei jedem neuen Ziel `event: hue` mit `data: {"hue": Zahl|null, "from_hue", "transition_ms", "elapsed_ms"}` (Abschnitt «Hintergrund und Farbwahl»); seit P17 B1 (Version 24) dazu `mode`, `cycle_ms`, `anchor_hue`, `anchor_elapsed_ms`, `clock_ms` wie in `color_vote`, auch bei Moduswechsel und neuer Runde, nicht bei einem neuen Ziel im Durchlauf; seit P17b-1 (Version 25) dazu `fixed_hue`, `fixed_from_hue`, `fixed_elapsed_ms` wie in `color_vote` (seit Version 26 in jedem Modus), auch bei einem neuen festen Farbton, nicht bei einem neuen Ziel im Modus «Fest»; die Seite gibt alles an `dssRegler.setFromCore` |
| `…/live/<sha256>.<png\|jpg>` | GET, HEAD | seit P14 d: Profilbild des Laufzustands aus `<Datenordner>/live-bilder/`, nur solange der Laufzustand dieses Overlays es benutzt (sonst 404), Ausrichtung neutralisiert wie bei `media/`, `Cache-Control` wie `media/`. Eine Datei aus `media/`, die nur der Laufzustand benutzt, liefert `…/media/…` in dieser Zeit ebenfalls |
| `…/hintergrund/<sha256>.<jpg\|png>` | GET, HEAD | seit P16 B2: Bilder des Nutzers für die Hintergrund-Quelle (Abschnitt «Hintergrund und Farbwahl»), nur an Overlays mit einer Hintergrund-Quelle, nur der aktuelle gültige Stand (sonst 404), `Range` und `Cache-Control` wie `media/`, Bytes unverändert. Wurde die Datei seit der letzten Prüfung geändert (Änderungszeit oder Grösse), prüft der Kern sofort neu und liefert unter dem alten Namen nichts mehr. In `event: overlay` steht dazu `"background": {"image", "waves", "glow"}` je `"hintergrund/…"` oder `null` (fehlt oder ungültig), nur bei Overlays mit Hintergrund-Quelle; ändert sich ein Bild, bekommen deren Seiten das Overlay neu |
| `…/events/<page>` | GET | seit P12b b4: wie `…/events`, dazu kennt der Server die Seite (`<page>` = `[a-z0-9]{8,32}`, von der Seite beim Laden gewählt). Beginn und Ende der Verbindung gehen an den Kern (Stopp «Seite getrennt», Rückfall `obs_active`). Ungültige Adresse: `event: gone` wie `…/events`. Nur dorthin schickt der Kern `event: obs_active` mit `data: {"active": true|false}` (unten, «Ton der Videos») |
| `…/clock` | POST | seit P12b b4: Meldungen der Uhr der Seite in OBS (unten, «Ton der Videos»). Antworten: 204 angenommen, 400 falsche Daten (auch eine Quelle, die keine Videoquelle dieses Overlays ist), 413 zu gross (über 2048 Byte), 429 über der Grenze, 404 falscher Token, 405 andere Methode |
| `…/report` | POST | Meldung der Seite (zum Beispiel «Video nicht abspielbar: «name» (media/…) (Fehler 4 …)»), höchstens 20 pro Minute, 300 Zeichen, Steuerzeichen ersetzt; Protokoll «Browserquelle /o/<adresse>/… meldet: …»; Antwort 204 |
| `/` | GET | leere, durchsichtige Seite |
| alles andere | – | 404 ohne Inhalt; andere Methoden 405 |

In `fonts` stehen die Schriften der Text- und seit P16 G2 auch beide Schriften der Chat-Quellen (`font_file`, `name_font_file`); `…/media/` liefert jede Datei, auf die eine Quelle des Overlays verweist (`sourceMediaReferences`, `src/common/overlay.h`), Hintergrund und Farbfläche haben keine.

`Cache-Control`: Medien wie oben, `overlay.html`, `overlay.js`, `chat.js`, `hintergrund.js`, `regler.js` und `farbflaeche.js` `no-cache` (OBS fragt jedes Mal nach, ob sie neu sind), alles andere `no-store`. Verbindungen bleiben offen (Keep-Alive); grosse Dateien gehen in Stücken zu 256 KiB, ein neues Stück erst, wenn weniger als 512 KiB auf das Senden warten.

### Alte und unbekannte Adressen

Der Token wird mit gleichbleibender Laufzeit verglichen (`constantTimeEquals` in `src/server/httpmessage.cpp`, Vergleich aller Bytes mit `volatile`, wie `sodium_memcmp`, https://libsodium.gitbook.io/doc/helpers#constant-time-test-for-equality); auch ohne passendes Overlay wird gegen einen Platzhalter von 43 Zeichen verglichen. Falsche oder alte Adresse (Umbenennen mit neuer Adresse, neuer Token, Overlay gelöscht, falscher Token): Die Seite bekommt eine **leere, durchsichtige Seite** (keine Fehlerseite, sonst wäre in OBS ein Kasten mit Text im Stream), die sich alle 10 s neu lädt (`<meta http-equiv="refresh" content="10">`, damit OBS nach dem Eintragen der richtigen Adresse ohne Zutun lädt); `…/events` bekommt `event: gone` (die Seite lädt neu und ist dann leer), andere Pfade 404. Protokoll (Warnung) «Browserquelle: unbekannte Adresse /o/<adresse>/… von <IPv4>», ohne Token, höchstens einmal pro Minute je Gegenstelle und Adresse; im Fenster erscheint `invalid_use` 30 s lang.

### Seite (zweiter Zeichner)

`web/overlay.js` zeichnet aus dem Overlay dasselbe wie der Editor (K-07): Kästen als `div` mit `rotate(θ) scale(±1, ±1)` um die Mitte, darin Bild bzw. Video gestreckt mit der Ausrichtung aus `media` (zuerst spiegeln, dann drehen, bei 5 bis 8 Breite und Höhe getauscht), Text als SVG mit derselben Schriftdatei (`FontFace`), Grundlinien aus `fonts` wie Qt 6.8 (`fontMetricPixels`, `src/render/sourcegeometry.h`), abgeschnitten am Kasten, waagrecht ausgerichtet. Videos stumm, beginnen immer von vorne (Einblenden, Laden, Ausgabe ein, andere Datei), Ende wie im Editor (`loop`, `hold_at_end`, sonst leer). Ausgabe aus: nichts gezeichnet, Verbindung bleibt. Bricht die Verbindung ab, bleibt das letzte Bild stehen, und `EventSource` verbindet sich nach 1 s wieder. Für Prüfungen steht der Zustand in `window.dssState` (`applied`, `output`, `connected`, `reports`, seit P14 d `live` = Anzahl empfangener `live`). Den Laufzustand legt die Seite vor dem Zeichnen über das Overlay (sichtbar, Text, Datei), nach jedem Neuverbinden beginnt sie ohne Laufzustand. Abweichungen zum Editor in Zahlen: Bericht P10.

## Chat-Quelle (P16 A5, seit Version 21)

Nachrichten des Chats für die Quellen der Art `chat` (Plan `docs/archiv/prompts/P16-overlays.md`, 3.2 und 4). Code: `src/common/chatfeed.h/.cpp` (Liste je Quelle, Moderation, Namensfarbe, Zeiten), `src/common/chatlayout.h/.cpp` (Zeilenumbruch), `src/core/chatcore.h/.cpp` (Kern: Ereignisse, Emotes, Bilder, fertiger Stand), Nachricht in `src/common/protocol.h/.cpp`. Tests: `tst_chatfeed`, `tst_chatumbruch`, `tst_protocol`, `tst_overlayserver`, `tst_kernchat`.

- **Nur im Speicher:** Die Nachrichten sind Laufdaten, nie in einer Datei; nach einem Neustart des Kerns ist jede Liste leer. Je Quelle höchstens 50 Nachrichten, gefiltert nach `platforms`.
- **Der Kern bricht um (K-04):** Er rechnet je Nachricht die Lage von Symbol, Name, Text, Emotes und GIFs und welche Nachrichten in den Kasten passen; die Zeichner (Editor und Seite) zeichnen jedes Stück an seiner Stelle und brechen nie selbst um. Ändern sich Kasten, Schriften, Schriftgrösse, Höchstzahl, Symbol oder Laufrichtung der Quelle, rechnet der Kern alles neu und schickt den neuen Stand.
- **Wann:** nach `hello` und bei jeder Änderung (neue oder entfernte Nachricht, Ende des Ausblendens, Emote-Listen oder GIF geladen, Quelle geändert, neu oder gelöscht). Für Einblenden, Ausblenden und Nachrücken schickt der Kern nichts: Das rechnen die Zeichner aus `age_ms` (`chatMessageOpacity`, `chatRiseProgress`, gleiche Formeln in `web/chat.js`, K-06).
- **Bilder:** Emotes und GIFs stehen als Schlüssel (SHA-256 der echten Adresse, hex). Die Seite lädt `…/chat-bild/<key>` vom Kern (Abschnitt «Overlay-Server»), das Fenster lädt selbst über die echte Adresse aus `images` (vorhandener `EmoteLoader`). Der Kern nennt ein Bild erst, wenn er es selbst geladen hat (P16 N1): bis dahin und wenn es nicht lädt, steht ein Emote als sein Wort im Text (der Kern bricht damit um), ein GIF bekommt keine Zeile; ist es da, rechnet der Kern die Nachricht neu. So bleibt keine Lücke, und die Seite fragt nie nach einem Bild, das der Kern noch nicht hat (vorher: 404 ohne neuen Versuch). Fehlt einem Zeichner ein genanntes Bild trotzdem, bleibt sein Platz frei.
- **Symbol:** `icon` ist `true`, wenn die Quelle das Symbol zeigen soll (`platform_icon`) und die Datei `twitch-farbig.svg` bzw. `youtube-farbig.svg` vorhanden ist (zuerst `~/.config/dons-streaming-studio/symbole/`, dann die mitgelieferte).
- **YouTube (P16 A13):** Aus `youtube.chat_message` (Abschnitt «Anbindung an YouTube») wird eine Nachricht mit `platform` `youtube`; `user_id` ist die Kanal-ID. Nur der Text zählt: YouTube hat keine Fragmente, keine GIFs und keine Namensfarbe; Felder `color` oder `fragments` in einem YouTube-Ereignis gelten nicht. Die Namensfarbe kommt aus derselben Liste der 15 Standardfarben wie bei Twitch ohne Farbe, fest nach Kanal-ID (`chatDefaultNameColor`, FNV-1a), aufgehellt wie oben. Unicode-Emoji bleiben Text. Wörter aus den Listen von BTTV, 7TV und FFZ werden auch in YouTube-Nachrichten zu Emotes (dieselbe Erkennung wie bei Twitch). `super_chat` zeigt die Quelle nicht. Moderation: `youtube.message_deleted` entfernt die Nachricht mit dieser Kennung, `youtube.user_banned` (`temporary` und `permanent`) alle YouTube-Nachrichten des Kanals, sofort und ohne Ausblenden; Twitch-Nachrichten mit gleicher Kennung bleiben, und `twitch.chat_cleared` lässt YouTube stehen. Fehlt `youtube-farbig.svg` (es gibt keine mitgelieferte), steht kein Symbol und der Name beginnt am linken Rand (`name_x` 0); legt der Nutzer die Datei ab, zeigt der Kern das Symbol bei der nächsten Neuberechnung. Tests: `tst_chatfeed` (`youTubeMessage_*`, `moderation_youTube`), `tst_kernchat` (`demoRunYouTube`), `tst_bildvergleich` (`chat`, Nachricht mit YouTube-Testsymbol).
- **Laufrichtung (P17 C1, Plan `docs/archiv/prompts/P17-overlays-erweitert.md`, 4.):** `chat.newest_at` der Quelle (Dock «Eigenschaften», Zeile «Neue Nachrichten» mit «Unten», «Oben») entscheidet, wo der Kern die Nachrichten in den Kasten legt (`chatBoxLayout`, Feld `top`). Bei `bottom` liegt die neueste unten bündig, ältere darüber mit dem Abstand 0,75 × `font_size`; was oben nicht ganz passt, fällt weg. Bei `top` liegt die neueste oben bündig (`top` 0), ältere darunter mit demselben Abstand; was unten nicht ganz passt, fällt weg. `messages` bleibt in beiden Fällen «älteste zuerst». Eine neue Nachricht gibt es dafür nicht: Die Änderung kommt mit `update_source` (`changes.chat.newest_at`), der Kern rechnet neu und schickt `overlay_chat` und SSE `chat` wie bei jeder anderen Änderung der Quelle. Tests: `tst_chatumbruch` (`boxLayout`, `boxLayoutTop`), `tst_kernchat` (`chatStateToWindowAndPage`, Wechsel hin und zurück). Die Zeichner (P17 C2) lesen `newest_at` aus der Quelle im Overlay (in `overlay_chat` steht es nicht) und spiegeln bei `top` das Nachrücken («Zeichnen» unten): Die neueste kommt von oben herein, die älteren rücken nach unten; ausgeblendet wird wie immer nach `fade_after_s`, unten fällt weg, was nicht mehr passt. Tests: `tst_chatzeichner` (`riseOffset`, `newestAtTop`), `tst_bildvergleich` (`chatOben`, Overlay «Chat oben» mit fester Uhr mitten im Nachrücken).

### `overlay_chat` (Kern → Fenster)

`sources`: Liste aller Chat-Quellen aller Overlays (Reihenfolge wie in der Overlay-Liste), je

| Feld | Inhalt |
|---|---|
| `overlay_id`, `source` | Kennungen |
| `messages` | nur die Nachrichten, die in den Kasten passen, älteste zuerst (Tabelle unten) |
| `images` | Objekt Schlüssel → echte Adresse aller Emotes und GIFs dieser Nachrichten (nur im Fenster; die Seite bekommt es nicht) |

Je Nachricht (alle Lagen in Pixeln des Overlays, Kommazahlen, relativ zur Ecke links oben der Nachricht, x ab dem linken Rand des Kastens):

| Feld | Inhalt |
|---|---|
| `id` | `twitch:<message_id>` bzw. `youtube:<id>` |
| `platform` | `twitch` oder `youtube` |
| `name` | Name, wenn nötig mit «…» gekürzt |
| `name_color` | `#RRGGBB`, schon aufgehellt (OKLab L mindestens 0,62) |
| `icon`, `icon_size` | Symbol zeigen; quadratischer Platz links in der Kopfzeile |
| `name_x` | linker Rand des Namens, zugleich Einzug der Textzeilen und GIFs |
| `line_height` | Höhe der Kopfzeile und jeder Textzeile |
| `name_baseline`, `text_baseline` | Grundlinie ab der Oberkante der Zeile (Name bzw. Text) |
| `lines` | Textzeilen unter der Kopfzeile, je `{"y": Oberkante, "runs": […]}`; ein Stück ist Text `{"text", "x", "width"}` oder Emote `{"text": Name, "x", "width", "emote": Schlüssel, "height": Bildhöhe (senkrecht mittig in der Zeile), "animated", "overlay": Zero-Width über dem vorigen Emote}` |
| `gifs` | je GIF eine eigene Zeile: `{"gif": Schlüssel, "x", "y", "width", "height"}`, oben bündig; Grösse aus dem Kopf der GIF-Datei; nur geladene GIFs (P16 N1) |
| `height` | Höhe der ganzen Nachricht |
| `top` | Oberkante im Kasten ohne Nachrücken (die neueste unten bündig, bei `newest_at` `top` oben bündig; «Laufrichtung» oben) |
| `age_ms` | Alter beim Senden; das Fenster zählt ab dem Empfang weiter (`CoreClient::chat`) |
| `fade_at_ms` | Alter, ab dem die Nachricht ausblendet (`fade_after_s` × 1000), oder `null` (nie) |

Text der Stücke: Farbe `text_color` und Schatten `shadow` aus der Quelle, Schrift `font_file` (Text) bzw. `name_font_file` (Name) in `font_size` Pixeln.

Zeichnen (P16 A6, Editor `src/render/chatrenderer.cpp`, Test `tst_chatzeichner`; die Seite rechnet gleich, Formeln in `chatlayout.h` und `chatfeed.h`, K-06):

- Alter einer Nachricht `a` = `age_ms` plus die Zeit seit dem Empfang. Deckkraft `chatMessageOpacity(0, a, fade_at_ms / 1000)` (0 = nie), gilt für alles der Nachricht.
- Nachrücken: Alle Nachrichten der Quelle liegen um `chatRiseOffset(a der neuesten, height der neuesten, font_size)` = (1 − ease-out(a / 250 ms)) × (`height` + 0,75 × `font_size`) tiefer als `top`; die neueste kommt so von unten herein. Bei `newest_at` `top` (P17 C2) mit Vorzeichen −1: alle um denselben Betrag höher als `top`, die neueste kommt von oben herein. Was über den Kasten hinausgeht, ist abgeschnitten.
- Symbol: Datei mit ihrem Seitenverhältnis im Quadrat `icon_size` (YouTube × `kYouTubeBoxFactor`), mittig auf dem Platz `icon_size` × `icon_size` links in der Kopfzeile (`chatIconRect`); ohne Schatten.
- Emote: Kasten `x`, Oberkante der Zeile + (`line_height` − `height`) / 2, `width` × `height`, Bild gestreckt; `overlay` liegt über dem vorigen. GIF: Kasten `x`, `y`, `width` × `height`.
- Schatten (wenn `shadow`): auf Text, Namen, Emotes und GIFs, Schwarz mit 55 % Deckkraft der Alpha-Maske nach Gauss-Unschärfe mit Standardabweichung 1,5 px (wie `shadowBlur` 3 im Canvas), 1 px nach unten (`chatlayout::kShadow*`).
- Animierte Bilder laufen auf einer gemeinsamen Uhr; der Editor zeichnet alle 30 ms neu, solange etwas ein- oder ausblendet, nachrückt oder animiert ist.

Seite (P16 A7, `web/chat.js`, gleiche Formeln): je Quelle ein SVG in der Grösse des Kastens; Text als SVG-Text mit derselben Schriftdatei (`FontFace` ohne Angabe von Gewicht und Stil, Gewicht aus der Datei), Emotes und GIFs als SVG-Bild von `…/chat-bild/<key>` (gestreckt; animierte spielt der Browser selbst ab), Symbol von `…/symbol/…` mit der Grösse der Datei wie Qt (`width`/`height`, sonst `viewBox`). Schatten als SVG-Filter auf alle Nachrichten zusammen (Alpha, `feGaussianBlur` mit `stdDeviation` 1,5, `feOffset` 1 px, Deckkraft 55 %, Bereich = Kasten), Symbole ohne Schatten darüber. Bild für Bild (`requestAnimationFrame`) nur, solange etwas ein- oder ausblendet oder nachrückt. Neue Nachrichten baut die Seite einmal, danach ändert sie nur Lage und Deckkraft. Für Prüfungen: `window.dssState.chat` (Anzahl empfangener `chat`), `window.dssChat.ready()` (Schriften und Symbole entschieden, alle Bilder geladen oder gescheitert, nichts blendet ein).

Abweichung Seite–Editor (Bildvergleich «Chat» in `tst_bildvergleich`, Qt WebEngine 6.8.2, 10 Läufe am 2026-12-01, alle gleich): mit Schatten Mittel 1,631, grösste Abweichung ausserhalb der Kanten 9, über 32 an Kanten 14,03 %; ohne Schatten 1,641, 0, 14,44 %. Der Schatten selbst weicht also höchstens um 9 von 255 ab. Grenze «Chat» 2,1 / 12 / 19 %. Textstücke zeichnet Chromium höchstens 0,01 % breiter, als der Kern rechnet (Reserve beim Umbruch 3,09 %).

### Probelauf (P16 A9)

Vorführen und Prüfen ohne Konten (Plan 4.6). `dss-core --vorfuehrung` erlaubt `demo_event` und `get_demo_emotes` (Abschnitt «Aktionen»), auch ausserhalb der Tests. Jedes Ereignis aus `demo_event` trägt `data.demo` = `true`; die Chat-Quellen zeigen es wie ein echtes, das Aktionssystem übergeht es, auch wenn ein Konto angemeldet ist. Nichts geht an Twitch oder YouTube. Code: `src/core/actionservice.cpp` (`handleTestEvent`, `onEvent`), `ChatCore::demoEmoteNames`, `src/cli/main.cpp` (`runDemoChat`). Tests: `tst_kernaktionen` (`demoEventTriggersNothing`), `tst_kernchat` (`demoRun`).

`dss-cli probelauf-chat [--plattform twitch|youtube|beide] [--anzahl N] [--abstand MS]` (Standard `twitch`, 12, 1500 ms) schickt nachgestellte Nachrichten erfundener Zuschauer aus einer festen Vorlage (wiederholt, wenn `N` grösser ist): Twitch-Emote `Kappa` als Fragment, Wörter aus `get_demo_emotes` (der Kern lädt die Listen erst mit einer Chat-Quelle; `dss-cli` wartet bis 3 s, sonst Text ohne diese Emotes), ein GIF (`https://media4.giphy.com/media/joSNxeswxuc74Juo8X/giphy.gif`, das Beispiel aus der Doku von Twitch, https://dev.twitch.tv/docs/chat/irc/; ohne Netz liefert es der Testserver mit `--emote-testserver`), lange Texte mit Umlauten zum Umbruch, eine Nachricht ohne eigene Namensfarbe. Am Ende löscht er eine Nachricht (`twitch.chat_message_deleted` bzw. `youtube.message_deleted`) und schickt einen Zuschauer in den Timeout (`twitch.chat_user_cleared` bzw. `youtube.user_banned`). Mit `beide` wechseln die Plattformen ab (gerade Nummern Twitch, ungerade YouTube). YouTube-Nachrichten (seit P16 A13 ohne Ausweichen auf Twitch) tragen alle Felder von `youtube.chat_message`, nur Text: statt `Kappa` ein Unicode-Emoji (U+1F44B), statt des GIFs nur der Satz davor; die Wörter von BTTV, 7TV und FFZ stehen auch hier. Ohne `--vorfuehrung`: Exit-Code 1.

## Farbfläche (P17, seit Version 23)

Quelle der Art `color_area` (Format: `docs/06`, Art `color_area`). Beide Zeichner rechnen die Form mit derselben Geometrie (`src/common/colorarea.{h,cpp}`, `web/farbflaeche.js` `dssColorArea.geometry`, Test `tst_farbflaeche`) und zeichnen von unten nach oben (Plan P17, 5.1 bis 5.3):

1. **Grundschein** (nur mit `glow`): Strich der Breite b auf der Randlinie mit spitzen Ecken, Gauss-Unschärfe σ 8, Deckkraft 60 %, in der Öffnung entfernt, in der Farbe der Fläche. Die Maske entsteht nur bei neuer Grösse, Form, Rand oder Radius und wird je Farbstufe eingefärbt (Editor `chatShadow`, Seite Canvas `filter: blur(8px)`, dann `source-in`).
2. **Fläche oder Rahmen** (gerade-ungerade-Füllung) in `barColor(stepHue)` (OKLCH L 0,75, C 0,15, beschnitten), ohne Stimme und Durchlauf 195°.
3. **Lichtlauf** (nur mit `glow`): Lichtpunkte aus `colorAreaLights` bei `orbitPhase` (eine Runde in 6 s, im Uhrzeigersinn) mit radialem Verlauf in der aufgehellten Farbe (OKLCH L 0,90, C 0,10), in eigener Ebene, Öffnung entfernt.

Der Glow reicht bis 24 px (`kColorAreaGlowMargin`) über den Kasten: Der Editor beschneidet diese Art nicht am Kasten, die Seite legt ein Canvas 24 px grösser um den Kasten (dreht und spiegelt mit dem Kasten). Auswahl, Anfasser und Fangen nutzen den Kasten. Neu gezeichnet wird mit Glow je Bild (Editor 30-mal je Sekunde, Seite `requestAnimationFrame`), ohne Glow nur bei neuer Farbstufe. Farbton und Phase lesen beide Zeichner nur aus dem Regler (`ReglerState`, `window.dssRegler`); für Prüfungen steht die Phase fest mit `setClock(() => 0)` und `setCoreClock(Phase × 6000)`. Code: `src/render/colorarearenderer.{h,cpp}`, `web/farbflaeche.js`. Tests: `tst_farbflaechezeichner`, `tst_bildvergleich` (`farbflaeche`).

Abweichung Seite–Editor (Bildvergleich «Farbfläche», Qt WebEngine 6.8.2, 3 Läufe am 2026-12-02, alle gleich): Fläche ohne Radius 0 / 0 / 0 %, Rahmen r 24 0,028 / 0 / 0,49 %, Rahmen mit Glow 0,158 / 11 / 0,04 %, Rahmen 90° gedreht und gespiegelt mit Glow 0,326 / 12 / 0,73 % (Mittel, grösste Abweichung ausserhalb der Kanten, über 32 an Kanten). Grenze «Farbfläche» 0,5 / 15 / 2 %; der Lichtlauf 5 % der Runde weiter erreicht das 8,7-Fache.

## Laufzustand (P14 d)

Während des Streams zeigt der Chat-Bot Elemente eines Overlays (Plan `docs/archiv/prompts/P14-chatbot.md`, 4.4, 6, 7). Code: `src/common/overlaylive.h/.cpp` (Nachrichten, Platzhalter, Anwenden, ohne Qt Gui), `src/common/overlaylivestate.h/.cpp` (Zustand im Kern, Ablauf der Dauer, Profilbilder).

- **Nur im Speicher:** Der Laufzustand ändert die Overlay-Datei nie, `overlay_changed` kommt deshalb nicht. Nach einem Neustart des Kerns ist er leer. Wird ein Overlay geändert oder gelöscht, fallen Einträge zu Quellen weg, die es nicht mehr gibt.
- **Je Element:** sichtbar (`show`, `hide`, `toggle`; `toggle` geht vom jetzigen Laufzustand aus, sonst vom Overlay), Text (nur Text-Elemente, höchstens 2000 Zeichen, länger wird mit Hinweis gekürzt), Bild (nur Bild-Elemente) und Restdauer. Mit `duration_ms` (1 bis 3 600 000) fällt der Eintrag nach Ablauf weg; ohne bleibt er bis zum Zurücksetzen.
- **Platzhalter:** `%name%` im Text wird durch das Argument `name` ersetzt (Gross- und Kleinschreibung zählt, Name ohne Leerzeichen und `%`); Unbekanntes bleibt stehen, ebenso `~name~`. Höchstens 200 Argumente. Werte der Argumente kommen nie ins Protokoll.
- **Bild:** ein Verweis `media/…` auf ein Bild (PNG, JPEG, …, muss es geben) oder eine Adresse `https://` vom Bildserver von Twitch (`static-cdn.jtvnw.net`, Profilbilder aus «Get User Info for Target», Feld `targetUserProfileImageUrl`). Andere Adressen: Hinweis, das Bild bleibt wie im Overlay. Der Kern lädt höchstens 2 MiB (10 s, keine Weiterleitung), nimmt nur PNG und JPEG (nach den ersten Bytes) und legt die Datei unter `<Datenordner>/live-bilder/<sha256>.<png|jpg>` ab. Höchstens 200 Dateien; die ältesten, die gerade niemand zeigt, werden gelöscht. Beim Start des Kerns wird der Ordner geleert. Ins Protokoll kommt nur der Name des Servers, nie die Adresse.

### `overlay_live` (Kern → Fenster, seit Version 16)

Nach `hello` und bei jeder Änderung an alle; immer der Laufzustand aller Overlays, Overlays ohne Einträge fehlen.

```json
{"type":"overlay_live","overlays":[{"overlay_id":"…","elements":[{"source":"…","visible":true,"text":"Neuer Follower: Zuschauer42","image":null,"remaining_ms":4200}]}]}
```

`visible`, `text`, `image` = `null`: wie im Overlay. `image` ist ein Verweis relativ zum Datenordner (`media/…` oder `live-bilder/…`). `remaining_ms` = `null`: ohne Dauer; sonst die Restdauer beim Senden (das Fenster zählt selbst herunter).

### `overlay_live_set` und `overlay_live_reset` (Fenster/`dss-cli` → Kern, seit Version 16)

```json
{"type":"overlay_live_set","request_id":5,"overlay_id":"…","mode":"show","elements":[{"source":"…","text":"Neuer Follower: %user%","image":null}],"duration_ms":5000,"arguments":{"user":"Zuschauer42"}}
{"type":"overlay_live_reset","request_id":6,"overlay_id":"…","sources":[]}
```

`mode`: `show`, `hide` oder `toggle`; `elements` 1 bis 32 Quellen des Overlays; `duration_ms` 0 = ohne Dauer. `sources` leer = alle Elemente des Overlays. Antwort `change_result` an die fragende Verbindung, mit `warning` (zum Beispiel Profilbild «nur vom Bildserver von Twitch» oder nicht geladen, Bild nicht in der Mediathek); `ok: false` mit `rejected` (unbekannte Quelle, Text bei einem Bild, zu viele Elemente, Dauer ausserhalb) oder `unknown_overlay`. Eine Nachricht mit falschen Feldern beantwortet der Kern mit `error` `invalid_message`. Wird ein Profilbild geladen, kommt `change_result` erst danach.

`dss-cli` (gleiche Nachrichten, `src/cli/main.cpp`): `live OVERLAY` (Tabelle Nr, Name, Jetzt, Text, Bild), `live-zeigen OVERLAY NR[,NR…] [--verstecken|--umschalten] [--dauer MS] [--text TEXT] [--bild VERWEIS|URL] [NAME=WERT …]`, `live-ausblenden OVERLAY [NR[,NR…]]`. NR wie bei `quelle-liste`. Läuft der Kern nicht: Exit-Code 4.

Fenster (`dss-app`): Leinwand und Zeichner des Editors zeichnen das Overlay mit `applyLiveState` (K-07), die Felder des Docks «Eigenschaften» zeigen weiter die Datei. Dock «Quellen»: Marke «live» rechts in der Zeile, das Auge bleibt wie in der Datei. Dock «Eigenschaften», Bereich «Chat-Bot»: «Jetzt» (zum Beispiel «live sichtbar, noch 6 s», zählt selbst herunter) und «Ausblenden» (`overlay_live_reset` für die gewählte Quelle).

### Ton der Videos (P12b)

Den Ton spielt der Kern, die Seite bleibt stumm (E-20). Die Seite führt (S1): Nur in OBS (`window.obsstudio` vorhanden) meldet sie, wann und wo ein Video läuft, und der Kern spielt den Ton passend dazu über den Ausgang aus `[ton-video]`. Ohne `window.obsstudio` (anderer Browser, Qt WebEngine in den Tests) bleibt alles wie vor P12b: `…/events` ohne Kennung, keine Meldungen, kein Ton. Bericht und Messungen: `docs/archiv/berichte/P12-bericht.md`, Plan `docs/archiv/prompts/P12-ton.md`.

Seite in OBS (`web/overlay.js`, seit P12b b4):

- Beim Laden Kennung `page` (12 Zeichen `[a-z0-9]`), Ereignisse über `…/events/<page>`. Bis zum ersten Ereignis von OBS ist der Zustand unbekannt: Videos laufen wie ohne OBS, ohne Meldungen.
- «aktiv» (`obsSourceActiveChanged`, im Programm): `run` + 1, alle Videos von vorne; je Video `start` beim ersten Bild, `frame` etwa jede Sekunde, `loop` beim ersten Bild nach dem Wiederholen, `end` am Ende ohne Wiederholen.
- «inaktiv»: alle Videos anhalten, zurück auf den Anfang (erstes Bild bleibt stehen), `stop` ohne `source`.
- `obs_active` vom Kern (Rückfall, weil OBS beim Laden einer schon aktiven Quelle kein «aktiv» meldet, M3): Beginnt `…/events/<page>`, fragt der Kern OBS mit `GetSourceActive` nach der Browserquelle des Overlays und allen Browserquellen mit genau derselben Adresse (`videoActive`, also im Programm; aktiv, wenn eine aktiv ist). Die Seite übernimmt die Antwort nur, solange ihr Zustand unbekannt ist; ein Ereignis von OBS hat immer Vorrang. Ohne Verbindung zu OBS, ohne Abgleich oder ohne vollständige Antwort schickt der Kern nichts (Protokoll «OBS: Seite … Zustand im Programm unbekannt (…), kein obs_active»).

Meldung an `…/clock` (POST, JSON, `Content-Type: text/plain`, `fetch` mit `keepalive`; ein Objekt je Meldung und Video, Code `src/server/clockreport.h`):

| Feld | Inhalt | Pflicht |
|---|---|---|
| `v` | 1 | immer |
| `page` | Kennung der Seite | immer |
| `seq` | laufende Nummer je Seite (ganze Zahl ab 0); ältere und doppelte verwirft der Kern | immer |
| `event` | `start`, `frame`, `loop`, `end`, `stop` | immer |
| `run` | Lauf der Seite, zählt bei jedem «aktiv» hoch | immer |
| `now_ms` | `performance.now()` beim Absenden | immer |
| `source` | Kennung der Videoquelle | ausser `stop` (ohne `source`: alle Videos der Seite) |
| `file` | `media/…` wie die Seite es spielt | `start`, `frame`, `loop` |
| `loop` | Durchgang seit dem Start (0 = erster) | `start`, `frame`, `loop` |
| `media_s` | `mediaTime` des Bildes (`requestVideoFrameCallback`) | `start`, `frame`, `loop` |
| `display_ms` | `expectedDisplayTime` desselben Bildes | `start`, `frame`, `loop` |
| `duration_s` | Länge des Videos; fehlt oder 0 = unbekannt | freiwillig |

```json
{"display_ms":81234.5,"duration_s":60,"event":"frame","file":"media/1d6c3beb22e34fcacde631ecf55bb1cb9d57445e8cc1f412551eb229f83ae0d4.mp4","loop":0,"media_s":4.0,"now_ms":81230.1,"page":"k3v9q0b2x7mz","run":1,"seq":7,"source":"b814d820-5d53-42a8-9683-ef3419cf4d7e","v":1}
```

Grenzen je Seite: 40 Meldungen am Stück, danach 20 je Sekunde; höchstens 64 Seiten gleichzeitig (ruhende fallen nach 60 s heraus). Abweisungen höchstens alle 10 s als eine Zeile ins Protokoll, ohne Token.

Kern (`src/core/videoaudio.cpp`, Mischer `src/audio/mixer.cpp`, Ausgang `src/audio/pwoutput.cpp`):

- Je Videoquelle eine Stimme im Mischer mit Decoder (`src/media/audiodecoder.cpp`, float, 48 kHz, Stereo, eigener Thread mit Vorrat), vorbereitet, sobald eine Seite des Overlays über `…/events/<page>` verbunden ist. Lautstärke und Stumm aus `video.volume`/`video.muted` (Protokoll «Ton: Lautstärke …»).
- Ausgang über PipeWire (`pw_stream` in `pw_thread_loop`, `node.latency` 1920/48000 = 40 ms), ein Strom je Zweck, ständig offen. Die Zeit der Seite bildet der Kern mit dem kleinsten Abstand «Eintreffen − `now_ms`» der letzten 10 s auf `steady_clock` ab und glättet die Lage (bis 4 ms ein Achtel, darüber sofort). Den hörbaren Zeitpunkt rechnet der Mischer aus Abrufzeit, Lage in Proben und der Zyklusgrösse `size` von PipeWire (dazu `delay`, `queued`, `buffered`), abzüglich `versatz_ms`. Abweichungen unter 20 ms führt er weich nach (0,2 % schneller oder langsamer), darüber springt er.
- Mehrere Seiten auf dasselbe Overlay: Die Seite, die zuerst startet, führt; der Ton kommt einmal je Videoquelle.
- Stopp sofort bei `stop` (Seite inaktiv), `end`, Ausgabe des Overlays aus, Quelle verborgen, gelöscht oder geändert (andere Datei, Wiederholen umgeschaltet), Overlay gelöscht, Ende von `…/events/<page>`, 3 s ohne Meldung. Kommt danach wieder `frame` oder `loop` (zum Beispiel nach einem Neustart des Kerns), steigt der Ton an der gemeldeten Lage ein («Ton: Einstieg …»).
- Protokoll: «Ton: Start», «Ton: Einstieg», «Ton: Stopp … (gespielt, Wiederholungen, Sprünge, weich, Abweichung zuletzt)», «Ton: Nachführen» (höchstens einmal je Sekunde), alle 10 s «Ton: Lage …» mit Abweichung; Ausgang «Ton (ton-video): …» (Zustand, Ausgänge erschienen oder verschwunden, abgebrochene Zyklen, Abrufe ohne Puffer, Wechsel von `delay` und `size`).
- Testoption `dss-core --ersatzausgang`: Ersatzausgang ohne Gerät und ohne PipeWire (für `tst_kernton`), seit P14 t für beide Zwecke. Schalter `DSS_CORE_AUDIO` (Standard ON; OFF = Kern ohne Ton, ohne libpipewire).
- Töne des Chat-Bots (seit P14 t, `src/audio/actionsound.h`): zweiter Mischer und eigener Strom aus `[ton-aktionen]` mit bis zu 8 freien Stimmen ohne Seite und ohne Versatz, Lautstärke 0 bis 200 %, jede Stimme und die Summe auf ±1,0 begrenzt. Ohne gewählten Ausgang gibt es keinen Strom, ein Ton meldet dann «Kein Ausgang für «Ton Chat-Bot» gewählt (Dock «Steuerung»).». Protokoll «Ton Chat-Bot: Start …» und «Ton Chat-Bot: Ende …», Ausgang «Ton Chat-Bot: …». Ausgelöst wird ein Ton erst mit dem Schritt «Ton abspielen» des Chat-Bots (später in P14).

## Fehlerfälle

| Code | Wann | Folge |
|---|---|---|
| `invalid_json` | Zeile ist kein JSON-Objekt oder hat kein Feld `type` (Text) | Zeile übergangen, Verbindung bleibt |
| `invalid_message` | Pflichtfeld fehlt oder hat falschen Typ (zum Beispiel `get_overlay` ohne gültige `id`) | Nachricht übergangen |
| `unknown_type` | unbekannter Wert in `type` | Nachricht übergangen |
| `hello_missing` | Anfrage vor dem `hello` | Anfrage übergangen |
| `protocol_version` | `hello` mit anderer Version | Kern trennt die Verbindung |
| `unknown_overlay` | `get_overlay` oder eine Änderung mit einer Kennung, die es nicht gibt | – |
| `unknown_source` | Änderung mit einer Quelle, die es im Overlay nicht gibt (nur in `change_result`) | – |
| `unknown_folder` | Änderung mit einem Ordner, den es nicht gibt, in `liste.json` bzw. seit Version 10 in `medien.json` (nur in `change_result`) | – |
| `in_use` | seit Version 10: `remove_media` mit einer Datei, die eine Quelle nutzt; Meldung mit «verwendet in» (nur in `change_result`) | nichts gelöscht |
| `canceled` | seit Version 10: Übernahme mit `cancel_import` abgebrochen (nur in `change_result` der abgebrochenen Änderung) | nichts geändert, nichts in `media/` |
| `rejected` | Änderung vom Modell oder beim Kopieren der Datei abgewiesen oder ungültige Einstellung (`update_settings`, `reset_settings`), zum Beispiel ungültiger Wert, Adresse nicht von diesem PC, Datei nicht lesbar, `liste.json` kaputt; seit Version 11 auch `obs_create_source` und `obs_add_to_scene`, die OBS oder der Kern abweist, zum Beispiel Szene nicht mehr da, Name leer, keine Adresse (nur in `change_result`) | nichts geändert |
| `obs_not_connected` | seit Version 11: `obs_create_source` oder `obs_add_to_scene` ohne Verbindung zu OBS oder Verbindung während der Anfrage verloren; im zweiten Fall sagt die Meldung, dass es sich nach dem Wiederverbinden zeigt (nur in `change_result`) | – |
| `obs_name_taken` | seit Version 11: Name in OBS schon vergeben (nur in `change_result`) | nichts angelegt |
| `obs_source_missing` | seit Version 11: `obs_add_to_scene`, die Quelle oder die Szene gibt es in OBS nicht mehr (nur in `change_result`) | – |
| `obs_timeout` | seit Version 11: OBS hat nicht rechtzeitig geantwortet (nur in `change_result`) | – |
| `save_failed` | verzögertes Speichern gescheitert (als `error` an alle, `request` `null`) | Änderung bleibt im Speicher, neuer Versuch |
| `message_too_long` | Zeile länger als 16 MiB | Kern trennt die Verbindung |

Auf der Fenster-Seite gibt es keine Fehlermeldungen an den Kern: Ungültige Nachrichten des Kerns werden im Protokoll gemeldet und übergangen; ein ungültiges `hello` oder eine zu lange Zeile trennt die Verbindung (neuer Versuch nach 2 s).

## Kern als Dienst

| Punkt | Festlegung |
|---|---|
| Einheit | `~/.config/systemd/user/dss-core.service` (Version im Einsatz, angelegt von `scripts/installieren.sh` über `scripts/dienst-einrichten.sh --einsatz`) bzw. `dss-core-entwicklung.service` (Version in Arbeit, `scripts/dienst-einrichten.sh`); entfernen: `--entfernen`. Unten steht `dss-core.service`, für die Version in Arbeit gilt dasselbe mit dem anderen Namen |
| Start | nicht bei der Anmeldung (kein `[Install]`); das Fenster prüft beim Start, ob der Kern antwortet, und startet sonst `systemctl --user start dss-core.service` |
| Watchdog | seit P10a: `WatchdogSec=10s`. Der Kern meldet `WATCHDOG=1` alle 5 s aus seiner Hauptschleife. Seit P10-vor (Übernehmen im eigenen Thread) keine zusätzliche Meldung beim Übernehmen mehr: Die Hauptschleife blockiert dabei nicht, und eine Meldung aus dem Thread würde eine hängende Hauptschleife verdecken. Nur mit `DSS_CORE_IMPORT_THREAD=OFF` meldet der Kern beim Übernehmen wie bis P10a zusätzlich jede Sekunde. Bleibt die Meldung aus, beendet systemd ihn (SIGABRT, nach `TimeoutAbortSec=5s` SIGKILL) und startet ihn neu (`Restart=on-failure` gilt auch für den Watchdog). Ohne Watchdog: `scripts/dienst-einrichten.sh --watchdog 0`, Schalter `DSS_CORE_WATCHDOG` |
| Bereit | `Type=notify`: Der Kern meldet `READY=1`, sobald er Verbindungen annimmt; erst dann kehrt `systemctl start` zurück |
| Neustart | `Restart=on-failure`, `RestartSec=1s`: nach Exit-Code ≠ 0 oder Signal wie SIGKILL/SIGSEGV. Nicht nach Exit-Code 0, SIGTERM, SIGINT, SIGHUP, SIGPIPE oder `systemctl stop` |
| Kein Neustart bei | Exit-Code 3 (`RestartPreventExitStatus=3`): Datenordner gesperrt oder Verbindung belegt (anderer Kern läuft) |
| Neu laden | SIGHUP bzw. `systemctl --user reload dss-core.service` |
| Protokoll | Journal: `journalctl --user -u dss-core.service` |
| Sperre | `<Datenordner>/kern.lock` (`QLockFile`, `staleLockTime` 0). Solange der Kern läuft, ändert nur er die Overlay-Dateien; `dss-cli` zeigt dann nur an und bricht Änderungen mit Exit-Code 3 ab |

Quellen: https://www.freedesktop.org/software/systemd/man/latest/systemd.service.html (`Type=`, `Restart=`, `RestartSec=`, `RestartPreventExitStatus=`, `NotifyAccess=`), https://www.freedesktop.org/software/systemd/man/latest/systemd.unit.html, https://www.freedesktop.org/software/systemd/man/latest/sd_notify.html (`READY=1`, `STOPPING=1`, `NOTIFY_SOCKET`, eigene Umsetzung ohne libsystemd), https://www.freedesktop.org/software/systemd/man/latest/sd_watchdog_enabled.html (`WATCHDOG_USEC`, `WATCHDOG_PID`, Meldung alle halbe Zeit), https://www.freedesktop.org/software/systemd/man/latest/systemd.kill.html (SIGCONT nach dem Signal), https://doc.qt.io/qt-6.8/qlockfile.html.

Exit-Codes von `dss-core`: 0 = beendet (auch nach SIGTERM/SIGINT oder `quit_request`), 1 = Fehler (zum Beispiel Datenordner nicht lesbar, Pfad der Verbindung zu lang), 3 = anderer Kern läuft. Ein falscher Aufruf (unbekannte Option) endet ebenfalls mit 1 (geprüft 2026-11-02: `build/src/core/dss-core --gibt-es-nicht; echo $?` → 1).
