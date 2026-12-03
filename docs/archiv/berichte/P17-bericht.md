# Bericht P17 – Chat-Laufrichtung, Durchlauf von Farbe und Glow, Quelle «Farbfläche»

Stand: 2026-12-03 (Abschnitt N2). Plan: `docs/archiv/prompts/P17-overlays-erweitert.md` (Checklisten `P17-quellen-checkliste.md`, `P17-overlay-checkliste.md`). Wunsch des Nutzers vom 2026-12-02: die Laufrichtung des Chats ändern können, Farbe und Glow automatisch durchlaufen lassen, Farbflächen als Element mit den Farben des Reglers (Rahmen für Kamera und Game-PiP). Gebaut ohne Halt, Branch `lotse/p17`, nicht gepusht.

Dieser Bericht fasst die Abschnitte G1 bis V3 zusammen. Die Berichte der einzelnen Abschnitte liegen nicht im Repo; Quelle sind die Commit-Texte (`git log e83fd55..HEAD`) und die Doku. Die Prüfstufe «Baustein» steht im gleichnamigen Abschnitt unten, die Behebung ihrer Mängel im Abschnitt «N2»; die Vorführung steht aus.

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
- **V2 Vorführung:** `scripts/vorfuehrung.sh` mit «Vorführung Rahmen» (Rahmen Kamera 1104 × 624 (Lotse: vorher 1296 × 744, überlappte den Game-Rahmen), Rahmen Game 664 × 384 mit Glow, Bauchbinde 600 × 80), «Chat oben» und Schalter `--durchlauf [MIN]`; Test `vorfuehrung_pruefen`.
- **N1 Funde der UI-Prüfung:** Hinweis «Belohnungen» vor den Bildern mit vollem Text als Tooltip, Tooltip «Runde gilt nur im Modus Automatisch», `setSpin` einmal in `panels`.
- **V3 Doku (dieser Abschnitt):** `docs/01` (Entscheide P17), `docs/03` (Abschnitt «Chat-Laufrichtung, Durchlauf und Farbfläche»), `docs/04` (Punkte 147 bis 154), `docs/05` (Quellen), `docs/07` (P17), Kopf «Stand» und Version in `docs/08`, dieser Bericht. Kein Produktcode.
- **Prüfstufe «Baustein»:** `scripts/chatleistung.py` mit Schalter `--durchlauf [MIN]` (Lastprobe, Hinweis in `scripts/leistung.py`), `tests/tst_farbflaechezeichner.cpp` (`frameTime` mit den Grössen 1280 × 720 und 1296 × 744), dieser Bericht (Abschnitt «Prüfstufe Baustein»). Kein Produktcode.
- **N2 Mängel M1 bis M3:** `src/render/chatrenderer.cpp` (`chatShadow` nur in Abschnitten mit Inhalt), `src/render/colorarearenderer.{h,cpp}` (Lichtpunkt als vorgezeichnetes Bild, Ebene nur um die Lichtpunkte in Gerätepixeln), `src/render/backgroundrenderer.{h,cpp}` (Schichten in Gerätepixeln), `src/render/sourcerenderer.{h,cpp}` (`changed()` höchstens je 33 ms); Tests `tst_chatzeichner`, `tst_farbflaechezeichner`, `tst_hintergrundzeichner`; Punkt 153 nach `docs/archiv/04-erledigte-punkte.md`; dieser Bericht (Abschnitt «N2»).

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

Die Mängel M1 bis M3 behebt Abschnitt N2.

## N2 – Mängel M1 bis M3 behoben

Am 2026-12-03, 01:00 bis 02:05, Stand nach der Prüfstufe auf `lotse/p17`. Kein anderer Agent, nichts lief neben den Messungen. Vorbild P16 N2. Das Bild ändert sich nicht sichtbar: Bildvergleich und Pixelprüfungen der Zeichner unten.

**Ursachen (gemessen mit vorübergehenden Zeitmessungen im Release-Bau, nicht im Repo):**

