# Checkliste P16: Aussehen der Quellen «Chat» und «Hintergrund» in beiden Zeichnern (A6, A7, B3, B4)

Ergebnis von `ui-consistency:finding-patterns` für den Plan `P16-overlays.md`, Abschnitt 7. Eingeordnet als **neue Teile über zwei Seiten** (das Bild der Leinwand im Editor und die Seite der Browserquelle, die der Zuschauer im Stream sieht), also die ganze Phase. Liegt auf Auftrag im Repo. Lesestand 2026-12-01, Branch `lotse/p16` = d26f400. Der Code gewinnt.

**Entwurf:** die Vorlage des Hintergrunds aus dem Lotse-Tool (`build/vorlage-p16/lotse-hintergrund/`, nicht im Repo) gibt Ebenen, Mischmodi und Faktoren (Plan 5.2); für den Chat gibt es keinen Entwurf, die Gestalt steht im Plan 4.1 (Entscheide Lotse 1 bis 8). Die Werte der Vorlage sind Werte der Quelle, kein Theme: Das Overlay hat **kein Theme**, seine Werte stehen im Format (Plan 2) oder als benannte Konstanten in `dss_common` (beide Zeichner lesen dieselben Zahlen, die Seite als Kopie in JavaScript mit Test).

**Referenz:** die Art `text` (Zeichner Editor `src/render/sourcerenderer.cpp`, Seite `web/overlay.js`, Text als SVG mit `FontFace`, Grundlinien aus `fonts`, `docs/08`, «Seite (zweiter Zeichner)»), gewählt nach Stufe 7 (die einzige Art, die Text in beiden Zeichnern selbst setzt, K-04).

**Art und Familie:** «Art einer Quelle, gezeichnet von beiden Zeichnern» (K-01 bis K-08). Familie: 3 Mitglieder (`text`, `image`, `video`) von 3 Kandidaten. Grenze: `src/render`, `src/common` (Geometrie), `web/`.

---

## 1. Blockierend oder offen in der Logik

Nichts blockiert. `[OFFEN]` Emoji-Schriften der zwei Rechner (Plan 4.4, 16.); `[OFFEN]` Werte von Sättigung und Glow des Nutzers im Lotse-Tool (Plan 2.).

## 2. Baum der Rollen

```
Quelle «Chat» (Kasten der Quelle, gedreht und gespiegelt wie jede Quelle)
  Nachricht × n              von unten nach oben, Abstand 0,75 × Schriftgrösse
    Kopfzeile                Symbol (Zeilenhöhe, YouTube mit Faktor), Abstand 0,4 em, Name SemiBold,
                             Farbe vom Kern
    Zeilen                   vom Kern umbrochen, Einzug = Breite von Symbol + Abstand
      Text                   Regular, text_color
      Emote                  Höhe = Zeilenhöhe, animiert
    GIF-Zeile                höchstens 4 Zeilenhöhen, Seitenverhältnis
  Schatten                   auf Text, Name, Emotes, GIF
  Ein- und Ausblenden        Deckkraft und Nachrücken nach Formel
Quelle «Hintergrund»
  Grund                      #0d0b0a, Bild cover
  Schicht «Grund»            Verlauf 60°, Maske Wellen, overlay
  Schicht «Kräftig»          nur bei Sättigung > 100 %, hard-light
  Schicht «Glow»             Maske Glow, screen
  Farbleiste                 ganze Breite, unten, Höhe bar_height
  Regler                     Kreis, Ring, Schatten, Füllung = Farbe am Regler
```

---

## 3. Checkliste

Grundlage der Zeilen: `docs/08` «Seite (zweiter Zeichner)» und «Laufzustand», `docs/01` K-01 bis K-08 mit Nachtrag zu K-04, `docs/06` «Quelle» (Transformation für alle Arten), Vorlage `stil-auszug.css:7–24`. Suchen: `units_per_em|hmtx|unitsPerEm` über `src` (Schriftmasse im Kern: `sourcegeometry.cpp:198–233`, `overlayserver.cpp:780`), `kYouTubeBoxFactor`, `platformSymbol` in `chatbotpage.cpp`.

