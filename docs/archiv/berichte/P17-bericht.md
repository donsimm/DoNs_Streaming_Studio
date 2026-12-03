# Bericht P17 – Chat-Laufrichtung, Durchlauf von Farbe und Glow, Quelle «Farbfläche»

Stand: 2026-12-02 (Abschnitt V3). Plan: `docs/archiv/prompts/P17-overlays-erweitert.md` (Checklisten `P17-quellen-checkliste.md`, `P17-overlay-checkliste.md`). Wunsch des Nutzers vom 2026-12-02: die Laufrichtung des Chats ändern können, Farbe und Glow automatisch durchlaufen lassen, Farbflächen als Element mit den Farben des Reglers (Rahmen für Kamera und Game-PiP). Gebaut ohne Halt, Branch `lotse/p17`, nicht gepusht.

Dieser Bericht fasst die Abschnitte G1 bis V3 zusammen. Die Berichte der einzelnen Abschnitte liegen nicht im Repo; Quelle sind die Commit-Texte (`git log e83fd55..HEAD`) und die Doku. Die Prüfstufe «Baustein» steht im gleichnamigen Abschnitt unten; die Vorführung steht aus.

## Geändert

Nach Abschnitt (Commits siehe `git log lotse/p17`):

- **G1 Format 7:** `chat.newest_at` (`bottom`, `top`, Standard `bottom`) und Art `color_area` (`shape` `frame`/`fill`, `border` 1–500, `radius` 0–2000, `glow`; Standard Rahmen, 12, 16, aus); Version 6 wird weiter gelesen, `--umwandeln` hebt 6 auf 7; Testdaten `format-sieben`; `docs/06`.
- **G2 Schnittstelle 23:** Overlays im Format 7, `add_color_area_source`, `update_source` mit `chat.newest_at` und `color_area`; Menü «Farbfläche», `dss-cli quelle-neu --art farbflaeche`, leere Zeichner und Seite, Pfade `regler.js` und `farbflaeche.js`, SSE `hue` auch an Overlays mit Farbfläche.
- **G3 Regler:** `ReglerState` in C++ und `web/regler.js` (Farbton für Kanalpunkte und Automatisch, `stepHue`, `orbitPhase`); der Hintergrund liest den Farbton nur daraus; Test `tst_regler` (C++ gegen JavaScript).
- **C1, C2 Chat oben:** `chatBoxLayout` mit `newest_at` im Kern (neueste oben bündig, Neuberechnung beim Wechsel), Dock «Chat», Zeile «Neue Nachrichten»; Nachrücken gespiegelt in beiden Zeichnern (`chatRiseOffset`, `web/chat.js`); Bildvergleich `chatOben` mit gemessenen Grenzen (C2-N).
- **F1–F4 Farbfläche:** Geometrie ohne Qt Gui (`src/common/colorarea`: Umriss, Öffnung, Randlinie, Punkt bei Bogenlänge, Lichtpunkte); Zeichner im Editor (`colorarearenderer`) und auf der Seite (`web/farbflaeche.js`) mit Grundschein und Lichtlauf, Bildvergleich «Farbfläche» mit absichtlichem Fehler; Dock «Eigenschaften», Bereich «Farbfläche» (`colorareaview`, `colorareaproperties`).
- **B1–B4 Durchlauf:** Kern mit `[farbwahl] modus` und `runde_min`, Anker ohne Sprung, `settings`/`update_settings` mit `color_mode` und `color_cycle_min`, `color_vote` und `event: hue` mit neuen Feldern (Schnittstelle 24), `dss-cli farbwahl-modus` (B1); Belohnungen pausieren bei «Automatisch» (`is_paused`, B2); Hintergrund im Editor (B3) und auf der Seite (B4) im Durchlauf mit Schichten je Farbstufe und stufenlosem Regler; Bildvergleich «Hintergrund Durchlauf».
- **M1:** Knopf «Textfarbe» im Bereich «Chat» schon beim Anlegen mit Farbfeld und Text (`tst_fensterbearbeiten` war zeitabhängig rot).
- **V1 Dock «Regler»:** Zeilen «Farbe» und «Runde» in «Hintergrund» und «Farbfläche» aus der gemeinsamen Hilfe `src/app/reglerrows`; Hinweis bei fremden Belohnungen; «Jetzt» im Durchlauf je Sekunde nachgeführt.
- **V2 Vorführung:** `scripts/vorfuehrung.sh` mit «Vorführung Rahmen» (Rahmen Kamera 1296 × 744, Rahmen Game 664 × 384 mit Glow, Bauchbinde 600 × 80), «Chat oben» und Schalter `--durchlauf [MIN]`; Test `vorfuehrung_pruefen`.
- **N1 Funde der UI-Prüfung:** Hinweis «Belohnungen» vor den Bildern mit vollem Text als Tooltip, Tooltip «Runde gilt nur im Modus Automatisch», `setSpin` einmal in `panels`.
- **V3 Doku (dieser Abschnitt):** `docs/01` (Entscheide P17), `docs/03` (Abschnitt «Chat-Laufrichtung, Durchlauf und Farbfläche»), `docs/04` (Punkte 147 bis 154), `docs/05` (Quellen), `docs/07` (P17), Kopf «Stand» und Version in `docs/08`, dieser Bericht. Kein Produktcode.
- **Prüfstufe «Baustein»:** `scripts/chatleistung.py` mit Schalter `--durchlauf [MIN]` (Lastprobe, Hinweis in `scripts/leistung.py`), `tests/tst_farbflaechezeichner.cpp` (`frameTime` mit den Grössen 1280 × 720 und 1296 × 744), dieser Bericht (Abschnitt «Prüfstufe Baustein»). Kein Produktcode.