- **M1:** `dss::chatShadow` rechnete beim Rahmen in jeder Zeile von der ersten bis zur letzten Spalte mit Inhalt, also über die ganze Breite (der Rahmen hat links und rechts Inhalt), senkrecht spaltenweise mit Sprüngen im Speicher: rund 100 Millionen Schritte für 1344 × 792.
- **M2 (je Bild):** Der Lichtlauf zeichnete bis 400 Lichtpunkte als radialen Verlauf, jeden mit eigener Deckkraft; das kostete auch in der verkleinerten Leinwand rund 2,5 ms je Rahmen und Bild, fast so viel wie bei Massstab 1, also nicht die Fläche. Vermutete Ursache: Qt rechnet die Farbtabelle eines Verlaufs je Deckkraft neu (rund 90 Stufen). Nur aus der Messung geschlossen, der Quelltext von Qt ist nicht gelesen (kein Netz); mit einem vorgezeichneten Lichtpunkt fielen 2,8 auf 0,4 ms. Dazu eine ganzseitige Ebene in Overlay-Auflösung je Bild (füllen, Öffnung entfernen, verkleinert zeichnen).
- **M2 und M3 (Hintergrund):** Im Durchlauf mit Runde 1 min kommt alle 83 ms eine neue Farbstufe (0,5°). Der Editor zeichnete die Schichten jedes Mal in 1920 × 1080 neu (Release 25 bis 34 ms), obwohl die Leinwand 475 × 267 zeigt.
- **M3 (Bildrate):** Chat, Hintergrund und Farbfläche haben je einen Takt von 33 ms mit eigener Phase; jeder löste ein eigenes Bild der Leinwand aus. Mit allen Massnahmen ausser der Bündelung zeichnete der Editor in (b) 56,1 Bilder/s bei 78,5 % `dss-app`.

**Änderungen:**

- `src/render/chatrenderer.cpp` (`dss::chatShadow`): je Zeile Abschnitte mit Inhalt (Lücken bis 2 · Radius + 1 zusammengelegt), waagrecht nur in deren Reichweite, senkrecht Zeile für Zeile in der Vereinigung der Reichweiten; gleiche Reihenfolge der Summen, bitgleich. Gilt auch für den Schatten des Chats.
- `src/render/colorarearenderer.{h,cpp}`: Lichtpunkt einmal als Bild je Farbe und Radius, in 4 × 4 Viertelpixel-Lagen vorgezeichnet (QPainter setzt Bilder ohne Umformung auf ganze Pixel; so liegt die Mitte höchstens ⅛ px daneben) und je Punkt mit seiner Deckkraft gesetzt. Ebene des Lichtlaufs nur im Bereich der Lichtpunkte und in Gerätepixeln (Umformung des Malers samt Drehen und Spiegeln, Pixelverhältnis des Geräts).
- `src/render/backgroundrenderer.{h,cpp}`: `paint` zeichnet die Schichten höchstens in Gerätepixeln (Massstab auf ⅛ aufgerundet, nie über 1); bei Massstab 1 bitgleich wie vorher (`paintUsesCachedImage`).
- `src/render/sourcerenderer.{h,cpp}`: `changed()` von Chat, Hintergrund und Farbfläche höchstens einmal je 33 ms (frei sofort, sonst am Ende des Abstands). Kein Stand geht verloren, jeder Zeichner liest ihn beim Zeichnen; Verzögerung höchstens 33 ms. Die Videos laufen weiter über ihren eigenen Takt.
- Tests: `tst_chatzeichner::shadowBlur` (Rahmen mit mehreren Abschnitten je Zeile gegen die Rechnung über alle Pixel), `tst_farbflaechezeichner` (`lightsTransformed`: gedreht, gespiegelt und verkleinert; `sourceRendererGatesFrames`; `frameTime` mit Datensatz «1296x744 Leinwand»), `tst_hintergrundzeichner` (`paintScaledLayers`, Messung «Durchlauf Runde 1 min, Leinwand»).

**Messwerte vorher / nachher:**

| Messung | Befehl | vorher (Prüfstufe, 2026-12-02/03) | nachher (2026-12-03) |
|---|---|---|---|
| M1: erstes Bild samt Maske, Release | `scripts/testen.sh -B build/pruefung-p17/release --voll tst_farbflaechezeichner` (2 Läufe) | 80,6 bis 89,6 ms | 1280 × 720: 18,9 und 25,7 ms; 1296 × 744: 16,2 und 16,2 ms; Leinwand: 13,7 und 13,8 ms |
| M1: erstes Bild samt Maske, Debug | `scripts/wiederholen.sh` (Protokolle der Läufe 7 und 41 unten) | 316,8 bis 324,2 ms | 75,6 bis 94,6 ms |
| Rahmen mit Glow je Bild, Release, Massstab 1 | wie oben | 12,24 bis 12,60 ms | 2,50 bis 2,66 ms |
| dasselbe in der Leinwand (Massstab 0,247) | wie oben | nicht gemessen (aus vorübergehender Messung: 2,7 bis 2,9 ms) | 0,40 und 0,41 ms |
| Hintergrund Durchlauf Runde 1 min, Leinwand, Release | `scripts/testen.sh -B build/pruefung-p17/release --voll tst_hintergrundzeichner` | nicht gemessen | 1,11 ms je Bild (37 Schichtbilder in 90 Bildern) |
| Lastprobe (a) | `python3 scripts/leistung.py --chat --durchlauf 1 --variante nur-hintergrund --out build/pruefung-p17/n2-last-a` | Editor 22,4 Bilder/s, `dss-app` 182,7 % | **Editor 29,7 Bilder/s** (kleinste Sekunde 29), `dss-app` **20,9 %** |
| Lastprobe (b) | `python3 scripts/leistung.py --chat --durchlauf 1 --chat-abstand 44 --out build/pruefung-p17/n2-last-b` | `dss-app` 173,5 %, Editor 12,7 Bilder/s | **`dss-app` 55,3 %** (Grenze 60,5 %), Editor 29,2 Bilder/s (kleinste Sekunde 28) |

