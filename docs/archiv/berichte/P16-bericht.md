# Bericht P16 – Chat-Overlay (Twitch/YouTube) und Hintergrund mit Farbwahl

Stand: 2026-12-02 (Abschnitt N2). Plan: `docs/archiv/prompts/P16-overlays.md` (Checklisten `P16-quellen-checkliste.md`, `P16-einstellungen-checkliste.md`, `P16-overlay-checkliste.md`). Wunsch des Nutzers vom 2026-12-01: ein Overlay mit dem Chat (alle Emotes, alle GIFs, Twitch oder YouTube, Be Vietnam) und ein Hintergrund-Overlay wie im Lotse-Tool mit Farbleiste über die ganze Breite, deren Farbe die Zuschauer mit Kanalpunkten wählen. Gebaut ohne Rückfragen an den Nutzer. Branch `lotse/p16`, nicht gepusht, nicht auf `main`, nicht installiert.

Dieser Bericht fasst die Abschnitte G1 bis V3 zusammen. Die Berichte der Abschnitte und die Messwerte stehen in den Rückmeldungen an Lotse und in den Commit-Texten; die Zahlen des Bildvergleichs und der Tests nennt dieser Bericht nur, wo `docs/08-kern-schnittstelle.md` oder der Test sie führen. Die Prüfstufe «Baustein» (Plan Abschnitt 10) lief am 2026-12-02 auf dem Stand nach N1 (Abschnitt «Prüfstufe Baustein» unten): alle Tests, Start- und Dienstprüfung bestanden; die Lastprobe zeigte zwei Mängel im Editor (M1, M2). N2 behebt beide (Abschnitt «N2» unten).

## Geändert

Nach Abschnitt (Commits siehe `git log lotse/p16`):