## Geprüft

- **V3:** nur Doku, Stufe «Klein»; kein Bau und kein `ctest` (nur Dokumentation geändert, die Tests lesen sie nicht). Nach dem Commit `git show --stat`. Fenster- und Bildtests betrifft V3 nicht.
- **Ältere Abschnitte:** Ergebnisse stehen in den Rückmeldungen der Abschnitte und in den Commit-Texten; hier nicht wiederholt, weil nicht neu gemessen (Regel 3). Aus den Commit-Texten: Grenzen des Bildvergleichs «Farbfläche» 0,5 / 15 / 2 % (ganzes Overlay 0,2 / 15 / 2 %, 3 Läufe), «Chat oben» 1,8 / 14 / 22 % (Bereich im Nachrücken 1,9 / 14 / 23 %), «Hintergrund Durchlauf» 0,6 / 9 / 1 % (von Lotse gemessen).
- **Prüfstufe «Baustein»:** eigener Abschnitt unten.
- **Nicht geprüft:** Vorführung mit Fotos und Videos; Release-Bau ausser den zwei Zeichnertests (Abschnitt unten); alles mit echtem Twitch (die Tests laufen gegen Attrappen auf `127.0.0.1`); Browserquelle in OBS.

## Prüfstufe Baustein

Am 2026-12-02, 23:20, bis 2026-12-03, 01:17, Stand nach V3 auf `lotse/p17`, Debug-Bau `build/`. Kein anderer Agent, keine Vorführung, kein Netz nach aussen. Vor jedem Fensterlauf `loginctl show-session 1 -p Active -p LockedHint` = `yes`/`no` (X11). Protokolle in `build/pruefung-p17/` (nicht im Repo), `ctest` des Bauordners in `build/testen.log`, des Klons in `/var/tmp/dss-klon-p17/bau/testen.log`.