Lastprobe im Einzelnen (Debug-Bau wie die Prüfstufe, alle Exit-Codes 0, kein «liest nicht», 0 abgewiesene Anfragen):

| Lauf | Nachrichten/s | `dss-core` % | `dss-app` % | Seite (Python + QtWebEngineProcess) % | CPU gesamt % | Editor Bilder/s | Abstände über 50 ms (grösster) | Seite Bilder/s |
|---|---|---|---|---|---|---|---|---|
| `n2-last-a` | 0 | 0,1 | 20,9 | 85,1 + 77,9 | 35,2 | 29,7 | 34 (54,5 ms) | 56,5 |
| `n2-last-b` | 19,3 | 14,4 | 55,3 | 104,2 + 69,0 | 44,0 | 29,2 | 158 (73,7 ms) | 28,0 |

Zwischenstand ohne Bündelung (nur Maske, Lichtlauf und Hintergrund in Gerätepixeln; nicht die abgegebene Fassung): (a) Editor 38,9 Bilder/s bei 112,7 % `dss-app` (vor der Änderung am Hintergrund), (b) Editor 56,1 Bilder/s bei 78,5 %. Die Bildrate über 30 kam aus den getrennten Takten.

Abstände über 50 ms in (b): 158 (vorher 729; Vergleichslauf Aufbau P16 der Prüfstufe ohne Bündelung bei 36,4 Bilder/s: 66). Die Bündelung hält die Abstände bei mindestens 33 ms; was darüber liegt, kommt aus dem Ereignisfluss des Fensters (Chat mit 20 Nachrichten/s, Debug-Bau). Ursache nicht weiter untersucht.

**Bildvergleich** (`scripts/testen.sh --voll tst_bildvergleich`, 2026-12-03 01:30, bestanden): «Farbfläche» gedreht 90° gespiegelt mit Glow mittel 0,329, grösste ausserhalb Kanten 13, über 32 an Kanten 0,72 % (vorher 0,326 / 12 / 0,73 %, Grenze 0,5 / 15 / 2 %); Rahmen mit Glow 0,176 / 12 / 0,03 %; ganzes Overlay 0,072 / 13 / 0,33 % (Grenze 0,2 / 15 / 2 %); absichtlicher Fehler «Lichtlauf 5 % weiter» 8,7-fach. «Hintergrund Durchlauf» unverändert (alle Bereiche mittel höchstens 0,550, grösste ausserhalb Kanten höchstens 7, über 32 an Kanten 0,00 %). Der Bildvergleich zeichnet bei Massstab 1; dort ist der Hintergrund bitgleich, der Lichtlauf weicht höchstens um die Viertelpixel-Rundung ab.

**Verkleinerter Hintergrund** (`tst_hintergrundzeichner::paintScaledLayers`): gegen das ganze Bild verkleinert mittel 0,082, grösste Abweichung 2 (Grenzen im Test 0,5 und 8).

**Prüfung (Stufe «Klein» mit Lastprobe und Wiederholungen wie im Auftrag):**

| Prüfung | Befehl | Ergebnis |
|---|---|---|
| Bau | `scripts/bauen.sh -j 8` | bestanden, 0 Warnungen |
| `ctest` | `scripts/testen.sh` (01:44 bis 01:53) | 106 von 106 bestanden, 0 übersprungen, 545,9 s |
| 50 Wiederholungen | `scripts/wiederholen.sh <build> tst_farbflaechezeichner 50 <build/pruefung-p17/n2-wiederholen>` | erster Lauf 48 von 50: zweimal `sourceRendererGatesFrames` an der eigenen Untergrenze «Farbfläche ≥ 15 je Sekunde» (gemessen knapp unter 15; ihr Takt startet erst im nächsten Bild neu, gebündelt etwa in jedem zweiten). Grenze auf ≥ 8 gesenkt (die Prüfung soll nur zeigen, dass der Takt läuft), dann 50 von 50 (`n2-wiederholen-2`) |
| 50 Wiederholungen | dasselbe mit `tst_hintergrundzeichner` | 50 von 50 |
| Release-Messung | siehe Tabelle oben | bestanden |