- [ ] **Kasten:** Beide Arten nutzen die Transformation der Quelle wie alle Arten (Lage, Grösse, Drehung, Spiegeln, `docs/06`, «Quelle»), Inhalt am Kasten abgeschnitten. Entschieden: Mehrheit, 3 von 3 Arten.
- [ ] **Zeilen vom Kern:** Kein Zeichner bricht selbst um; Zeilen, Lage der Emotes, Höhe je Nachricht und welche Nachrichten passen, kommen aus `overlay_chat` bzw. SSE `chat`. Entschieden: Festlegung des Nutzers (K-04, Nachtrag 2026-11-02), Stufe 2.
- [ ] **Schrift:** Be Vietnam Pro aus `media/` (Regular Text, SemiBold Name), Seite über `FontFace` mit derselben Datei, Grundlinien aus den Massen des Kerns wie bei `text` (`fontMetricPixels`). Entschieden: wie verlangt («Be Vietnam Font»); Weg wie die Referenz `text` (1 von 1 Art mit Text).
- [ ] **Masse aus der Schriftgrösse:** Zeilenhöhe 1,45 em, Abstand der Nachrichten 0,75 em, Abstand Symbol–Name 0,4 em, Einzug = Symbolbreite + 0,4 em, GIF höchstens 4 Zeilenhöhen; als benannte Konstanten in `dss_common` (`chatlayout.h`) und gleich in `web/chat.js`, ein Test vergleicht sie. Entschieden: Entscheid Lotse 1 bis 4 («viel Luft»), keine Theme-Werte, weil das Overlay keines hat.
- [ ] **Namensfarbe:** fertig vom Kern (mit Aufhellen, Plan 4.3); kein Zeichner rechnet Farben. Entschieden: wie verlangt («Name in der Farbe des Zuschauers»), Lesbarkeit nach Plan 4.3.
- [ ] **Symbol:** `twitch-farbig.svg`, `youtube-farbig.svg` aus dem Ordner des Nutzers (Editor über `symbolPath`, Seite über `…/symbol/…`), Höhe der Kopfzeile, YouTube im Kasten `kYouTubeBoxFactor`; ohne Datei kein Symbol, kein Platzhalter. Entschieden: Referenz für diese Rolle ist die Liste im Reiter «Chat-Bot» (`chatbotpage.cpp:464–517`, 1 von 1), wie verlangt («wie im Reiter «Chat-Bot»»).
- [ ] **Emotes und GIFs:** Bilder unverändert gestreckt in ihren Kasten, animiert mit eigener Uhr (Editor 30 ms wie `kEmoteTickMs`, Seite durch den Browser); Zero-Width über dem vorigen Emote. Entschieden: geteilte Logik `chatSegments`/`chatGifs` (`emotes.h`), Takt wie `chatbotpage.cpp:86`.
- [ ] **Schatten:** Versatz 1 px nach unten, Unschärfe 3 px, Schwarz 55 %; Editor mit eigener Gauss-Unschärfe der Alpha-Maske, Seite mit `drop-shadow`; Abweichung im Bildvergleich gemessen. Entschieden: Entscheid Lotse 5 («feiner Schatten»); keine Mitglieder mit Schatten, Stelle ohne Mitglied.
- [ ] **Bewegung:** Einblenden 250 ms und Nachrücken 250 ms ease-out, Ausblenden 1 s; Hintergrund: Übergang 4 s ease-in-out auf dem kürzeren Weg im Farbkreis, Regler am Rand doppelt gezeichnet. Formeln in `dss_common` und gleich in JavaScript, Zeit vom Kern (`age_ms`, `elapsed_ms`). Entschieden: Festlegung K-06 (Formel mit Zeit, beide Zeichner gleich), Werte Entscheid Lotse 6 und 12.
- [ ] **Hintergrund-Ebenen:** genau die Ebenen, Mischmodi, Faktoren und Helligkeiten der Vorlage (Plan 5.2, `stil-auszug.css:12–24`); Verlauf als 17 vorab gerechnete sRGB-Stopps aus `backgroundcolors`; Seite mit Canvas 2D (`destination-in`, `overlay`, `hard-light`, `screen`), Editor mit den gleichnamigen `QPainter::CompositionMode`. Entschieden: wie verlangt («wie der Background vom Lotse-Tool»), Weg Entscheid im Plan (Annahmen: Canvas statt CSS).
- [ ] **Farbleiste und Regler:** Leiste über die ganze Breite des Kastens, ganz unten, Farbkreis 0 → 360 bei L 0,75, C 0,15; Regler-Kreis 2,5 × Leistenhöhe, weisser Ring 0,25 × Leistenhöhe, Schatten Schwarz 40 % mit Unschärfe 0,5 × Leistenhöhe. Entschieden: wie verlangt («Farbbar unten über die ganze Länge»), Masse Entscheid Lotse 12.
- [ ] **Bildvergleich (K-07, K-08):** je ein Test-Overlay «Chat» (Testsymbole, Test-Emotes, ein GIF als erstes Bild, festes Alter, ohne Emoji) und «Hintergrund» (Testbilder, fester Farbton, Mitte eines Übergangs, Regler am Rand); Grenze gemessen und im Test mit Begründung festgehalten wie in P11. Entschieden: Festlegung K-07/K-08, Stufe 2.
- [ ] **Nicht übernehmen:** aus `stil-auszug.css` nur die Ebenen des Hintergrunds, nicht `.schale`, `.desktop`, `.leiste` und die übrigen Regeln des Lotse-Tools; kein «Farbe wandert» (`schale-farbton-stellen.txt`, das ist eine eigene Funktion des Lotse-Tools); keine Bilder des Nutzers in Tests oder im Repo; keine Markenlogos in den Testdaten (eigene Testsymbole).

---

## 4. Entscheide

- Stufe 2 (Festlegungen des Nutzers): K-04 mit Nachtrag, K-06, K-07, K-08.
- Stufe 3 (wie verlangt): Be Vietnam Pro, Farbe des Zuschauers, Symbol wie im Reiter «Chat-Bot», Ebenen wie im Lotse-Tool, Leiste über die ganze Breite.
- Stufe 4: `chatSegments`, `chatGifs`, `symbolPath`, `fontMetricPixels`.
- Entscheide Lotse 1 bis 8 und 12 (Plan 15.) für alle Masse, Zeiten und Farben ohne Vorbild.
- Keine Theme-Werte (das Overlay hat keines); jede Zahl als benannte Konstante an einer Stelle in C++ und gespiegelt in JavaScript mit Test.

## 5. Nicht gelesen, Kosten

- Nicht geöffnet: `src/render/sourcerenderer.cpp`, `web/overlay.js` (nur aus `docs/08` bekannt), `tests/bildvergleich.cpp`, `src/app/emoteimages.cpp`. A6, A7, B3, B4 lesen sie vor dem Bau und prüfen diese Zeilen gegen den Code.
- Kosten: gemeinsam mit `P16-quellen-checkliste.md`, Abschnitt 5.