| Prüfung | Befehl | Ergebnis |
|---|---|---|
| Bau | `scripts/bauen.sh -j 8` | bestanden, 0 Warnungen |
| `ctest` | `scripts/testen.sh` | 106 von 106 bestanden, 0 übersprungen, 544,4 s |
| Frischer Klon | `git clone --branch lotse/p17 … /var/tmp/dss-klon-p17`, `cmake -S /var/tmp/dss-klon-p17 -B /var/tmp/dss-klon-p17/bau -DCMAKE_BUILD_TYPE=Debug`, `scripts/bauen.sh -B /var/tmp/dss-klon-p17/bau -j 8`, `scripts/testen.sh -B /var/tmp/dss-klon-p17/bau` | Bau ohne Warnung; 106 von 106 bestanden, 0 übersprungen, 568,5 s |
| Startprüfung | `python3 scripts/startpruefung.py --runs 20 --out build/pruefung-p17/start/startpruefung` | 4 Fälle je 20 von 20 sauber, ohne Anpassung des Skripts |
| Dienstprüfung | `python3 scripts/dienstpruefung.py --kills 5 --out build/pruefung-p17/dienst` | bestanden; Neustart nach `kill -9` 1,122 bis 1,160 s, Fenster wieder verbunden 1,638 bis 2,657 s |
| 50 Wiederholungen | `scripts/wiederholen.sh <build> TEST 50 <build/pruefung-p17/wiederholen>` (absolute Pfade) | je 50 von 50: `tst_regler`, `tst_kernfarbwahl`, `tst_farbflaechezeichner`, `tst_hintergrundzeichner`, `tst_chatzeichner`, `tst_bildvergleich`, `tst_browserquelle` |
| Release-Messung Maske (Punkt 153) | `scripts/testen.sh -B build/pruefung-p17/release --voll tst_farbflaechezeichner` | **erstes Bild 80,6 bis 89,6 ms (M1)**, danach 12,2 bis 12,6 ms je Bild |
| Lastprobe (a) | `python3 scripts/leistung.py --chat --durchlauf 1 --variante nur-hintergrund --out build/pruefung-p17/last-a` | **Editor 22,4 Bilder/s (M2)**, `dss-app` 182,7 % |
| Lastprobe (b) | `python3 scripts/leistung.py --chat --durchlauf 1 --chat-abstand 44 --out build/pruefung-p17/last-b` | **`dss-app` 173,5 % (M3)**, Editor 12,7 Bilder/s |

**Frischer Klon:** Ein erster Bau mit `scripts/bauen.sh -B /var/tmp/dss-klon-p17/build` aus dem Worktree richtete den Ordner mit den Quellen des Worktrees ein (`bauen.sh` nimmt seinen eigenen Repo-Ordner als Quelle, wenn noch kein `CMakeCache.txt` da ist). Dieser Bau zählt nicht; Bau und `ctest` des Klons liefen im Ordner `bau`, mit `cmake -S` auf den Klon eingerichtet (`CMAKE_HOME_DIRECTORY` geprüft). Der Ordner `/var/tmp/dss-klon-p17/build` ist ein Rest.

**Startprüfung:** Alle 80 Starts sauber, keine neue Zeile des Kerns ausserhalb der Liste (die Zeile zum Durchlauf erscheint nur bei «Automatisch», der leere Datenordner startet mit «Kanalpunkte»). Start bis zur Startzeile im Median: `core-sigterm` 43,9 ms (42,5 bis 48,1), `core-sigint` 45,5 ms (40,3 bis 48,6), `app-sigterm` 566,1 ms (545,9 bis 613,8), `app-kern-sigterm` 587,6 ms (552,6 bis 616,9); Ende 7,2 / 6,8 / 45,4 / 52,0 ms.

**Wiederholungen:** nacheinander, nichts lief daneben; Ende 23:59 (`tst_regler`) bis 01:08 (`tst_browserquelle`). Sie liefen vor der Erweiterung von `frameTime` (unten); der neue Datensatz ist nur einzeln geprüft (Debug und Release je bestanden).

**Release-Messung:** Release-Bau nur der Zeichnertests in `build/pruefung-p17/release` (`cmake -S . -B build/pruefung-p17/release -DCMAKE_BUILD_TYPE=Release`, `scripts/bauen.sh -B build/pruefung-p17/release -j 8 --target tst_farbflaechezeichner tst_hintergrundzeichner`). `tst_farbflaechezeichner::frameTime` misst jetzt zwei Grössen (Datensätze `1280x720` und `1296x744`); das erste Bild rechnet die Maske des Grundscheins, ein Bild dazu kostet rund 12 ms.

| Rahmen mit Glow | Debug: erstes Bild / je Bild | Release: erstes Bild / je Bild (2 Läufe) |
|---|---|---|
| 1280 × 720 | 316,8 / 12,43 ms | 89,6 und 85,3 / 12,24 und 12,46 ms |
| 1296 × 744 | 324,2 / 12,54 ms | 80,6 und 80,7 / 12,52 und 12,60 ms |

Hintergrund 1920 × 1080 (`tst_hintergrundzeichner::renderTimeFullHd`), Release / Debug: Durchlauf 5,1 / 5,0 ms je Bild (Leiste 12 px), 5,3 bis 7,0 / 5,0 bis 17,0 ms (Leiste 60 px); ganzes Bild mit Sättigung 150 und Glow 40: 33,1 / 32,4 ms.