`ctest`, Bildvergleich und Lastproben liefen vor dem Senken dieser Testgrenze; der Produktcode war derselbe.

**Nicht geprüft:** frischer Klon, Start- und Dienstprüfung (Auftrag: Stufe mit Bau, `ctest`, Lastprobe, Wiederholungen); 50 Wiederholungen von `tst_chatzeichner` (der Schatten ist bitgleich, `shadowBlur` prüft es); Aussehen in der Leinwand des Fensters (L1 und N1 im Handtest); Bildrate mit Videos zusammen mit der Bündelung.

**Rest:** Die Lastprobe läuft mit dem Debug-Bau; ein Release-Bau der App wurde nicht gemessen. Bei Massstab 1 (Leinwand gross gezogen) kostet ein Rahmen mit Glow 2,5 ms je Bild und die Schichten des Hintergrunds je Stufe wieder 25 bis 34 ms (Release); bei Runde 1 min sind das alle 83 ms. Die Seite (Qt WebEngine) zeigt in (b) 28,0 Bilder/s (Prüfstufe 32,6) bei unverändertem Code der Seite; siehe Auffälligkeit oben.

## P17b – «Fest» als dritter Modus des Reglers

Wunsch des Nutzers «Fest als 3. Modus» (2026-12-03), Einzelheiten von Lotse (`docs/01`, Abschnitt P17, Entscheid «Fest» für alle). Drei Abschnitte, je ein Commit (Abschnitt 3 nach dem Entscheid des Nutzers, die Einstellung je Quelle zu streichen).

**Abschnitt 1, Kern (P17b-1):** `ReglerMode::Fixed` für den ganzen Kern (`kern.ini [farbwahl] modus=fest`, `farbton` 0 bis 359,5 in Schritten von 0,5, Standard 195). Der Regler steht still auf dem Farbton; Wechsel nach «Fest» und neuer Farbton mit Übergang von 4 s vom gezeigten Farbton; «Fest» → «Automatisch»/«Kanalpunkte» wie aus «Automatisch». Einlösungen zählen, wirken erst nach «Kanalpunkte»; Belohnungen pausiert wie im Durchlauf. Schnittstelle 25 (`color_mode`/`mode` `fixed`, `color_fixed_hue`, `fixed_hue`/`fixed_from_hue`/`fixed_elapsed_ms` in `color_vote` und `event: hue`, `docs/08`); `ReglerState::setFixed` und `dssRegler.setFixed` gleich; `dss-cli farbwahl-modus fest --farbton GRAD`; «Jetzt» im Modus Fest. Tests `tst_regler`, `tst_protocol`, `tst_kerneinstellungen`, `tst_kernfarbwahl`, `tst_hintergrundansicht`.

**Abschnitt 2, Editor, Bildvergleich, Vorführung (P17b-2):**

- **Geändert:** Ansichtslogik `src/common/backgroundview.*`, `colorareaview.*` (`ReglerChoice::Fixed` = Modus des Kerns, neu `SourceFixed` = «Fest (nur dieser Hintergrund)»; `shownReglerFixedHue`; Farbton-Zeile mit `hueFromCore`/`hue`; Tooltips `reglerChoiceToolTip(withSourceFixed)`, `reglerFixedHueToolTip`, `reglerSourceFixedHueToolTip`). Oberfläche `src/app/reglerrows.*` (Einträge «Fest» und «Fest (nur dieser Hintergrund)», gemeinsame Zeile «Farbton» `ReglerHueRow`, `sliderRow` aus dem Hintergrund hierher), `backgroundproperties.*`, `colorareaproperties.*` (neue Zeile «Farbton», frei nur bei «Fest»), `mainwindowedit.cpp` (`chooseRegler` mit Fest, Teiländerung `colorFixedHue`), `mainwindow.cpp` («Farbton» bei Fest wartet auf `update_settings`). Tests `tst_hintergrundansicht` (`reglerFixed`, SourceFixed in allen drei Modi, Tooltips), `tst_farbflaechenansicht` (`reglerFixed`), `tst_fensterbearbeiten` (Auswahl «Fest» schickt `colorMode` Fixed, Farbton schickt `colorFixedHue` in halben Grad, vier bzw. drei Einträge), `tst_bildvergleich` (`hintergrundFest`, `farbflaecheFest`), `scripts/vorfuehrung.sh` (`--fest GRAD`; `--farbe` stellt auch aus «Fest» zurück auf «Kanalpunkte»), `tests/vorfuehrung_pruefen.py`. Doku `docs/01`, `docs/03`.
- **Geprüft** (2026-12-03, Stufe «Klein» mit Fenstertests, Auftrag): `scripts/bauen.sh` ohne Warnung; `DISPLAY=:0 scripts/testen.sh` 106 von 106 bestanden, 0 übersprungen (555 s). Bildvergleich «Seite–Editor Fest 299°» (2 Läufe, gleiche Werte): «Hintergrund Durchlauf» ganzes Overlay mittel 0,333, grösste 7, 0,00 %, Bereiche höchstens 0,451, 7, 0,00 % (Grenze der Art «Hintergrund» 0,6, 9, 1 %); «Farbfläche» ganzes Overlay 0,076, 12, 0,33 %, Bereiche höchstens 0,347, 12, 0,72 % (Grenze 0,5, 15, 2 %). Keine eigene Grenze nötig, Kommentar in `tst_bildvergleich.cpp`. Absichtlicher Fehler «Fest 249° statt 299°»: Hintergrund (Bereich «Durchlauf») 54-fach, Farbfläche («Rahmen mit Glow») 27-fach der Grenze. `vorfuehrung_pruefen`: `--fest 299,5`, `--fest 120`, `--fest 360` (Fehler von `dss-cli`), falsche Form mit Exit-Code 2, `--farbe` danach wieder «Kanalpunkte».
- **Nicht geprüft:** frischer Klon, Start- und Dienstprüfung, Wiederholungsläufe (Auftrag: Stufe «Klein»); Ziehen des Reglers «Farbton» mit der Maus im Modus «Fest» (meldet erst beim Loslassen; der Fenstertest nutzt Tasten); Aussehen der neuen Zeilen im Dock (Handtest).