- **G1–G3 Grundlage:** Overlay-Format 6 mit den Arten `chat` und `background` (`docs/06-overlay-format.md`, `--format-pruefen`, `--umwandeln` 5 → 6); Arten durch die Schnittstelle (Version 20), Menü, Seiten im Dock «Eigenschaften», `dss-cli quelle-neu --art`; Dialog «Einstellungen» mit Bildlauf (Höhe höchstens verfügbare Höhe des Bildschirms).
- **A1–A9 Chat:** EventSub-Abos für gelöschte Nachrichten, Bann/Timeout und «Chat leeren»; `ChatFeed` (Filter, Moderation, Namensfarbe, Zeiten) und Zeilenumbruch im Kern (`chatlayout`, Breiten aus der Schriftdatei, Reserve 0,97); Emotes und GIFs im Kern (`ChatCore`, eigener Zwischenspeicher, `chat-bild/`, `symbol/`); `overlay_chat` und SSE `chat` (Version 21); Zeichner Editor (`chatrenderer`) und Seite (`web/chat.js`); Dock «Eigenschaften», Bereich «Chat»; Probelauf (`dss-core --vorfuehrung`, `dss-cli probelauf-chat`, Marke `demo`).
- **A10–A13 YouTube:** `dss_youtube` (Anmeldung, Live-Chat, Kontingent), Kern und Dialog (Version 21: `youtube_status`, `youtube_login_*`, `connections.youtube`), Chat-Quelle mit YouTube (Symbol, Palette, Moderation, Probelauf).
- **B1–B9 Hintergrund:** Farbrechnung ohne Qt Gui (OKLCH, Stopps, Übergang); Bilder des Nutzers (`hintergrund/`, `background_files`, Version 22); Zeichner Editor (`backgroundrenderer`) und Seite (`web/hintergrund.js`, Canvas 2D); `ColorVote` (`farbwahl.json`); Kern mit Helix-Belohnungen, `color_vote`, SSE `hue`, `dss-cli farbwahl`; Dock «Eigenschaften», Bereich «Hintergrund»; Dialog «Einstellungen», Bereich «Farbwahl mit Kanalpunkten»; Probelauf Farbe.
- **V1 Zusammenführen:** Spur B auf `lotse/p16`; Bildvergleich «Chat» erwartet 14 Bilder (seit A13 je Quelle ein Symbol mehr).
- **V2 Vorführung:** `scripts/vorfuehrung.sh [--fenster] --chat|--farbe|--alles [--ohne-netz]` mit eigenen Ordnern unter `build/vorfuehrung/` (`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, Laufordner unter `XDG_RUNTIME_DIR`), kopiert Symbole und Hintergrundbilder aus dem Ordner des Nutzers (nur lesen), legt «Vorführung Chat» (1920 × 1080, Chat rechts) und «Vorführung Hintergrund» an, Twitch, YouTube, OBS und Kamera-Dienst aus, gibt die Adressen aus; beenden mit `--aufraeumen`. `--ohne-netz` nutzt `--emote-testserver` mit `scripts/vorfuehrung-stub.py`. Test `vorfuehrung_pruefen` in `ctest`.
- **V3 Doku (dieser Abschnitt):** `docs/01` (Nachtrag K-04, Abschnitt «Chat und Hintergrund (P16)» mit den Entscheiden Lotse), `docs/02` (YouTube: Adressen und Anleitung zur Anmeldung, Ordner `hintergrund/` und `symbole/`), `docs/03` (E-17 teilweise, Abschnitt «Chat-Quelle und Hintergrund»), `docs/04` (Punkte 139 bis 146), `docs/05` (Quellen), `docs/07` (P16), Kopf «Stand» in `docs/08`, dieser Bericht.
- **Prüfstufe «Baustein»:** `scripts/startpruefung.py` (erwartete Zeile «Farbwahl: keine Datei, leerer Stand»), neu `scripts/chatleistung.py` mit Aufruf `scripts/leistung.py --chat` (Lastprobe), dieser Bericht (Abschnitt «Prüfstufe Baustein»). Kein Produktcode.
- **N2 Mängel M1 und M2:** `src/render/chatrenderer.{h,cpp}` (Bild je Nachricht mit Schatten, Takt auf festen Zeitpunkten, Schatten nur im Bereich mit Inhalt), `src/render/backgroundrenderer.{h,cpp}` (`followCore`, kein Takt bei gleichem Start und Ziel), `src/render/sourcerenderer.{h,cpp}` (leitet `changed()` von Chat und Hintergrund weiter), `src/app/mainwindowemotes.cpp`, `src/app/mainwindow.h` (Hintergrund folgt dem Kern); Tests `tests/tst_chatzeichner.cpp` (`frameCost`, Vergleich in `shadowBlur`), neu `tests/tst_editorhintergrund.cpp`, `tests/CMakeLists.txt`.

## Geprüft

- **V3:** nur Doku, Stufe «Klein» ohne Bau und ohne Tests (Auftrag von Lotse; `build/` blieb unberührt, weil Lotse dort parallel die Vorführung ausführt). Nach dem Commit `git show --stat`. Fenster- und Bildtests (`bildschirmfoto`, `tst_fenster*`, `tst_leinwand*`, `tst_browserquelle`, `tst_bildvergleich`) betrifft V3 nicht.
- **Ältere Abschnitte:** Ergebnisse stehen in den Rückmeldungen der Abschnitte; hier nicht wiederholt, weil nicht neu gemessen. Aus `docs/08`: Bildvergleich «Chat» (Qt WebEngine 6.8.2, 10 Läufe am 2026-12-01): mit Schatten Mittel 1,631, grösste Abweichung ausserhalb der Kanten 9; Grenze «Chat» 2,1 / 12 / 19 %. Grenze «Hintergrund» in `tests/tst_bildvergleich.cpp`: 0,6 / 9 / 1 % (gemessen 0,426 bei festem Farbton, 7 am Regler).
- **Prüfstufe «Baustein»:** eigener Abschnitt unten.
- **Nicht geprüft:** Vorführung mit Fotos und Videos; alles mit echtem Twitch, Google und YouTube (die Tests laufen gegen Attrappen auf `127.0.0.1`); Browserquelle in OBS (Schriften, Emoji, Canvas-Mischmodi).

## Prüfstufe Baustein

Am 2026-12-02, 02:52 bis 04:39, Stand nach N1 auf `lotse/p16`, Debug-Bau `build/`. Kein anderer Agent, keine Vorführung, kein Netz nach aussen. Vor jedem Fensterlauf `loginctl show-session 1 -p Active -p LockedHint` = `yes`/`no` (X11). Protokolle in `build/pruefung-p16/` (nicht im Repo), `ctest` des Bauordners in `build/testen.log`, des Klons in `/var/tmp/dss-klon-p16/build/testen.log`.

| Prüfung | Befehl | Ergebnis |
|---|---|---|
| Bau | `scripts/bauen.sh -j 8` | bestanden, 0 Warnungen |
| `ctest` | `scripts/testen.sh` | 101 von 101 bestanden, 0 übersprungen, 512,5 s |
| Frischer Klon | `git clone --branch lotse/p16 … /var/tmp/dss-klon-p16`, `cmake -DCMAKE_BUILD_TYPE=Debug`, `cmake --build … -j8`, `scripts/testen.sh -B /var/tmp/dss-klon-p16/build` | Bau ohne Warnung; 101 von 101 bestanden, 0 übersprungen, 531,6 s |
| Startprüfung | `python3 scripts/startpruefung.py --runs 20 --out build/pruefung-p16/start/startpruefung` | 4 Fälle je 20 von 20 sauber (nach Anpassung, siehe unten) |
| Dienstprüfung | `python3 scripts/dienstpruefung.py --kills 5 --out build/pruefung-p16/dienst` | bestanden; Neustart nach `kill -9` 1,121 bis 1,182 s, Fenster wieder verbunden 1,660 bis 2,700 s |
| 50 Wiederholungen | `scripts/wiederholen.sh <build> TEST 50 <build/pruefung-p16/wiederholen>` | je 50 von 50: `tst_kernchat`, `tst_kernfarbwahl`, `tst_youtubechat`, `tst_chatzeichner`, `tst_hintergrundzeichner`, `tst_browserquelle`, `tst_bildvergleich` |
| Lastprobe | `python3 scripts/leistung.py --chat --chat-abstand 44 --out build/pruefung-p16/last-20` | kein «liest nicht», Seite 60 Bilder/s; **Editor 4,3 Bilder/s, `dss-app` 101 % eines Kerns (M1)** |

**Startprüfung:** Der erste Lauf meldete in `core-sigterm` und `core-sigint` 0 von 20 sauber, einziger Grund die neue Zeile des Kerns «Farbwahl: keine Datei, leerer Stand» (P16, `src/core/colorcore.cpp`), die in der Liste von `scripts/startpruefung.py` fehlte. Die Zeile steht jetzt dort (erwartet bei jedem Start im leeren Datenordner); danach alle 80 Starts sauber. Start bis zur Startzeile im Median: `core-sigterm` 48,0 ms (38,7 bis 50,7), `core-sigint` 48,0 ms (44,5 bis 54,4), `app-sigterm` 480,4 ms (469,7 bis 494,3), `app-kern-sigterm` 466,6 ms (458,0 bis 479,5); Ende 7,7 / 8,0 / 36,3 / 46,3 ms.

**Wiederholungen:** Ein erster Lauf von `tst_kernchat` mit relativem Ausgabeordner war ungültig (das Skript wechselt in den Bauordner, `ctest` lief nie); mit absoluten Pfaden wiederholt. Ende der Läufe: 03:22 bis 04:27, nichts sonst lief daneben.

**Lastprobe:** Neues Messskript `scripts/chatleistung.py` (Aufruf `scripts/leistung.py --chat`, wie `--ton`). Overlay 1920 × 1080 mit Hintergrund-Quelle (ganze Fläche) und zwei Chat-Quellen (520 × 1000 links und rechts), eigener Temp-Ordner, Bilder und Symbole aus `~/.config/dons-streaming-studio/` nur gelesen und kopiert, `dss-core --vorfuehrung` (Twitch, YouTube, OBS, Kamera-Dienst aus), Emotes von `scripts/vorfuehrung-stub.py`. Editor mit `--leinwand-messung` (Fenster 1280 × 800, Leinwand 1272 × 267), Seite der Browserquelle in Qt WebEngine (PyQt6 aus Debian, Fenster 960 × 540, Zoom 0,5); die Seite durfte nur `127.0.0.1` laden (0 abgewiesene Anfragen). Chat: `dss-cli probelauf-chat --plattform beide`, 3 Läufe; Hintergrund: alle 5 s `farbwahl-zuruecksetzen` und `probelauf-farbe <nächste Farbe> 100` (12 Mal «Farbwahl: neues Ziel» im Protokoll). Messung 60 s nach 5 s Anlauf mit `LC_ALL=C pidstat -h -u -r -p <dss-app>,<dss-core>,<Seite> 1 60` und `LC_ALL=C mpstat 1 60`; Bilder/s der Leinwand wie T-02, der Seite aus `requestAnimationFrame`. Alle Exit-Codes 0, in keinem Lauf «liest nicht».

| Lauf (Ordner unter `build/pruefung-p16/`) | Nachrichten/s | `dss-core` % | `dss-app` % | Seite (Python + QtWebEngineProcess) % | CPU gesamt % | Editor Bilder/s | Seite Bilder/s |
|---|---|---|---|---|---|---|---|
| `last-20`: voll, `--chat-abstand 44` (**Plan**) | 19,8 | 12,5 | 101,3 | 35,8 + 35,4 | 24,8 | 4,3 | 60,0 |
| `last`: voll, Abstand 50 | 17,6 | 11,4 | 101,3 | 32,9 + 31,1 | 23,7 | 4,3 | 60,0 |
| `last-2`: voll, Abstand 500 | 1,9 | 1,5 | 100,5 | 16,8 + 12,8 | 17,7 | 4,6 | 60,0 |
| `last-ohne-hintergrund`: nur Chat, Abstand 50 | 17,7 | 10,9 | 101,0 | 32,2 + 30,4 | 23,2 | 4,4 | 60,0 |
| `last-nur-hintergrund`: nur Übergänge | 0 | 0,3 | 0,6 | 1,6 + 4,7 | 1,9 | 0 | 60,0 |
| `last-ohne-last`: ohne Probeläufe | 0 | 0,3 | 0,6 | 1,6 + 4,1 | 1,6 | 0 | 60,0 |

(% = Mittel über 60 s in Prozent eines Kerns; CPU gesamt = alle 8 Threads. `dss-core` höchstens 16 %, RSS `dss-core` 61 MiB, `dss-app` 142 MiB.) Mit Abstand 50 ms kommen wegen der Umlaufzeit von `dss-cli` nur 17,6 Nachrichten/s an; 44 ms ergibt die 20 je Sekunde aus dem Plan.

**Mängel (in dieser Prüfung nur gemeldet, behoben in N2, Abschnitt «N2» unten):**

- **M1 Leinwand im Editor mit Chat:** Sobald eine Chat-Quelle Nachrichten hat, braucht `dss-app` einen ganzen Kern und zeichnet die Leinwand nur 4,3 bis 4,6 Mal je Sekunde (Abstand bis 255 ms), unabhängig von der Rate (1,9 wie 19,8 Nachrichten/s) und auch ohne Hintergrund-Quelle. Ohne Nachrichten 0,6 %. Ort: Zeichnen der Chat-Quelle im Editor (`src/render/chatrenderer.cpp`, Neuzeichnen über `ChatRenderer::changed` in `src/app/mainwindowemotes.cpp`); Ursache nicht untersucht. Gemessen mit dem Debug-Bau; Release-Bau nicht geprüft (der Bau dafür war in dieser Sitzung nicht freigegeben). Kern und Seite sind davon nicht betroffen (Seite 60 Bilder/s, Kern höchstens 16 %).
- **M2 Hintergrund im Editor ohne Bilder und Farbwahl:** Im Fenster ruft niemand `BackgroundRenderer::setImages` oder `BackgroundRenderer::setVote` auf, `SourceRenderer::backgroundRenderer()` (`src/render/sourcerenderer.h:78`) hat keinen Nutzer, `BackgroundRenderer::changed` ist nicht verbunden (nur der Chat-Zeichner, `src/app/mainwindowemotes.cpp:89`). Lauf «nur Übergänge»: 12 neue Ziele im Kern, 0 Bilder der Leinwand. Der Editor zeichnet damit laut Code nur die Grundfarbe und die Leiste mit dem festen Farbton der Quelle, ohne Übergang (Plan 5.1 und 5.2: beide Zeichner mit Bildern, Übergang mit 30 Bildern/s). Aus Code und Bildrate geschlossen, Aussehen nicht geprüft. `tst_hintergrundzeichner` prüft den Zeichner allein und deckt das nicht ab.

## N2: Mängel M1 und M2 behoben

Am 2026-12-02, 04:50 bis 05:39, Debug-Bau `build/`, Stand von N2 auf `lotse/p16`. Protokolle der Lastproben in `build/pruefung-p16/n2-*` (nicht im Repo).

**M1, Ursache (belegt):** `ChatRenderer::paint` zeichnete bei jedem Bild alle Nachrichten neu auf eine Ebene in Grösse der Quelle und rechnete daraus den Schatten (Gauss-Unschärfe in zwei Durchgängen über alle Pixel). Der Takt von 30 ms läuft, solange sich etwas bewegt, und mit einem animierten Emote im Stand also immer. Messung im neuen Test `tst_chatzeichner::frameCost` (520 × 1000, 8 Nachrichten): **104,3 ms je Bild vor N2**, zwei Quellen also rund 210 ms, das passt zu den gemessenen 4,3 Bildern/s. Daneben fanden sich drei Verstärker: (1) `imagesChanged()` warf alles weg, und das Fenster ruft es bei jedem geladenen und bei jedem verworfenen GIF auf; (2) jeder neue Stand (2 × 20 je Sekunde) startete den Takt neu und meldete selbst `changed()`; (3) die Oberkanten aus dem Kern sind gebrochen (Höhe plus Abstand, im Test 134,9 px), sodass sich mit jeder Nachricht der Bruchteil aller älteren ändert.

**M1, Lösung:** Jede Nachricht wird einmal mit ihrem Schatten in ein eigenes Bild gezeichnet, ohne animierte Bilder. Je Bild der Leinwand werden nur diese Bilder mit Deckkraft und Lage auf die Ebenen von Inhalt und Schatten gesetzt; animierte Emotes und GIFs kommen mit ihrem eigenen Schatten dazu (je Bild der Animation einmal gerechnet). Neu gezeichnet wird eine Nachricht nur, wenn sich ihr Inhalt, eines ihrer Bilder (Zeiger je Adresse, `imageState`) oder in Ruhe Bruchteil oder Anschnitt am Kasten ändert. Weitere Regeln:
- Das Nachrücken läuft auf ganzen Pixeln. Solange es läuft, bleibt das Bild einer Nachricht auch bei anderem Bruchteil (höchstens 0,5 px daneben). In Ruhe werden je Quelle und Bild höchstens 2 Nachrichten wieder genau, bis alle es sind; dafür stellt `paint` den Takt.
- Der Takt läuft auf festen Zeitpunkten (`m_nextTick`), und ein neuer Stand meldet nur dann `changed()`, wenn der Takt nicht läuft.
- `chatShadow` rechnet nur im Bereich mit Inhalt, mit Zeigern statt `operator[]`. Im Test ist das Ergebnis bitgleich mit der Rechnung über alle Pixel.

**M2, Ursache:** Im Fenster rief niemand `BackgroundRenderer::setFiles`/`setVote` auf, und `BackgroundRenderer::changed` war mit nichts verbunden. **Lösung:** `BackgroundRenderer::followCore(client, dss::userBackgroundDir())` folgt `background_files` und `color_vote` des Kerns. Das Fenster ruft es in `connectOverlayChat` auf. `SourceRenderer` leitet `changed()` von Chat und Hintergrund selbst weiter (die Verbindung für den Chat im Fenster entfällt). Dazu kommt eine Nebenänderung: Der Kern beginnt beim ersten Ziel einen «Übergang» mit gleichem Start und Ziel (`colorcore.cpp`). `transitionRunning()` meldet dann keinen Übergang mehr, sonst zeichnete der Editor 4 s lang 30 Bilder/s ohne Änderung.

| Prüfung (2026-12-02) | Befehl | Ergebnis |
|---|---|---|
| Bau | `scripts/bauen.sh -j 8` | bestanden, 0 Warnungen |
| `ctest` | `DISPLAY=:0 scripts/testen.sh` | 102 von 102 bestanden (neu `tst_editorhintergrund`), 517,0 s |
| M1 im Test | `scripts/testen.sh --voll tst_chatzeichner` (`frameCost`) | vorher 104,3 ms je Bild; jetzt 1,1 bis 1,7 ms je Bild ohne Nachrücken, erstes Bild mit 7 neuen Nachrichten 38,9 ms. Neu gezeichnete Nachrichten: 7 beim ersten Bild, 1 während des Nachrückens (die neue), 2 beim ersten Bild in Ruhe, danach 0 trotz animiertem Emote. Bei einer neuen Nachricht im Stand 2 während des Nachrückens, in Ruhe 2, 2, 2, 1, danach 0. Gleiches Bild wie ein frischer Zeichner in Ruhe; Schatten bitgleich mit der Rechnung über alle Pixel |
| M2 im Test | `scripts/testen.sh --voll tst_editorhintergrund` | echter Kern mit `--vorfuehrung`, eigene Bilder im eigenen `XDG_CONFIG_HOME`: Bilder geladen, `probelauf-farbe blau 300` sofort im Editor, danach `rot 1000` als Übergang von 255 nach 25 Grad mit 30 Meldungen je Sekunde, am Ende genau Rot, danach kein Takt |

Lastprobe `python3 scripts/leistung.py --chat --chat-abstand MS --out build/pruefung-p16/<Ordner>`, Aufbau wie im Abschnitt «Prüfstufe Baustein»; vor N2 aus der Tabelle dort:

| Lauf | Nachrichten/s | `dss-app` % vorher → nachher | Editor Bilder/s vorher → nachher (kleinste Sekunde) | grösster Abstand nachher | `dss-core` % | Seite Bilder/s |
|---|---|---|---|---|---|---|
| voll, Abstand 44 (**Plan**), `n2-last-20-ende` | 19,4 | 101,3 → **50,5** | 4,3 → **36,7** (34) | 63,9 ms | 14,2 | 60,0 |
| voll, Abstand 500, `n2-last-2-b` | 1,9 | 100,5 → 44,4 | 4,6 → 33,9 (28) | 238,1 ms | 2,2 | 60,0 |
| nur Hintergrund, `n2-nur-hintergrund` | 0 | 0,6 → 3,0 | 0 → 0,4 | – | 0,3 | 60,0 |

Zwischenstände mit Abstand 44, in der Reihenfolge der Änderungen:
- nur Bild je Nachricht: 86,9 %, 38,6 Bilder/s;
- nur Chat, dazu Bildstand je Nachricht: 81,7 % → 66,6 %, 51,1 Bilder/s;
- voll, dazu Schatten nur im Bereich mit Inhalt: 59,2 %, 53,5 Bilder/s;
- dazu `changed()` nur ohne Takt: 50,0 %, 36,7 Bilder/s.

Ein Versuch ohne Wirkung wurde zurückgenommen: Die Ebenen wiederzuverwenden ergab bei 1,9 Nachrichten/s 44,0 % und denselben grössten Abstand. In keinem Lauf stand «liest nicht» im Protokoll, alle Exit-Codes waren 0.

## Handtest

### Prüft Lotse (Rechte aus `CLAUDE.md`, «Umgebung»; nie während eines Streams)

- **L1 Vorführung** (Plan 11): `scripts/vorfuehrung.sh --chat`, danach `--farbe`, am Studio-PC mit aktiver X11-Sitzung. Vorher die drei Bilder in `~/.config/dons-streaming-studio/hintergrund/` und die Symbole `twitch-farbig.svg`, `youtube-farbig.svg` in `symbole/` prüfen; das Skript kopiert nur beim ersten Einrichten (nach einer Änderung zuerst `--aufraeumen`). Fotos der Seite und des Editors, Videos von 30 s, Foto des Docks «Eigenschaften» und des Dialogs «Einstellungen», Ablage nur im Scratchpad. Seit N2 dazu im Editor (`--fenster`): Chat läuft flüssig, Hintergrund mit den Bildern des Nutzers und mit der Farbe aus `--farbe`. Warum: Aussehen kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation beide Overlays als Browserquelle in der Szene «test 2» (über obs-websocket), Bild der Quelle holen, Probelauf nur mit `--vorfuehrung` in eigenem Ordner, danach Testquellen löschen, Szene zurück. Warum: Chromium von OBS auf dem Streaming-PC (Schriften, Emoji, Canvas-Mischmodi, Punkt 146).

### Prüft der Nutzer

- **N1 Aussehen** von Chat und Hintergrund (Grösse, Luft, Schatten, Farben, Leiste, Regler) und die Entscheide Lotse 1 bis 14. Warum: sichtbar, entscheidet der Nutzer.
- **N2 YouTube-Anmeldung** (Google-Cloud-Projekt nach `docs/02-umgebung.md`, «YouTube: Anmeldung und Adressen») und ein kurzer, nicht öffentlicher Test-Livestream auf YouTube mit eigener Nachricht. Warum: Konto des Nutzers.
- **N3 Belohnungen anlegen** (Knopf im Dialog «Einstellungen») und eine eigene Einlösung im Stream oder mit einem zweiten Konto. Vorher prüft Lotse, ob der Kanal Kanalpunkte hat (Affiliate). Warum: echte Kanalpunkte.
- **N4 Moderation:** eine eigene Testnachricht im Twitch-Chat löschen (Kanal), sie verschwindet im Overlay. Warum: echte Moderation auf Twitch.

## Nicht erledigt, `[OFFEN]`

- Vorführung (siehe «Geprüft»).
- M1 und M2 sind in N2 behoben. Offen bleiben:
  - **[OFFEN]** Release-Bau nicht gemessen; alle Zahlen stammen aus dem Debug-Bau.
  - **[OFFEN]** Bei 1,9 Nachrichten/s braucht `dss-app` noch 44 % eines Kerns, und es gibt Abstände bis 238 ms (bei 20 Nachrichten/s höchstens 64 ms). Die Bilder je Nachricht sind nicht die Ursache: Laut `frameCost` werden in Ruhe höchstens 2 je Bild neu gezeichnet, und die Ebenen wiederzuverwenden änderte nichts. Ob die Abstände Ruhepausen sind (nichts bewegt sich, also zeichnet der Editor nicht) oder Stockungen, ist nicht geprüft.
  - **[OFFEN]** Der Lauf «nur Hintergrund» von `scripts/chatleistung.py` erzeugt keinen Übergang. Vor jeder Einlösung setzt das Skript die Farbwahl zurück, und das erste Ziel ohne vorheriges Ziel hat im Kern keinen Übergang (`colorcore.cpp`). Gemessen werden so nur Sprünge. Übergänge im Editor prüft `tst_editorhintergrund`; ihre Last im Fenster ist nicht gemessen.
- **[OFFEN]** Ausführungsrecht: `scripts/vorfuehrung.sh`, `scripts/vorfuehrung-stub.py` und `tests/vorfuehrung_pruefen.py` stehen im Git mit Modus 100644 (V2). In V3 liess sich `chmod` nicht ausführen (Bash im «don't ask»-Modus verweigert). Lotse setzt `chmod +x` und committet die Änderung, bevor der Nutzer die Skripte direkt aufruft. Der Test `vorfuehrung_pruefen` ruft die Dateien über den Interpreter auf; ob er ohne Ausführungsrecht läuft, ist nicht geprüft.
- Punkte 139 bis 143 (nicht gebaut) und 144 bis 146 (nicht geprüft) in `docs/04-offene-punkte.md`.
- Echte Anmeldung bei Google, Anlegen der Belohnungen auf Twitch, Übernahme auf `main`, Push, Installation (Format 6 wird beim Installieren umgewandelt): Halte, je mit Freigabe in der Sitzung (Plan Abschnitt 12).

## Annahmen, Interna-Entscheide

| Entscheid | Begründung |
|---|---|
| Entscheide Lotse 1 bis 14 (Plan Abschnitt 15, `docs/01`) | Vorgabe von Lotse; der Nutzer sieht sie bei der Präsentation und kann sie ändern |
| Anmeldung bei Google über Loopback mit PKCE statt Gerätecode (A10) | Ob `youtube.readonly` im Gerätecode-Ablauf erlaubt ist, ist widersprüchlich belegt; Vorgabe von Lotse: gleich Loopback bauen |
| Format 6 statt neuer Felder in Version 5 | Ein Programm mit Version 5 meldet bei einer unbekannten Art «ungültig»; mit Version 6 «neueres Format» |
| Nachrichten und Abstimmung als Laufdaten | ändern sich laufend, Datenschutz, K-02 gilt nur für die Datei |
| Kern rechnet Umbruch, Sichtbarkeit, Farben, Übergänge | K-04 (Nachtrag), K-06: beide Zeichner zeigen dasselbe |
| Kern lädt Emote-Listen selbst, Seite lädt Bilder nur über den Kern | Erkennung gehört zum Umbruch; eine Liste erlaubter Server, ohne Netz testbar, GIFs nur im Speicher |
| Verlauf der Wellen vorab in 17 Stopps (OKLab), Seite zeichnet mit Canvas 2D | gleiches Bild in Canvas und `QPainter`, unabhängig von der Chromium-Version in OBS |
| Bilder des Hintergrunds aus `~/.config/dons-streaming-studio/hintergrund/` | gehören dem Nutzer, nicht ins Repo, wie `symbole/` |
| Marke `demo` und `--vorfuehrung` | Vorführung ohne Wirkung nach aussen, auch bei angemeldeten Konten |
| Versionen 20, 21, 22 fest vergeben | feste Reihenfolge beim Zusammenführen; nach V1 enthält 22 alles aus 21 |
| Neuer Schalter `DSS_CORE_YOUTUBE`, keiner für Chat und Hintergrund | YouTube ist eine neue Verbindung mit Zugangsdaten (Regel 8); die Quellen sind ohne Konten harmlos |
| V3: Punkte 139 bis 146 wie Plan Abschnitt 13, dazu 144 bis 146 aus Kommentaren des Codes | `[Wissen]`-Werte und Annahmen sollen nicht verloren gehen (Regel 2, 3) |
| V3: Zahlen nur aus `docs/08`, Tests und Commit-Texten übernommen | nichts neu gemessen (Regel 3) |
| Prüfstufe: «Farbwahl: keine Datei, leerer Stand» als erwartete Zeile in `scripts/startpruefung.py` | erscheint bei jedem Start im leeren Datenordner der Prüfung (ohne Einlösung schreibt der Kern keine Datei); als erwartete Zeile fällt ihr Fehlen auf |
| Prüfstufe: Lastprobe als `scripts/chatleistung.py` hinter `leistung.py --chat` | wie `--ton`; T-02-Auswertung wiederverwendet; Varianten zum Eingrenzen von M1 und M2 |
| Prüfstufe: Seite in PyQt6 statt in einem neuen C++-Programm | PyQt6 mit Qt WebEngine ist installiert (`docs/02-umgebung.md`), kein Bau nötig; die Seite lädt nur `127.0.0.1` |
| Prüfstufe: Hintergrund-Übergänge mit `farbwahl-zuruecksetzen` vor jeder Einlösung | so beginnt sicher alle 5 s ein neuer Übergang, unabhängig von Gewicht und Halbwertszeit (N2: falsch, nach dem Zurücksetzen gibt es keinen Übergang, siehe `[OFFEN]`) |
| N2: Chat im Editor als Bild je Nachricht, Nachrücken auf ganzen Pixeln, während der Bewegung bis 0,5 px daneben | sonst entstünde der Schatten bei jedem Bild neu (Ursache M1); in Ruhe ist das Bild wie vorher genau (Test: gleich wie frisch gezeichnet; `tst_bildvergleich` bestanden). Die Seite bewegt sich weiter auf Bruchteile genau |
| N2: Schatten je Nachricht statt über die ganze Quelle | Unterschied nur, wo sich Schatten zweier Nachrichten oder eines animierten Bildes und Text überlappen (Ränder der Unschärfe); in Ruhe mit genauem Anschnitt am Kasten wie bisher |
| N2: in Ruhe höchstens 2 Nachrichten je Quelle und Bild wieder genau | alle auf einmal gäben nach jeder neuen Nachricht eine Lücke im Editor |
| N2: `followCore` in `dss_render` statt Verbindungen im Fenster | ohne Fenster prüfbar (Regel 9); das Fenster ruft nur auf |
| N2: kein Takt bei gleichem Start und Ziel der Farbwahl | erstes Ziel im Kern hat Start = Ziel; 4 s Neuzeichnen ohne Änderung vermieden |
| N2: neuer Test mit echtem Kern statt Attrappe | prüft den ganzen Weg `background_files`/`color_vote` → `CoreClient` → Zeichner; Schalter wie `tst_kernfarbwahl` (`DSS_CORE_TWITCH`) |

## Quellen

Alle Quellen von P16 stehen in `docs/05-quellen.md`, Abschnitt «Chat und Hintergrund (P16)», und in den Kommentaren der Dateien unter `src/youtube/`, `src/twitch/helixrewards.h`, `src/common/backgroundcolors.h`, `src/common/chatfeed.cpp` und `src/render/backgroundrenderer.cpp`. Beim Bau stand kein Netz zur Verfügung; die Aussagen zu Google, YouTube und Twitch stammen aus der Recherche von Lotse `build/vorlage-p16/recherche-apis.md` (nicht im Repo) und sind vor der ersten echten Anmeldung an der Quelle zu prüfen.

Prüfstufe «Baustein»: pidstat(1), mpstat(1) https://sysstat.github.io/ (sysstat 12.7.5, wie `scripts/leistung.py`); `QWebEngineUrlRequestInterceptor` https://doc.qt.io/qt-6/qwebengineurlrequestinterceptor.html; `requestAnimationFrame` https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames. Nicht neu gelesen (kein Netz), aus früheren Bausteinen bzw. als Verweis im Skript.

N2: `QHash::removeIf` https://doc.qt.io/qt-6/qhash.html#removeIf, `QTimer::remainingTime` https://doc.qt.io/qt-6/qtimer.html#remainingTime-prop, `QCache` https://doc.qt.io/qt-6/qcache.html, Schatten wie im Canvas (Standardabweichung = halbe Unschärfe) https://html.spec.whatwg.org/multipage/canvas.html#shadows (wie bisher in `chatrenderer.cpp`). Nicht neu gelesen (kein Netz); Verhalten durch die Tests auf diesem Gerät belegt (Qt 6.8.2).