**Lastprobe:** `scripts/chatleistung.py` (Aufruf `scripts/leistung.py --chat`) hat den neuen Schalter `--durchlauf [MIN]`: dazu zwei Farbflächen «Rahmen» mit Glow (1296 × 744 bei 48, 48 und 664 × 384 bei 1208, 48 wie `scripts/vorfuehrung.sh`), vor dem Start des Fensters `dss-cli farbwahl-modus automatisch --runde 1`, statt der Übergänge läuft der Durchlauf (im Protokoll des Kerns je Lauf «Farbwahl: Durchlauf ab 195.0 Grad, Runde 60 s»). Übriger Aufbau wie P16 (Hintergrund 1920 × 1080, Editor mit `--leinwand-messung`, Fenster 1280 × 800, Leinwand 1272 × 267, Seite in Qt WebEngine, nur `127.0.0.1`, 0 abgewiesene Anfragen). (a) ohne Chat-Quellen, (b) dazu zwei Chat-Quellen mit `probelauf-chat`, Abstand 44 ms. Zum Vergleich derselbe Bau mit dem Aufbau von P16 (ohne Durchlauf und Rahmen, Übergänge alle 5 s). Alle Exit-Codes 0, in keinem Lauf «liest nicht».

| Lauf (Ordner unter `build/pruefung-p17/`) | Nachrichten/s | `dss-core` % | `dss-app` % | Seite (Python + QtWebEngineProcess) % | CPU gesamt % | Editor Bilder/s (kleinste Sekunde) | Seite Bilder/s |
|---|---|---|---|---|---|---|---|
| `last-a`: Durchlauf, zwei Rahmen, ohne Chat | 0 | 0,1 | **182,7** | 71,0 + 91,2 | 58,7 | **22,4** (19) | 55,5 |
| `last-b`: dazu Chat, Abstand 44 | 18,8 | 15,7 | **173,5** | 86,4 + 86,9 | 61,7 | 12,7 (11) | 32,6 |
| `last-p16-aufbau`: Aufbau P16, Abstand 44 | 19,6 | 13,5 | 49,7 | 97,8 + 32,3 | 37,4 | 36,4 (34) | 41,1 |

(% = Mittel über 60 s in Prozent eines Kerns; CPU gesamt = alle 8 Threads. RSS `dss-app` höchstens 225 MiB, `dss-core` 61 MiB.)

**Mängel (nur gemeldet, Ursache nicht untersucht):**

- **M1 Maske des Grundscheins im Release-Bau über 50 ms** (Punkt 153): 80,6 bis 89,6 ms je neue Grösse für Rahmen 1280 × 720 und 1296 × 744. Ort: `ColorAreaRenderer` (`src/render/colorarearenderer.cpp:95–116`, `dss::chatShadow` über den Umriss). Folge im Editor: ein Bild mit rund 90 ms Pause bei jeder Änderung von Grösse, Form, Rand oder Radius (also auch beim Ziehen am Kasten).
- **M2 Editor in (a) unter 25 Bilder/s:** 22,4 Bilder/s im Mittel, keine Sekunde über 26, 703 Abstände über 50 ms; `dss-app` braucht fast zwei Kerne. Ohne Durchlauf und Rahmen (Vergleichslauf) 36,4 Bilder/s bei 49,7 %. Aus den Zeichnertests: ein Rahmen mit Glow kostet auch im Release-Bau rund 12,5 ms je Bild, zwei also rund 25 ms, dazu der Hintergrund im Durchlauf rund 5 ms; das füllt den Takt von 33 ms fast allein. Ort: Lichtlauf und Grundschein je Bild in `src/render/colorarearenderer.cpp`; Bildrate aus Messung, Anteil je Zeichner nur aus den Tests geschlossen. Gemessen mit dem Debug-Bau (die Zeit je Rahmen ist im Release-Bau gleich).
- **M3 `dss-app` in (b) 173,5 %**, Grenze 60,5 % (P16 N2 50,5 % plus 10 Prozentpunkte); Editor dabei 12,7 Bilder/s. Gleiche Ursache wie M2 vermutet (nicht geprüft), der Chat allein liegt mit 49,7 % beim Wert von P16.