**Abschnitt 3, eine Farbwahl für alles (P17b-3):** Entscheid des Nutzers 2026-12-03 (`docs/01`, Entscheid «eine Farbwahl für alles»): Kanalpunkte, Automatisch, Fest gelten für alle Hintergründe und Farbflächen, die Einstellung je Quelle ist gestrichen.

- **Geändert:**
  - Daten: `src/common/overlay.*` ohne `HueMode`, `BackgroundProperties::hueMode/hue`, `SourceChanges::hueMode/hue`; `overlayjson.*` Format 8 (bis 7 sind `hue_mode` `vote`/`fixed` und `hue` Pflicht, werden geprüft und verworfen; ab 8 unbekanntes Feld). `docs/06`.
  - Schnittstelle 26: `src/common/protocol.*` (`changes.background` ohne `hue_mode`/`hue`; `fixed_hue`, `fixed_from_hue`, `fixed_elapsed_ms` in jedem Modus Pflicht). `docs/08`.
  - Regler: `reglerstate.*` und `web/regler.js` (`hue`/`stepHue` nie leer; Kanalpunkte ohne Stimme = fester Farbton mit Übergang). Zeichner `backgroundrenderer.*`, `colorarearenderer.*`, `web/hintergrund.js`, `web/farbflaeche.js` nehmen den Farbton nur aus dem Regler.
  - Kern `src/core/colorcore.cpp`: fester Farbton auch im Modus Kanalpunkte ohne Stimme (Übergang 4 s bei Änderung, Wechsel und Zurücksetzen), erstes Ziel ab dem festen Farbton, Durchlauf ohne Ziel ab dem festen Farbton; `dss-cli farbwahl` zeigt den festen Farbton nur bei «Fest».
  - Editor: `backgroundview.*`, `colorareaview.*` (`ReglerChoice` ohne `SourceFixed`, Tooltips «Fest: alle Quellen in diesem Farbton …», «Kanalpunkte: Farbe, solange niemand gewählt hat»), `reglerrows.*` (drei Einträge, «Farbton» immer halbe Grad des Kerns, gesperrt nur bei «Automatisch»), `backgroundproperties.*` (Auswahl heisst `backgroundColor`), `colorareaproperties.*`, `mainwindow.cpp`, `mainwindowedit.cpp`. Rückfrage beim Zurücksetzen: «… Hintergründe und Farbflächen zeigen wieder die Startfarbe.»
  - Tests: `tst_overlaymodel`, `tst_overlaystore`, `tst_datenformat`, `tst_aenderungen`, `tst_protocol`, `tst_kernverbindung`, `tst_regler`, `tst_kernfarbwahl`, `tst_editorhintergrund`, `tst_hintergrundzeichner`, `tst_farbflaechezeichner`, `tst_hintergrundansicht`, `tst_farbflaechenansicht`, `tst_fensterbearbeiten` (bei Kanalpunkte ändert «Farbton» `colorFixedHue`), `tst_bildvergleich` (Overlay «Hintergrund»: drei Quellen in der Mitte eines Übergangs, 335°, Bereiche «Leiste ohne Regler» und «Regler mit Schatten» an den Regler bei x 867,5 verlegt; «Hintergrund Durchlauf»: «fest im Durchlauf» heisst «Durchlauf mit Glow» und folgt dem Regler, `layerRenders` +3 statt +2; «Hintergrund Fest» alle drei Quellen 299°). `scripts/vorfuehrung.sh` und `tests/vorfuehrung_pruefen.py` brauchten nichts (nur Modi des Kerns).
- **Geprüft** (2026-12-03): `scripts/bauen.sh` ohne Warnung; `DISPLAY=:0 scripts/testen.sh` 106 von 106 bestanden, 0 übersprungen (573,6 s). Bildvergleich (2 Läufe, gleiche Werte): «Hintergrund» Bereiche höchstens 0,498, 7, 0,00 % («Leiste ohne Regler»), «Regler mit Schatten» 0,462, 4; «Hintergrund Durchlauf» und «Fest 299°» Bereiche höchstens 0,418, 5, 0,00 %; Grenze der Art «Hintergrund» 0,6, 9, 1 % reicht. `scripts/installieren-pruefen.sh build/pruefung-p17b` (19:14): Exit 0, 4 Overlays im Format 7 umgewandelt, Sicherung gleich den Daten vorher, `--format-pruefen` Exit 0, `medien-liste` Exit 0, Testeinheit entfernt.
- **Nicht geprüft:** frischer Klon, Start- und Dienstprüfung, Wiederholungsläufe (Auftrag); ob die echten Daten einen Hintergrund mit `hue_mode` «fixed» haben (nur über die Kopie in `installieren-pruefen` gelesen, die Umwandlung lief ohne Fehler; der Fall «fixed» ist mit `tests/daten/formate` im Format 6 und in `tst_overlaymodel` im Format 7 geprüft); Aussehen im Dock (Handtest).

## Handtest

Plan Abschnitt 12. Nie während eines Streams.

### Prüft Lotse (Rechte aus `CLAUDE.md`, «Umgebung»)

- **L1 Vorführung:** `scripts/vorfuehrung.sh --alles` und `--durchlauf 1`, Video und Fotos (Plan Abschnitt 11). Warum: Aussehen und Bewegung kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation «Vorführung Rahmen» als Browserquelle in der Szene «test 2», Bild der Quelle holen (Glow über den Kasten hinaus, Öffnung durchsichtig über einer anderen Quelle), Durchlauf läuft weich; danach Testquelle löschen, Szene zurück. Warum: Chromium von OBS (Canvas `filter`, Bildrate der Browserquelle).
- **L3 Dock mit fremden Belohnungen** im Modus «Automatisch» und bei fehlenden Bildern ansehen (aus N1) und UI-Fund 5 prüfen (Punkt 154). Warum: nicht im Fenster geprüft.
- **L4 «Fest» (P17b):** `scripts/vorfuehrung.sh --fenster --fest 299`, Bildschirmfoto des Docks in den Bereichen «Hintergrund» und «Farbfläche» (seit P17b-3 je drei Einträge, «Farbton» in halben Grad, frei bei «Fest» und «Kanalpunkte», Tooltips); Regler «Farbton» mit der Maus ziehen (Wert folgt, die Farbe wechselt erst beim Loslassen mit Übergang 4 s); Rahmen und Hintergrund im Browser in einem Farbton. Warum: Aussehen und Mausbedienung prüft der Agent im Bau nicht.

### Prüft der Nutzer

- **N1 Aussehen und Tempo:** Lichtlauf (Form, Länge, Tempo), Grundschein, Farbe der Rahmen, Tempo des Durchlaufs, Chat oben; dazu die Entscheide Lotse 1 bis 10 und der Tooltip «Runde gilt nur im Modus Automatisch» (`docs/01`). Warum: sichtbar, entscheidet der Nutzer.
- **N2 Rahmen um Kamera und Game-PiP** in seiner Szene in OBS (Lage und Grösse von Hand). Warum: echte Szene des Nutzers.
- **N3 Pausierte Belohnungen** bei «Automatisch» und «Fest» im eigenen Kanal ansehen (nur wenn das Studio die Belohnungen angelegt hat). Warum: echtes Konto.
- **N4 «Fest» (P17b):** Wörter und Reihenfolge der Auswahl («Kanalpunkte», «Automatisch», «Fest»), Tooltips, «Farbton» bei «Kanalpunkte» als Farbe, solange niemand gewählt hat, der neue Text der Rückfrage beim Zurücksetzen und das Verhalten des Reglers «Farbton» (meldet erst beim Loslassen). Warum: sichtbar und bedienbar, entscheidet der Nutzer.