**Auffälligkeit (keine Grenze im Plan):** Die Seite in Qt WebEngine zeigt mit Durchlauf und Rahmen 55,5 Bilder/s (a) und 32,6 (b). Auch im Aufbau von P16 zeigt sie auf diesem Stand nur 41,1 Bilder/s (P16 N2: 60,0), der Python-Prozess der Seite braucht dabei 97,8 % (P16: 35,8 %). Ursache nicht untersucht; ob es an P17 (z. B. `web/regler.js`) oder an der Messumgebung liegt, ist offen. Die Bildrate in OBS prüft L2.

## Handtest

Plan Abschnitt 12. Nie während eines Streams.

### Prüft Lotse (Rechte aus `CLAUDE.md`, «Umgebung»)

- **L1 Vorführung:** `scripts/vorfuehrung.sh --alles` und `--durchlauf 1`, Video und Fotos (Plan Abschnitt 11). Warum: Aussehen und Bewegung kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation «Vorführung Rahmen» als Browserquelle in der Szene «test 2», Bild der Quelle holen (Glow über den Kasten hinaus, Öffnung durchsichtig über einer anderen Quelle), Durchlauf läuft weich; danach Testquelle löschen, Szene zurück. Warum: Chromium von OBS (Canvas `filter`, Bildrate der Browserquelle).
- **L3 Dock mit fremden Belohnungen** im Modus «Automatisch» und bei fehlenden Bildern ansehen (aus N1) und UI-Fund 5 prüfen (Punkt 154). Warum: nicht im Fenster geprüft.

### Prüft der Nutzer

- **N1 Aussehen und Tempo:** Lichtlauf (Form, Länge, Tempo), Grundschein, Farbe der Rahmen, Tempo des Durchlaufs, Chat oben; dazu die Entscheide Lotse 1 bis 10 und der Tooltip «Runde gilt nur im Modus Automatisch» (`docs/01`). Warum: sichtbar, entscheidet der Nutzer.
- **N2 Rahmen um Kamera und Game-PiP** in seiner Szene in OBS (Lage und Grösse von Hand). Warum: echte Szene des Nutzers.
- **N3 Pausierte Belohnungen** bei «Automatisch» im eigenen Kanal ansehen (nur wenn das Studio die Belohnungen angelegt hat). Warum: echtes Konto.

Halte (je mit Freigabe in der Sitzung): Übernahme auf `main`, Push, Installation (Format 7 wird umgewandelt, `scripts/installieren.sh` durch den Nutzer).

## Nicht erledigt, `[OFFEN]`

- Vorführung (siehe «Geprüft»).
- **[OFFEN]** Mängel M1 bis M3 der Prüfstufe «Baustein» (Abschnitt unten), nur gemeldet.
- **[OFFEN]** Neue Punkte 147 bis 154 in `docs/04-offene-punkte.md`: Kontextmenü der Leinwand (147), Lichtlauf und Deckkraft nicht einstellbar (148), kein Verlauf der Farbfläche (149), `dss-cli` ohne `newest_at` und Eigenschaften der Farbfläche (150), Knopf «Farbe» der Textseite leer angelegt (151), Flacker-Kandidat `tst_fensterchatbot::chatEmotesLoading` (152), Release-Messung der Maske des Grundscheins (153; Debug 317 bis 346 ms je neue Grösse), UI-Fund 5 nicht im Fenster geprüft (154).
- **[OFFEN]** Die offizielle Twitch-Seite zu `is_paused` (Update Custom Reward) ist nicht im Wortlaut gelesen; belegt ist es nur durch die Typen von Twitch (twitch-api-types) und twurple.
- **[OFFEN]** Der Tooltip «Runde gilt nur im Modus Automatisch» ist eine Vorgabe von Lotse; der Nutzer bestätigt ihn bei der Präsentation.
- Übernahme auf `main`, Push, Installation: Halte nach dem Bau.

## Annahmen, Interna-Entscheide