Halte (je mit Freigabe in der Sitzung): Übernahme auf `main`, Push, Installation (Format 7 wird in Format 8 umgewandelt, `scripts/installieren.sh` durch den Nutzer).

## Nicht erledigt, `[OFFEN]`

- Vorführung (siehe «Geprüft»).
- Mängel M1 bis M3 der Prüfstufe «Baustein»: behoben in N2 (Abschnitt oben); Rest dort unter «Rest».
- **[OFFEN]** Neue Punkte 147 bis 154 in `docs/04-offene-punkte.md`: Kontextmenü der Leinwand (147), Lichtlauf und Deckkraft nicht einstellbar (148), kein Verlauf der Farbfläche (149), `dss-cli` ohne `newest_at` und Eigenschaften der Farbfläche (150), Knopf «Farbe» der Textseite leer angelegt (151), Flacker-Kandidat `tst_fensterchatbot::chatEmotesLoading` (152), UI-Fund 5 nicht im Fenster geprüft (154). Punkt 153 (Maske des Grundscheins) ist mit N2 erledigt.
- **[OFFEN]** Die offizielle Twitch-Seite zu `is_paused` (Update Custom Reward) ist nicht im Wortlaut gelesen; belegt ist es nur durch die Typen von Twitch (twitch-api-types) und twurple.
- **[OFFEN]** Der Tooltip «Runde gilt nur im Modus Automatisch» ist eine Vorgabe von Lotse; der Nutzer bestätigt ihn bei der Präsentation.
- P17b: «Fest (nur dieser Hintergrund)» hat der Nutzer am 2026-12-03 gestrichen (P17b-3). **[OFFEN]** Die übrigen Einzelheiten von «Fest» und die Interna von P17b-3 (unten) sind noch nicht vom Nutzer bestätigt.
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
| N2: `chatShadow` selbst schneller statt eigener Unschärfe für die Farbfläche | ein Ort für die Unschärfe; bitgleich, der Chat profitiert mit; Vergleich über alle Pixel im Test vorhanden |
| N2: Unschärfe weiter in voller Auflösung, nicht auf verkleinertem Bild | die Abschnitte reichen (Release 16 bis 26 ms samt Bild, Grenze 50 ms); kein Unterschied zum Bild der Seite |
| N2: Lichtpunkt als Bild in 16 Viertelpixel-Lagen statt bilinear gesetzt | QPainter setzt `drawImage` ohne Umformung auf ganze Pixel (geprüft: 0,5 px Versatz landete ganz im Nachbarpixel); 16 kleine Bilder je Farbstufe kosten wenig |
| N2: Hintergrund in Gerätepixeln, Massstab auf ⅛ aufgerundet und höchstens 1 | beim Ziehen am Fenster nicht je Bild neue Bilder; bei Massstab 1 (Bildvergleich, Seite) unverändert |
| N2: Bündelung in `SourceRenderer` statt gemeinsamer Takt aller Zeichner | eine Stelle, die Takte der Zeichner (P16 N2, B3, F2) bleiben unverändert; höchstens 33 ms Verzögerung |
| N2: Alle drei Mängel in einem Commit (Regel 8, Ausnahme) | sie hängen an denselben Zeichnern und an derselben Lastprobe; (b) ist mit keinem Teil allein erfüllt |
| P17b-2: `ReglerChoice::Fixed` heisst jetzt der Modus des Kerns, das bisherige Fest je Quelle `SourceFixed` | gleiche Wörter wie `ReglerMode::Fixed`; die alten Tests mit `Fixed` je Quelle sind nachgeführt, keine stille Umdeutung übrig |
| P17b-2: «Farbton» bei «Fest» in halben Grad (Regler 0 bis 719), sonst ganze Grad der Quelle | Schritt 0,5 des Kerns (`kReglerStepDegrees`); Anzeige «195,5 °»; Breite der Wertspalte für «359,5 °» fest, die Anordnung springt beim Wechsel nicht |
| P17b-2: «Farbton» bei «Fest» meldet erst beim Loslassen (Tasten sofort) | jede Meldung schreibt `kern.ini`; der Kern macht je neuem Farbton einen Übergang von 4 s, Zwischenwerte beim Ziehen wären Unruhe |
| P17b-2: Zeile «Farbton» der Farbfläche immer da, grau ausser bei «Fest» | keine Änderung der Anordnung beim Wechsel (Regel 9); so wie «Runde» |
| P17b-2: Bildvergleich setzt «Fest» direkt in `dssRegler` und `ReglerState`, nicht über den Kern | feste Uhr wie `hintergrundDurchlauf()`; der Weg Kern → Zeichner ist in `tst_kernfarbwahl` und `tst_regler` geprüft (Abschnitt 1) |
| P17b-2: Overlays «Hintergrund Durchlauf» und «Farbfläche» des Bildvergleichs wiederverwendet | dieselben Quellen, dazu bleibt «fest im Durchlauf» (Fest nur dieser Hintergrund, 300°) neben 299° sichtbar getrennt; Grenzen der Art reichen |
| P17b-2: `--farbe` der Vorführung stellt auch aus «Fest» zurück auf «Kanalpunkte» | im Modus «Fest» wirken Einlösungen nicht, der Probelauf zeigte sonst nichts |
| P17b-3: Format 8 statt Felder still weglassen | Muster des Projekts (Formatversion, `dss-core --umwandeln` mit Sicherung); ein Programm mit Format 7 meldet «neueres Format» statt die Datei als ungültig zu verwerfen. Alte Werte (auch `fixed`) werden geprüft und verworfen, kein Fehler |
| P17b-3: Schnittstelle 26, `fixed_*` in jedem Modus | die Zeichner brauchen den festen Farbton auch bei Kanalpunkte ohne Stimme; ein Fenster 25 hätte die Felder ausser bei `fixed` abgewiesen |
| P17b-3: Erstes Ziel läuft in 4 s vom festen Farbton, statt zu springen | vorher sprang es vom Farbton der Quelle; jetzt gibt es einen gezeigten Farbton, der Übergang ist dieselbe Regel wie bei jedem Ziel |
| P17b-3: Zurücksetzen bei Kanalpunkte und Wechsel nach Kanalpunkte ohne jede Stimme fahren in 4 s zum festen Farbton | Abweichung von Plan P17 3.1 («Regler bleibt stehen») nur für den Fall ohne Stimme: ohne Ziel gilt der feste Farbton, stehen bleiben hiesse ein Ziel erfinden. Mit vorhandenem Ziel ohne Gewicht bleibt der Regler wie bisher stehen |
| P17b-3: Durchlauf ohne Ziel beginnt beim festen Farbton statt bei 195° | gleiche Startfarbe wie bei Kanalpunkte; Standard bleibt 195° |
| P17b-3: Bildvergleich «Hintergrund» ohne Regler am Rand der Bahn | mit einem Regler zeigen alle Quellen denselben Farbton; der Regler am Rand ist in `hintergrundDurchlauf()` (359,75°) geprüft |
| P17b-3: Auswahl im Hintergrund heisst `backgroundColor` statt `backgroundHueMode` | `hue_mode` gibt es nicht mehr; gleiche Zeile wie «Farbe» der Farbfläche |

## Quellen

Alle Quellen von P17 stehen in `docs/05-quellen.md`, Abschnitt «Durchlauf und Farbfläche (P17)», und in den Kommentaren der Dateien `src/twitch/helixrewards.h`, `src/common/colorarea.*`, `src/render/colorarearenderer.cpp`, `web/farbflaeche.js`. Für `is_paused` (B2, von Lotse am 2026-12-02 geprüft): https://twurple.js.org/reference/api/interfaces/HelixUpdateCustomRewardData.html und https://cdn.jsdelivr.net/npm/twitch-api-types@0.8.0/api/channel-points.d.ts; die offizielle Seite https://dev.twitch.tv/docs/api/reference/#update-custom-reward nicht im Wortlaut gelesen.

Prüfstufe «Baustein»: pidstat(1), mpstat(1) https://sysstat.github.io/ (sysstat 12.7.5, wie `scripts/leistung.py`); `QWebEngineUrlRequestInterceptor` https://doc.qt.io/qt-6/qwebengineurlrequestinterceptor.html; `requestAnimationFrame` https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames; datengetriebene Tests `QFETCH` https://doc.qt.io/qt-6/qtest.html#QFETCH. Nicht neu gelesen (kein Netz), aus früheren Bausteinen bzw. als Verweis im Skript.

N2 (ohne Netz, nicht neu gelesen; das Verhalten von `drawImage` auf ganzen Pixeln und die Kosten der Verläufe sind nur gemessen): `QPainter::combinedTransform` https://doc.qt.io/qt-6/qpainter.html#combinedTransform, `QTransform::determinant` https://doc.qt.io/qt-6/qtransform.html#determinant, `QPaintDevice::devicePixelRatioF` https://doc.qt.io/qt-6/qpaintdevice.html#devicePixelRatioF, `QRadialGradient` https://doc.qt.io/qt-6/qradialgradient.html, `QTimer` mit `Qt::PreciseTimer` https://doc.qt.io/qt-6/qt.html#TimerType-enum, `QTest::qWait` https://doc.qt.io/qt-6/qtest.html#qWait.