| Entscheid | Begründung |
|---|---|
| Entscheide Lotse 1 bis 10 (Plan Abschnitt 14, `docs/01`) | Vorgabe von Lotse; der Nutzer sieht sie bei der Präsentation und kann sie ändern |
| Format 7 statt neuer Felder in 6 | Version 6 verwirft unbekannte Felder und Arten; so meldet sie «neueres Format» |
| Modus und Runde in `kern.ini`, nicht im Format und nicht in `farbwahl.json` | gilt für den ganzen Kern; `update_settings` kann Teiländerungen; `farbwahl.json` behält Format 1 |
| Zeit des Durchlaufs in den Zeichnern aus einem Anker des Kerns | wie der Übergang in P16 (K-06); kein Takt im Kern, keine Flut von Nachrichten |
| `clock_ms` des Kerns für den Lichtlauf | alle Rahmen im Gleichtakt, auch zwischen Editor und OBS |
| `ReglerState` in `dss_common` und `web/regler.js` (G3) | beide Spuren brauchen ihn; ein Ort je Zeichner |
| Lichtpunkte mit radialem Verlauf statt Unschärfe je Bild | billig genug für 30 Bilder/s, in Qt und Canvas gleich |
| Glow nicht am Kasten beschnitten, Rand 24 px | Glow nach aussen sichtbar, Kasten = äusserer Rand des Rahmens |
| Schnittstelle 23 (G2) und 24 (B1) fest | feste Reihenfolge beim Zusammenführen, kein Umnummerieren |
| Kein neuer Schalter | keine neue Verbindung nach aussen; das Pausieren nutzt die vorhandene Anbindung (Recht `channel:manage:redemptions`, P13) |
| V3: Punkte 147 bis 149 wie Plan Abschnitt 16, 150 bis 154 aus der Notiz des vorigen Abschnitts | Befunde sollen nicht verloren gehen (Regel 2, 3) |
| V3: Zahlen nur aus Commit-Texten und `docs/08` übernommen | nichts neu gemessen (Regel 3) |
| V3: Seite zu `requestAnimationFrame` in `docs/05` ohne Abruf genannt | der Zeichner der Seite nutzt es (`web/farbflaeche.js`); Wortlaut nicht gelesen |
| Prüfstufe: Lastprobe als Schalter `--durchlauf` in `scripts/chatleistung.py` statt neuem Skript | gleicher Aufbau wie P16, so ist der Vergleich mit P16 N2 auf demselben Bau möglich; (a) = `--variante nur-hintergrund`, (b) = `voll` |
| Prüfstufe: Glow der Rahmen direkt in der Overlay-Datei vor dem Start des Kerns | `dss-cli` setzt die Eigenschaften der Farbfläche nicht (Punkt 150); wie `scripts/vorfuehrung.sh` |
| Prüfstufe: Maske als «erstes Bild» von `frameTime` gemessen, Datensatz 1296 × 744 im Test statt eigenem Messprogramm | kein Produktcode; das erste Bild enthält die Maske und ein Bild (rund 12 ms), die Grenze 50 ms ist damit auch ohne dieses Bild überschritten |
| Prüfstufe: Vergleichslauf mit dem Aufbau von P16 zusätzlich | trennt die Last von Durchlauf und Rahmen von der des Chats |
| Prüfstufe: Release-Bau nur der zwei Zeichnertests | Auftrag verlangt die Messung der Maske; Lastprobe nach Plan mit dem Debug-Bau wie P16 |

## Quellen

Alle Quellen von P17 stehen in `docs/05-quellen.md`, Abschnitt «Durchlauf und Farbfläche (P17)», und in den Kommentaren der Dateien `src/twitch/helixrewards.h`, `src/common/colorarea.*`, `src/render/colorarearenderer.cpp`, `web/farbflaeche.js`. Für `is_paused` (B2, von Lotse am 2026-12-02 geprüft): https://twurple.js.org/reference/api/interfaces/HelixUpdateCustomRewardData.html und https://cdn.jsdelivr.net/npm/twitch-api-types@0.8.0/api/channel-points.d.ts; die offizielle Seite https://dev.twitch.tv/docs/api/reference/#update-custom-reward nicht im Wortlaut gelesen.

Prüfstufe «Baustein»: pidstat(1), mpstat(1) https://sysstat.github.io/ (sysstat 12.7.5, wie `scripts/leistung.py`); `QWebEngineUrlRequestInterceptor` https://doc.qt.io/qt-6/qwebengineurlrequestinterceptor.html; `requestAnimationFrame` https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames; datengetriebene Tests `QFETCH` https://doc.qt.io/qt-6/qtest.html#QFETCH. Nicht neu gelesen (kein Netz), aus früheren Bausteinen bzw. als Verweis im Skript.
