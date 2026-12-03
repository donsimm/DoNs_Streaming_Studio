# 06 – Format der Overlay-Datei

Stand: 2026-11-17 (Dateien des Kamera-Dienstes und Schritte «Kamera-Position»/«Licht-Preset», P15; davor 2026-11-15: P04, Nachträge P05, Test des Beispiels P07, Liste `liste.json` P08, Ausgabe ein/aus P10, Medienliste `medien.json` P10b, Lautstärke und Stumm der Videos P12b, Format 5, Dateien des Chat-Bots P14 a). Diese Datei ist die Vorlage für beide Zeichner (K-01): den Zeichner im Editor und den Zeichner der Browserquelle. Massgebend ist der Code in `src/common/overlay.h`, `src/common/overlayjson.cpp` und `src/common/overlaystore.cpp`; das Beispiel unten lädt ein Test (`tst_overlaystore`, Fall `formatDocExample`).

## Datenordner

Ohne Angabe nimmt das Programm den Ordner, den `QStandardPaths::AppDataLocation` liefert, mit dem Programmnamen `dons-streaming-studio`. Unter Linux ist das `~/.local/share/dons-streaming-studio` bzw. `$XDG_DATA_HOME/dons-streaming-studio`, wenn `XDG_DATA_HOME` gesetzt ist (Quelle: https://doc.qt.io/qt-6.8/qstandardpaths.html; auf dem Studio-PC geprüft, siehe `docs/archiv/berichte/P04-bericht.md`). Für Tests und Handtest lässt sich ein anderer Ordner wählen (`dss-cli --datenordner PFAD`).

```
<Datenordner>/
├── overlays/
│   └── <Kennung>.json        ein Overlay je Datei, Name = Kennung des Overlays
├── media/
│   └── <SHA-256>.<Endung>    Kopien der Dateien des Nutzers (Bild, Video, Schrift)
├── live-bilder/
│   └── <SHA-256>.<png|jpg>   Profilbilder des Laufzustands (P14 d), beim Start des Kerns geleert
├── liste.json                Reihenfolge und Ordner der Overlay-Liste (P08), siehe «Liste»
├── medien.json               Namen und Ordner der Mediendateien (P10b), siehe «Medienliste»
├── obs-quellen.json          Quellen in OBS je Overlay (P10c), siehe unten
├── aktionen.json             Aktionen, Befehle, Zeitnachrichten des Chat-Bots (P14), siehe «Aktionen»
├── variablen.json            dauerhafte Variablen und Zähler der Befehle (P14), siehe «Variablen»
├── zuschauer.json            Login und Anzeigename je Twitch-ID (P14), siehe «Zuschauer, Zitate, Archiv»
├── zitate.json               Zitate aus Streamer.bot (P14)
├── streamerbot-archiv.json   übrige Daten aus Streamer.bot, unverändert aufbewahrt (P14)
├── twitch-sitzung.json       Zuschauer, die im laufenden Stream schon geschrieben haben (P13), siehe unten
└── tokens.json               Token pro Overlay, Dateirechte 0600
```

- **overlays/**: Jede Datei ist JSON in UTF-8. Gespeichert wird atomar (`QSaveFile`: temporäre Datei, danach Umbenennen).
- **media/**: Fügt der Nutzer eine Datei hinzu, legt die Software eine Kopie an. Der Dateiname ist der SHA-256 des Inhalts (64 Zeichen, Kleinbuchstaben) und die Endung der ursprünglichen Datei in Kleinbuchstaben. Gleicher Inhalt ergibt also nur eine Kopie. Seit P10b lassen sich ungenutzte Kopien löschen (Dock «Medien», `dss-cli medium-loeschen`); von selbst löscht der Kern nichts. Erlaubte Endungen: Bild `png`, `jpg`, `jpeg`; Video `webm`, `mp4`; Schrift `ttf`, `otf`; seit P14 t Ton `mp3`, `wav`, `ogg`, `m4a` (Töne für den Chat-Bot, ohne Quelle in einem Overlay; `medien.json` bleibt in Format 1).
- **live-bilder/** (seit P14 d): Profilbilder, die der Kern für den Laufzustand eines Overlays lädt (`docs/08-kern-schnittstelle.md`, «Laufzustand»). Nur der Kern schreibt hier, höchstens 200 Dateien, die ältesten ungenutzten werden gelöscht; beim Start leert er den Ordner. Keine Overlay-Datei verweist darauf.
- **tokens.json**: Die Token stehen nicht in den Overlay-Dateien, damit sich diese ohne Token weitergeben lassen. Inhalt: `{"format_version": 1, "tokens": {"<Kennung>": "<Token>"}}`. Ein Token sind 32 Byte aus der Zufallsquelle des Betriebssystems (`QRandomGenerator::system()`), geschrieben als Base64url ohne `=` (43 Zeichen). Der Token erscheint nie im Protokoll.
- **obs-quellen.json** (seit P10c, E-29): Zuordnung Overlay zu Browserquelle in OBS, gespeichert atomar (`QSaveFile`), nur vom Kern. Inhalt: `{"format":1,"quellen":[{"overlay":"<Kennung>","input_uuid":"<Kennung in OBS>","input_name":"<Name in OBS>"}]}`. Die Zuordnung läuft über `input_uuid`, bleibt also beim Umbenennen in OBS gültig. Fehlt die Quelle in OBS, bleibt der Eintrag: Bei einer anderen Szenensammlung fehlt sie nur scheinbar. Ohne Token und ohne Adresse. Ungültige Datei: wird in `obs-quellen.json.ungueltig-<JJJJMMTT-hhmmss>` umbenannt, der Kern beginnt ohne Zuordnung (bestehende Quellen übernimmt der Abgleich, wenn die Adresse genau stimmt).
- **twitch-sitzung.json** (seit P13): Damit «erste Nachricht im Stream» (`twitch.first_message`) nach einem Neustart des Kerns im selben Stream nicht doppelt kommt, schreibt der Kern die Twitch-Benutzer-IDs der Zuschauer, die seit dem Start des Streams geschrieben haben, verzögert und atomar (`QSaveFile`) hierher, nur vom Kern (`src/twitch/chatsession.h`). Inhalt: `{"started_at":"<Start des Streams laut Twitch>","user_ids":["<ID>", …]}`, ohne Namen und ohne Nachrichten. Beim Start übernimmt der Kern die Liste nur, wenn Twitch denselben `started_at` meldet, sonst verwirft er sie. Ohne laufenden Stream schreibt er nichts; beim Ende des Streams löscht er die Datei.
- **Anmeldungen bei Twitch** liegen nicht im Datenordner, sondern verschlüsselt neben `kern.ini` (wie `obs-passwort.cred`, F1, Regel 12): `twitch-token.cred` (Kanal), `twitch-bot-token.cred` (Bot) und `twitch-client-secret.cred` (Client Secret der App), je mit `systemd-creds --user` (Namen `dss-twitch-token`, `dss-twitch-bot-token`, `dss-twitch-client-secret`). Eine Token-Datei enthält verschlüsselt Access- und Refresh-Token, Ablaufzeit, Benutzer-ID, Anmeldename und Rechte; «Abmelden» löscht sie. Das App-Token für das Abzeichen «Chat Bot» bleibt nur im Speicher. Einzelheiten: `docs/08-kern-schnittstelle.md`, «Anbindung an Twitch».

## Liste (`liste.json`)

Seit P08. Reihenfolge der Overlays in der Liste des Fensters und Ordner (`docs/01-festlegungen.md`, Abschnitt «Overlay-Liste»). Die Datei gehört dem Kern; massgebend ist der Code in `src/common/overlaylist.h/.cpp` und `src/common/overlaystore.cpp`.

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `format_version` | ganze Zahl | genau `1` | Version des Formats der Liste (unabhängig von der Overlay-Datei) |
| `entries` | Liste | 0 oder mehr Einträge | Einträge der obersten Ebene, oben zuerst |

Eintrag der Art `overlay`:

| Feld | Typ | Bedeutung |
|---|---|---|
| `kind` | Text `overlay` | Art des Eintrags |
| `id` | Text, UUID | Kennung des Overlays (wie in der Overlay-Datei) |

Eintrag der Art `folder` (Ordner):

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `kind` | Text `folder` | | Art des Eintrags |
| `id` | Text, UUID | eindeutig | Kennung des Ordners, ändert sich nie |
| `name` | Text | nicht leer (nicht nur Leerzeichen) | Name des Ordners; gleiche Namen sind erlaubt |
| `expanded` | true/false | | in der Liste aufgeklappt |
| `overlays` | Liste von UUID | | Kennungen der Overlays im Ordner, oben zuerst. Nur Overlays: Ein Ordner im Ordner ist im Format nicht möglich (eine Ebene) |

Regeln:

- Gespeichert wird atomar (`QSaveFile`) bei jeder Änderung der Liste (verschieben, Ordner anlegen, umbenennen, löschen, auf- und zuklappen) und wenn ein Overlay angelegt, kopiert oder gelöscht wird. Ein neues Overlay kommt ans Ende der obersten Ebene, eine Kopie direkt nach das Original (im selben Ordner).
- Fehlt die Datei, gilt die Reihenfolge nach Name (ohne Gross-/Kleinschreibung, dann Adresse); die Datei entsteht bei der ersten Änderung.
- Gelesen wird streng wie die Overlay-Datei: Ein fehlendes, unbekanntes oder ungültiges Feld, eine Kennung, die mehrfach vorkommt, oder eine andere `format_version` machen die Datei ungültig.
- Overlays, die in der Datei fehlen (zum Beispiel mit `dss-cli` bei angehaltenem Kern angelegt), kommen in der Reihenfolge nach Name ans Ende der obersten Ebene. Einträge zu Overlays, die es nicht gibt, fallen weg. Das geschieht beim Laden nur im Speicher; die Datei wird erst bei der nächsten Änderung neu geschrieben.
- Eine ungültige Datei wird beim Laden gemeldet (`liste.json: …`) und nicht überschrieben. Die Liste fällt auf «nach Name» zurück; Änderungen der Liste werden mit einer Meldung abgewiesen, bis die Datei repariert oder entfernt und der Kern neu geladen ist (SIGHUP). Overlays anlegen, kopieren und löschen geht weiter.
- `dss-cli overlay-liste` zeigt die Overlays in derselben Reihenfolge, mit dem Namen des Ordners (`–` auf der obersten Ebene).

Beispiel: «Überblick Start» oben, darunter der Ordner «Szenen» mit einem Overlay.

```json
{
    "entries": [
        {
            "id": "db7f47a9-dee3-4de5-b056-40b5b3507607",
            "kind": "overlay"
        },
        {
            "expanded": true,
            "id": "5c0f9a1e-2b7d-4e43-9d5a-8f1e2c3b4a50",
            "kind": "folder",
            "name": "Szenen",
            "overlays": [
                "7be08f35-6885-4a95-9c32-939c45a688ea"
            ]
        }
    ],
    "format_version": 1
}
```

## Overlay

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `format_version` | ganze Zahl | `1` bis `8` | Version des Formats. Geschrieben wird immer `8`. Eine höhere Zahl wird abgewiesen, nicht geraten. Versionen 1 (P04 bis P08), 2 (P09), 3 (P09b bis P10-vor), 4 (P10 bis P12b b4), 5 (P12b bis P15), 6 (P16) und 7 (P17 bis P17b-2) werden weiter gelesen, siehe «Versionen». |
| `id` | Text | UUID, Kleinbuchstaben, ohne Klammern | Kennung, ändert sich nie. Bestimmt den Dateinamen. |
| `name` | Text | nicht leer (nicht nur Leerzeichen) | frei wählbarer Name |
| `address` | Text | `a-z`, `0-9`, einzelne `-` dazwischen | Adresse für die Browserquelle, siehe «Adresse» |
| `width` | ganze Zahl | 1 bis 7680 | Breite der Leinwand in Pixeln |
| `height` | ganze Zahl | 1 bis 4320 | Höhe der Leinwand in Pixeln |
| `output` | true/false | | seit Version 4 (P10): Ausgabe ein (E-24). `false` = die Browserquelle zeigt nichts (leer, durchsichtig) und bleibt verbunden; der Editor zeigt und bearbeitet das Overlay weiter. Neue Overlays: `true`; eine Kopie übernimmt den Wert |
| `sources` | Liste | 0 oder mehr Quellen | Zeichenreihenfolge: das erste Element liegt hinten, das letzte vorne |

## Quelle

Gemeinsame Felder aller Arten:

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `id` | Text | UUID wie oben, eindeutig im Overlay | Kennung, ändert sich nie |
| `kind` | Text | `text`, `image`, `video`, `chat`, `background`, `color_area` | Art der Quelle; `video` umfasst WebM mit Alpha; `chat` und `background` seit Version 6 (P16), `color_area` (Farbfläche) seit Version 7 (P17) |
| `name` | Text | nicht leer | Anzeigename in der Liste «Quellen» |
| `x`, `y` | ganze Zahl | beliebig (auch negativ) | linke obere Ecke der ungedrehten Quelle in Pixeln der Leinwand; negativ = teilweise ausserhalb |
| `width`, `height` | ganze Zahl | ab 1 | Grösse in Pixeln |
| `rotation` | ganze Zahl | 0 bis 3599 | Drehung in Zehntelgrad um die Mitte der Quelle (125 = 12.5 °), Anzeige mit einer Nachkommastelle |
| `flip_horizontal` | true/false | | seit Version 3 (P09b): Inhalt waagrecht gespiegelt (links ↔ rechts); beim Hinzufügen `false` |
| `flip_vertical` | true/false | | seit Version 3 (P09b): Inhalt senkrecht gespiegelt (oben ↔ unten); beim Hinzufügen `false` |
| `visible` | true/false | | eingeblendet |
| `text` / `image` / `video` / `chat` / `background` / `color_area` | Objekt | genau das zur Art passende | Eigenschaften der Art |

Drehrichtung: Ein positiver Winkel dreht im Uhrzeigersinn um die Mitte der Quelle (entschieden 2026-11-02, `docs/01-festlegungen.md`). Das Format speichert nur den Winkel.

Spiegeln (Entscheid 4, P09b, wie OBS): Der Inhalt wird in seinem Kasten um dessen Mitte gespiegelt, und zwar vor der Drehung, also in der Richtung der Quelle selbst (wie ein negativer Massstab in OBS, `libobs/obs-scene.c`, `update_item_transform`). `x`, `y`, `width`, `height` beschreiben weiter den ungedrehten, ungespiegelten Kasten; Breite und Höhe bleiben positiv. Für die Browserquelle (P10) entspricht das CSS `transform: rotate(<Winkel>) scale(-1, 1)` bzw. `scale(1, -1)` um die Mitte. Gilt für alle Arten, auch Text.

### Art `text` (TX-01 bis TX-05)

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `content` | Text | beliebig, auch leer | Inhalt, Zeilenwechsel als `\n` (TX-01) |
| `font_file` | Text | Verweis `media/<SHA-256>.<Endung>` | Schriftdatei (TX-02, E-11) |
| `weight` | ganze Zahl | 100 bis 900 | Gewicht (TX-02) |
| `italic` | true/false | | kursiv (TX-02) |
| `font_size` | ganze Zahl | ab 1 | Schriftgrösse in Pixeln (TX-03) |
| `color` | Text | `#RRGGBBAA`, Hexadezimal | Textfarbe mit Deckkraft, `AA` = `FF` voll deckend (TX-04) |
| `align` | Text | `left`, `center`, `right` | Ausrichtung waagrecht (TX-05) |

### Art `image`

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `file` | Text | Verweis `media/<SHA-256>.<Endung>` | Bilddatei |

EXIF-Ausrichtung (Entscheid 7, P09b): Ein Bild wird so gezeigt, wie seine EXIF-Ausrichtung (Tag 0x0112, Werte 1 bis 8) es verlangt, wie im Browser mit dem Anfangswert `image-orientation: from-image` (https://developer.mozilla.org/en-US/docs/Web/CSS/image-orientation). Gelesen wird sie bei JPEG aus dem APP1-Segment «Exif», bei PNG aus dem Chunk `eXIf` vor dem ersten `IDAT` (EXIF 2.32, https://www.cipa.jp/std/documents/e/DC-X008-Translation-2019-E.pdf, Abschnitt 4.6.4; PNG Third Edition, https://www.w3.org/TR/png-3/#eXIf). Die Datei selbst bleibt unverändert. Die Grösse der Datei (beim Hinzufügen, Zurücksetzen und Seitenverhältnis an den Ecken) ist die angezeigte: Bei den Werten 5 bis 8 sind Breite und Höhe gegenüber den gespeicherten Pixeln vertauscht. Die Ausrichtung kommt vor dem Strecken in den Kasten, dem Spiegeln und der Drehung der Quelle.

### Art `video`

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `file` | Text | Verweis `media/<SHA-256>.<Endung>` | Videodatei, auch WebM (VP9) mit Alpha |
| `loop` | true/false | | am Ende wieder von vorne; beim Hinzufügen `false` (nicht wiederholen) |
| `hold_at_end` | true/false | | seit Version 2 (P09): am Ende das letzte Bild stehen lassen; beim Hinzufügen `false` |
| `volume` | ganze Zahl | 0 bis 100 | seit Version 5 (P12b): Lautstärke des Tons in Prozent; beim Hinzufügen `100` (Antwort 3 des Nutzers, 2026-11-09) |
| `muted` | true/false | | seit Version 5 (P12b): Ton stumm; beim Hinzufügen `false` |

`loop`, `hold_at_end`, `volume` und `muted` gibt es nur bei `video`; bei `image` sind sie unbekannte Felder. Am Ende eines Videos (Entscheid 9, P09): mit `loop` wieder von vorne, sonst mit `hold_at_end` das letzte Bild, sonst wird die Quelle leer (durchsichtig). Mit `loop` hat `hold_at_end` keine Wirkung, der Wert bleibt aber gespeichert (im Editor ist «Am Ende anhalten» dann ausgegraut). Ein Video läuft im Editor ab der Wahl des Overlays (Entscheid 10).

Ton (P12b, `docs/01-festlegungen.md`, Abschnitt «Overlay-Daten»): Den Ton spielt nur der Kern über den Ausgang aus `kern.ini` (`[ton-video]`, `docs/08-kern-schnittstelle.md`, «Einstellungen»), mit `volume` linear als Faktor (`volume` / 100, nach Gehör nicht geprüft) und `muted`. Die Browserquelle und der Editor bleiben immer stumm. K-07 gilt hier nicht: Am Bild ändern die beiden Felder nichts.

### Art `chat` (P16, seit Version 6)

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `platforms` | Text | `twitch`, `youtube`, `both` | welche Chats; beim Hinzufügen `both` |
| `font_file` | Text | Verweis `media/<SHA-256>.<Endung>` | Schrift des Textes der Nachricht; beim Hinzufügen Be Vietnam Pro Regular |
| `name_font_file` | Text | Verweis `media/<SHA-256>.<Endung>` | Schrift des Namens; beim Hinzufügen Be Vietnam Pro SemiBold. Darf derselbe Verweis sein wie `font_file` |
| `font_size` | ganze Zahl | 8 bis 200 | Schriftgrösse in Pixeln; beim Hinzufügen `26` |
| `max_messages` | ganze Zahl | 0 bis 50 | höchstens so viele Nachrichten; `0` = so viele, wie in den Kasten passen; beim Hinzufügen `0` |
| `fade_after_s` | ganze Zahl | 0 bis 3600 | nach so vielen Sekunden weich ausblenden; `0` = nie; beim Hinzufügen `60` |
| `text_color` | Text | `#RRGGBBAA`, Hexadezimal | Farbe des Textes; beim Hinzufügen `#F4F4F5FF` |
| `shadow` | true/false | | feiner Schatten; beim Hinzufügen `true` |
| `platform_icon` | true/false | | Symbol der Plattform vor dem Namen; beim Hinzufügen `true` |
| `newest_at` | Text | `bottom`, `top` | seit Version 7 (P17): wo neue Nachrichten erscheinen. `bottom` = unten, ältere wandern nach oben (wie bis Version 6); `top` = oben, ältere wandern nach unten; beim Hinzufügen `bottom` |

Der Kasten der Quelle bestimmt, wie viel Platz die Nachrichten haben; `max_messages` begrenzt zusätzlich. Die Nachrichten selbst sind Laufdaten und stehen nie in der Overlay-Datei (`docs/08-kern-schnittstelle.md`). Fehlt eine der beiden Schriften unter `media/`, wird das wie bei `text` je Datei gemeldet.

### Art `background` (P16, seit Version 6)

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `saturation` | ganze Zahl | 0 bis 200 | Stärke der Einfärbung in Prozent (`0` = Originalbild); beim Hinzufügen `50` |
| `glow` | ganze Zahl | 0 bis 100 | Stärke des Glows in Prozent; beim Hinzufügen `20` |
| `bar` | true/false | | Farbleiste mit Regler unten über die ganze Breite zeigen; beim Hinzufügen `true` |
| `bar_height` | ganze Zahl | 4 bis 100 | Höhe der Leiste in Pixeln; beim Hinzufügen `12` |

Die Farbe steht nicht in der Quelle: Seit Version 8 (P17b-3, Entscheid des Nutzers 2026-12-03) gibt es nur eine Farbwahl für alle Hintergründe und Farbflächen, eingestellt im Kern (`kern.ini`, Abschnitt `[farbwahl]`, `docs/08-kern-schnittstelle.md`). Bis Version 7 standen hier `hue_mode` (`vote`, `fixed`) und `hue` (0 bis 359); sie werden beim Lesen geprüft und verworfen. Die Bilder des Hintergrunds stehen nicht im Format; Stand und Verlauf der Abstimmung sind Laufdaten. Die Standardwerte von `saturation` und `glow` stammen aus der Vorlage des Lotse-Tools (`--bild-bunt .5`, `--bild-glow .2`).

### Art `color_area` (P17, seit Version 7)

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `shape` | Text | `frame`, `fill` | Rahmen (innen durchsichtig) oder volle Fläche; beim Hinzufügen `frame` |
| `border` | ganze Zahl | 1 bis 500 | Randbreite in Pixeln; nur bei `frame` wirksam, bleibt bei `fill` gespeichert; beim Hinzufügen `12` |
| `radius` | ganze Zahl | 0 bis 2000 | Eckenrundung: Radius der äusseren Ecke in Pixeln, wirksam höchstens die halbe kürzere Seite; beim Hinzufügen `16` |
| `glow` | true/false | | Glow mit Lichtlauf um den Rand; beim Hinzufügen `false` |

Die Farbe steht nicht im Format: Sie kommt immer vom Regler (Plan P17, Abschnitt 5.2). Beim Hinzufügen liegt die Farbfläche zuoberst in der Liste mit dem Kasten 664 × 384 mittig im Overlay (innen 640 × 360 bei Rand 12); ist das Overlay schmaler oder niedriger, bekommt sie die Grösse des Overlays bei Lage 0, 0. Name «Farbfläche».

`chat`, `background` und `color_area` haben keine Datei mit eigener Grösse; die Originalgrösse (Zurücksetzen, Seitenverhältnis an den Ecken) gibt es bei ihnen wie bei `text` nicht.

Bild und Video füllen ihren Kasten gestreckt (Entscheid 6, P09). Neue Bild- und Videoquellen bekommen beim Hinzufügen die Grösse der Datei (Bild: Pixel des Bildes; Video: Grösse des ersten Bildes), Lage (0, 0), Drehung 0. Lässt sich die Grösse nicht lesen, bekommt die Quelle die Grösse des Overlays, und Kern bzw. dss-cli melden das als Warnung. Text wird ab der oberen Kante gesetzt, Zeilen nur an den Zeilenwechseln des Inhalts; was über den Kasten hinausgeht, wird im Editor abgeschnitten (Annahme P09, nicht entschieden).

## Medienliste (`medien.json`)

Seit P10b (E-28). Namen und Ordner der Dateien in `media/`, wie sie das Dock «Medien» zeigt. Ordner sind nur eine Einteilung: Die Dateien bleiben in `media/`, kein Verweis eines Overlays ändert sich. Die Datei gehört dem Kern; massgebend ist der Code in `src/common/medialibrary.h/.cpp` und `src/common/overlaystore.cpp`.

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `format_version` | ganze Zahl | genau `1` | Version des Formats der Medienliste (unabhängig von Overlay-Datei und Liste) |
| `folders` | Liste | 0 oder mehr | alle Ordner, in der Reihenfolge des Anlegens (das Dock sortiert selbst) |
| `files` | Liste | 0 oder mehr | alle Dateien, in der Reihenfolge des Übernehmens |

Ordner:

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `id` | Text, UUID in Kleinbuchstaben | eindeutig | Kennung des Ordners, ändert sich nie |
| `name` | Text | nicht leer (nicht nur Leerzeichen) | Name; gleiche Namen sind erlaubt |
| `parent` | Text (UUID) oder `null` | ein Ordner der Datei, nicht der Ordner selbst und keiner seiner Unterordner | Elternordner, `null` = oberste Ebene. Beliebig tief |
| `expanded` | true/false | | im Dock aufgeklappt |

Datei:

| Feld | Typ | Bereich | Bedeutung |
|---|---|---|---|
| `file` | Text | `media/<SHA-256>.<erlaubte Endung>`, eindeutig | Verweis wie in den Quellen |
| `name` | Text | nicht leer | Name im Dock; beim Übernehmen der ursprüngliche Dateiname (zum Beispiel `logo.png`). Gleiche Namen sind erlaubt |
| `folder` | Text (UUID) oder `null` | ein Ordner der Datei | Ordner, `null` = oberste Ebene |

Regeln:

- Nur der Kern schreibt die Datei, atomar (`QSaveFile`), bei jeder Änderung: Datei übernommen, umbenannt, verschoben, gelöscht; Ordner angelegt, umbenannt, verschoben, gelöscht, auf- oder zugeklappt. `dss-cli` ändert sie nur über den laufenden Kern.
- **Gleiche Datei nochmals:** Gleicher Inhalt ergibt dieselbe Datei in `media/` (SHA-256). Hat sie schon einen Eintrag, bleiben Name und Ordner; der Kern meldet es als Hinweis («logo.png ist schon in der Medienliste (als «Logo»), Name und Ordner bleiben.»).
- **Dateien ohne Eintrag** (zum Beispiel vor P10b übernommen oder mit `dss-cli` bei angehaltenem Kern) bekommen einen Ersatznamen aus Art und Datum: «Bild vom 2026-11-02», «Video vom …», «Schrift vom …», bei gleichen Namen « (2)», « (3)» in der Reihenfolge des Datums. Sie kommen auf die oberste Ebene. Das Datum ist die letzte Änderung der Datei in `media/` (lokale Zeit): Der Kern schreibt die Datei beim Übernehmen und ändert sie danach nie (der Name ist ihr Inhalt), also ist es das Datum der Übernahme. Eine Sicherung mit `cp -a` (wie `scripts/installieren.sh`) behält es. Der Zeitpunkt des Anlegens (birth time) wäre gleich, ist aber nicht auf jedem Dateisystem vorhanden.
- **Einträge zu Dateien, die fehlen,** fallen weg. Wie bei `liste.json` geschieht das beim Laden nur im Speicher; die Datei wird bei der nächsten Änderung geschrieben.
- **Ordner löschen:** Dateien und Unterordner darin kommen eine Ebene höher (in den Elternordner bzw. auf die oberste Ebene). Gewählt, weil es nie eine Datei löscht und dasselbe tut wie die Ordner der Overlay-Liste; nur leere Ordner löschbar wäre umständlicher bei verschachtelten Ordnern.
- **Datei löschen** löscht die Datei in `media/` und ihren Eintrag. Der Kern weist es ab, solange eine Quelle die Datei nutzt (Bild- und Videoquellen über `file`, Textquellen über ihre Schriftdatei) oder eine Overlay-Datei, die sich nicht laden lässt, den Verweis enthält.
- **Ungültige Datei:** wie bei `liste.json`. Beim Laden gemeldet (`medien.json: …`) und nicht überschrieben; die Namen sind dann Ersatznamen (nur im Speicher). Umbenennen, Verschieben und Ordner werden mit einer Meldung abgewiesen, bis die Datei repariert oder entfernt und der Kern neu geladen ist (SIGHUP). Übernehmen geht weiter.
- **Erstes Anlegen bei bestehenden Daten** gilt als Umwandeln (P10a): Fehlt `medien.json` und liegen Dateien in `media/`, meldet `dss-core --format-pruefen` «älteres Format: medien.json (fehlt, N Datei(en) in media/ bekommen Ersatznamen)» (Exit-Code 4), und `scripts/installieren.sh` sichert den Datenordner, bevor `dss-core --umwandeln` die Datei mit den Ersatznamen schreibt. Eine `format_version` über 1 gilt als neueres Format (Exit-Code 5).
- `dss-cli medien-liste` zeigt die Dateien nach Ordner und Name mit Nummer, Ordner, Typ, Grösse, Format (Video), Verweis und «verwendet in».

Beispiel: ein Ordner «Logos» mit dem Unterordner «Alt», darin eine Datei; eine Datei auf der obersten Ebene. Das Beispiel liest ein Test (`tst_medienliste`, Fall `formatDocExample`).

<!-- medien-beispiel-anfang -->
```json
{
    "files": [
        {
            "file": "media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png",
            "folder": "0c6f3d2a-8b1e-4f5a-9d7c-2e4b6a8c0d1f",
            "name": "logo.png"
        },
        {
            "file": "media/09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm",
            "folder": null,
            "name": "Video vom 2026-11-03"
        }
    ],
    "folders": [
        {
            "expanded": true,
            "id": "7a1d9e44-3c2b-4f6e-8a5d-1b9c0e7f2a36",
            "name": "Logos",
            "parent": null
        },
        {
            "expanded": false,
            "id": "0c6f3d2a-8b1e-4f5a-9d7c-2e4b6a8c0d1f",
            "name": "Alt",
            "parent": "7a1d9e44-3c2b-4f6e-8a5d-1b9c0e7f2a36"
        }
    ],
    "format_version": 1
}
```
<!-- medien-beispiel-ende -->

## Aktionen (`aktionen.json`)

Seit P14 (Abschnitt a). Aktionen mit Auslösern und Schritten, Befehle, Zeitnachrichten, Warteschlangen und Benutzergruppen des Chat-Bots, Aufbau wie Streamer.bot (Fassung 24) mit Namen in `snake_case`. Plan und Bedeutung der Felder: `docs/archiv/prompts/P14-chatbot.md`, Abschnitte 2.2 bis 2.8. Massgebend ist der Code in `src/actions/` (`actionmodel.h`, `actionjson.cpp`, Typtabellen `steptypes.cpp` und `triggertypes.cpp`); Testdaten `tests/daten/aktionen/`.

| Feld | Typ | Bedeutung |
|---|---|---|
| `format_version` | ganze Zahl, genau `1` | Version des Formats |
| `enabled` | true/false | Hauptschalter «Chat-Bot aktiv», beim ersten Start aus |
| `queues` | Liste | Warteschlangen (`id`, `name`, `blocking`); «Standard» steht nicht in der Liste |
| `groups` | Liste | Benutzergruppen (`id`, `name`, `users` mit `user_id` = Twitch-Benutzer-ID) |
| `actions` | Liste | Aktionen (`id`, `name`, `group`, `enabled`, `queue`, `exclude_from_history`, `random_action`, `concurrent`, `always_run`, `template_id`, `triggers`, `steps`) |
| `commands` | Liste | Befehle (`id`, `name`, `enabled`, `group`, `commands`, `mode`, `location`, `case_sensitive`, `ignore_bot_account`, `ignore_internal`, `sources`, `global_cooldown_s`, `user_cooldown_s`, `persist_counter`, `persist_user_counter`, `permissions` mit `grant`, `roles`, `groups`, `users`) |
| `timers` | Liste | Zeitnachrichten (`id`, `name`, `enabled`, `repeat`, `interval_s` ab 60, `random`, `random_min_s`, `random_max_s`, `lines`, `only_live`) |

- **Schritte:** gemeinsame Felder `id`, `type`, `enabled`, `weight` (Zahl ab 0, kein Pflichtfeld, Standard 0) und bei `group`, `if`, `if_true`, `if_false` die Liste `steps`. Dazu die Felder des Typs nach der Tabelle in `steptypes.cpp` (Plan 2.4). `if` hat genau die Kinder `if_true` und `if_false` in dieser Reihenfolge; diese stehen nur dort. Verschachtelt höchstens 32 Ebenen. `unsupported` ist immer aus; `script` wird gelesen und geschrieben, nie ausgeführt.
- **Schritte zu Kamera und Licht** (seit P15 f1, Format bleibt 1): `camera_preset` («Kamera-Position») und `light_preset` («Licht-Preset»), je mit dem Pflichtfeld `preset` (Text, Kennung des Presets im Kamera-Dienst, leer = keine gewählt). Kein `wake`, kein `wait` (`docs/03-funktionen-entwurf.md`, «Kameras und Licht»). Ein Preset, das es im Dienst nicht mehr gibt, macht die Datei nicht ungültig; der Schritt meldet den Fehler im Lauf. Testdaten: beide Typen in `tests/daten/aktionen/vollstaendig.json` (neue Typen dort ergänzen, sonst scheitert `tst_aktionsformat::typeTables`).
- **Auslöser:** `id`, `type`, `enabled` und die Filter nach `triggertypes.cpp` (Plan 2.5).
- **Kennungen:** UUID in Kleinbuchstaben ohne Klammern, je Art eindeutig in der ganzen Datei (Aktionen, Schritte, Auslöser, Befehle, Zeitnachrichten, Warteschlangen, Gruppen). `queue` und `template_id` dürfen `null` sein; bei `queue` heisst auch die UUID aus lauter Nullen «Standard» und wird als `null` geschrieben.
- **Unbekannte Felder** sind erlaubt und bleiben auf jeder Ebene erhalten (beim Lesen gesammelt, beim Schreiben wieder ausgegeben). Alle übrigen Felder sind Pflicht; ein fehlendes oder ungültiges Feld macht die Datei ungültig, die Meldung nennt es (zum Beispiel `actions[0].steps[2].text`).
- **Verweise** (Warteschlange, Befehl und Zeitnachricht eines Auslösers, Ziel von `run_action`, Benutzergruppen, Overlay und Elemente, Mediendateien) machen die Datei nicht ungültig. Ein fehlender Verweis ist eine Warnung (`src/actions/actionrefs.h`), ebenso doppelte Befehle unter den aktiven und gespeicherte, aber nicht ausgeführte Werte (`mode` `regex`, Vergleich `regex`).
- Geschrieben wird eingerückt mit Feldern in alphabetischer Reihenfolge. Keine Zugangsdaten und keine Daten von Zuschauern ausser Twitch-Benutzer-IDs in `groups` und `permissions.users`.
- **Platzhalter** in Textfeldern (`src/actions/placeholders.h`): `%name%` setzt ein Argument des Laufs ein, `~name~` eine dauerhafte globale Variable; Namen aus `A`–`Z`, `a`–`z`, Ziffern und `_`, Gross- und Kleinschreibung zählt. Unbekannte bleiben wörtlich stehen, eingesetzte Werte werden nicht nochmals durchsucht.
- **Fehlt `aktionen.json`**, legt der Kern die mitgelieferten Aktionen aus der Vorlage `src/actions/vorlage/aktionen.json` an (P14 f1, Plan 7, Hauptschalter aus) und dazu das Overlay «Chat-Bot», wenn es noch nicht da ist (f2, `src/common/chatbotoverlay.h`): Kennung `d5580000-0000-4000-8000-000000000001`, 1920 × 1080, im Ordner «Chat-Bot» der Liste (ein vorhandener Ordner mit dem Namen wird benutzt), 9 unsichtbare Elemente mit den Kennungen aus `src/actions/actiontemplate.h` (fünf Alerts als Text, Begrüssung und Shoutout je Bild und Name). Die Schrift Be Vietnam Pro Regular und das Platzhalterbild `chatbot-platzhalter.png` (beim Bau gezeichnet) kommen in `media/`. Eine vorhandene `aktionen.json` (auch eine leere oder ungültige), ein vorhandenes Overlay und eine Overlay-Datei mit dieser Kennung (auch eine kaputte) bleiben unberührt.

## Variablen (`variablen.json`)

Seit P14 (Abschnitt a). Dauerhafte Variablen und Zähler der Befehle (Plan P14, Abschnitt 2.9); flüchtige stehen nur im Speicher. Massgebend ist `src/actions/variables.h/.cpp`. **Datenschutz:** Die Datei enthält Daten von Zuschauern; sie liegt nur im Datenordner, nie im Repo, im Protokoll, in Berichten oder Tests (Tests nutzen erfundene Werte).

```
{
  "format_version": 1,
  "global": { "<Name>": <Wert> },
  "users": { "<Twitch-ID>": { "<Name>": <Wert> } },
  "command_counters": { "<UUID des Befehls>": { "counter": <Wert> oder null, "user_counter": { "<Twitch-ID>": <Wert> } } }
}
<Wert> = { "value": Text oder Zahl, "origin": "studio" oder "streamerbot", "changed_at": "2026-11-15T12:00:00.000Z" }
```

- Je Zuschauer über die Twitch-Benutzer-ID, nie über den Namen. Namen der Variablen sind frei; Namen aus Streamer.bot bleiben beim Import unverändert.
- `origin` und `changed_at` (UTC, ISO 8601 mit Millisekunden) je Wert: Jede Änderung im Studio setzt `studio` und den Zeitpunkt; so erkennt ein erneuter Import, was seither geändert wurde.
- Zähler der Befehle sind ganze Zahlen ab 0. Erhöhen einer fehlenden Variable beginnt bei 0; ein Text, der ganz eine Zahl ist, zählt als Zahl.
- Streng gelesen wie `liste.json`: unbekannte oder fehlende Felder machen die Datei ungültig (die Datei gehört nur dem Kern).

## Zuschauer, Zitate, Archiv (`zuschauer.json`, `zitate.json`, `streamerbot-archiv.json`)

Seit P14 (Abschnitt a), gefüllt vom Import aus Streamer.bot (Plan P14, Abschnitte 2.10 und 9). Massgebend ist `src/actions/viewerdata.h/.cpp`. Datenschutz wie bei `variablen.json`. Die Felder aus Streamer.bot stehen erst nach der Prüfung der Struktur (Abschnitt z0) fest; Pflicht sind darum nur die hier genannten, alle weiteren bleiben unverändert erhalten.

| Datei | Inhalt |
|---|---|
| `zuschauer.json` | `{"format_version": 1, "viewers": {"<Twitch-ID>": {"login": …, "display_name": …, weitere Felder}}}`; `login` nicht leer. Im Betrieb nachgeführt (nur Login und Anzeigename) |
| `zitate.json` | `{"format_version": 1, "quotes": [{…}, …]}`, jedes Zitat ein Objekt mit den Feldern aus `quotes.dat` |
| `streamerbot-archiv.json` | `{"format_version": 1, "files": {"<Datei>": {"<Sammlung>": <JSON>}}}`, unverändert, nicht sichtbar |

**Prüfen beim Installieren:** `dss-core --format-pruefen` liest alle fünf Dateien des Chat-Bots streng (`aktionen.json`, `variablen.json` und die drei oben). Eine ungültige Datei meldet es als «nicht lesbar, bleibt unverändert», eine `format_version` über 1 als neueres Format (Exit-Code 5). Ein älteres Format gibt es noch nicht.

## Kamera-Dienst

Seit P15. Die Dateien des Kamera-Dienstes liegen **auf dem Streaming-PC**, nicht im Datenordner des Studios; nur der Dienst schreibt sie, das Studio ändert sie über die Schnittstelle (`docs/09-kamera-dienst.md`, «Dateien im Datenordner»). Massgebend ist der Code in `kamera-dienst/dss_camera/` (`controls.py`, `motion.py`, `presets.py`, `lights.py`, `export.py`); Orte und Installation: `kamera-dienst/LIESMICH.md`.

```
~/.local/share/dss-kamera/     ($XDG_DATA_HOME/dss-kamera/)
├── kameras.json               je Kamera Anzeigename (name), gemerkte Bildwerte (controls), Einstellungen zum Bewegen (motion)
├── kamera-presets.json        Kamera-Presets (presets): id, name, camera, pan, tilt, zoom, wahlweise controls
├── licht.json                 Lampen (lights): id, name, host
└── licht-presets.json         Licht-Presets (presets): id, name, je Lampe on, brightness, temperature oder null
~/.config/dss-kamera/dienst.ini            Lauschadressen, erlaubte Adressen, Port (nur von Hand)
~/.local/share/dss-kamera-sicherungen/<JJJJ-MM-TT_hh-mm-ss>/   Sicherung vor jeder Aktualisierung (programm/, daten/)
```

- Alle vier Dateien mit `format_version` 1, atomar geschrieben (temporäre Datei, dann `os.replace`). Eine ungültige Datei wird gemeldet und nie überschrieben; Änderungen an ihrem Teil weist der Dienst mit `409 file_error` ab.
- Kennungen von Presets und Lampen aus dem Namen (klein, Umlaute als ae/oe/ue, übrige Zeichen als «-», bei gleichem Namen eine Zahl), sie bleiben beim Umbenennen. `all` ist nie die Kennung einer Lampe.
- Pan und Tilt in Presets in Grad, Zoom im Wert des Geräts; `null` bei einer Achse heisst «fehlt an der Kamera». Farbtemperatur in Mired (143 bis 344), Helligkeit 3 bis 100.
- Die KI-Verfolgung der Tiny 2 (`obsbot_ai`) wird weder gemerkt noch in Presets gespeichert (P15 e1b).
- `GET export` liefert alle Dateien als ein JSON (Sicherung); ihr Aufbau ist keine zugesicherte Schnittstelle, das Studio liest ihn nicht.
- Keine Zugangsdaten, keine Seriennummern im Repo (Testdaten erfunden).

## Versionen

| Version | seit | Unterschied |
|---|---|---|
| 1 | P04 | `video.loop` kam in P05 ohne neue Version dazu (auf dem Studio-PC gab es noch keine Overlay-Dateien, geprüft 2026-11-02, Bericht P05) |
| 2 | P09 | neues Pflichtfeld `video.hold_at_end`. Neue Version, weil es auf dem Studio-PC eine echte Overlay-Datei mit `format_version` 1 gibt (geprüft 2026-11-03, Bericht P09) |
| 3 | P09b | neue Pflichtfelder `flip_horizontal` und `flip_vertical` je Quelle. Neue Version, weil es auf dem Studio-PC eine echte Overlay-Datei mit `format_version` 2 gibt (geprüft 2026-11-03, Bericht P09b) |
| 4 | P10 | neues Pflichtfeld `output` (Ausgabe ein/aus, E-24). Neue Version, weil es im Einsatz eine echte Overlay-Datei gibt (Installation des Nutzers 2026-11-03, P10a); `scripts/installieren.sh` wandelt sie beim nächsten Installieren um (mit Sicherung). Begründung des Orts im Bericht P10 |
| 5 | P12b | neue Pflichtfelder `video.volume` und `video.muted` (Ton der Videos, E-20). Neue Version aus demselben Grund wie 4: Im Einsatz gibt es Dateien in Version 4; `scripts/installieren.sh` wandelt sie beim nächsten Installieren um (`dss-core --umwandeln`, mit Sicherung). Testdaten `tests/daten/formate/` (Fall «format-fuenf») |
| 6 | P16 | neue Arten `chat` und `background`. Neue Version, weil ein Programm mit Version 5 eine Datei mit einer unbekannten Art als ungültig verwerfen würde; mit Version 6 meldet es «neueres Format» (`dss-core --format-pruefen`, Exit-Code 5). Für `text`, `image`, `video` ändert sich nichts; `dss-core --umwandeln` hebt bei Version 5 nur die Nummer. Testdaten `tests/daten/formate/` (Fall «format-sechs») |
| 7 | P17 | neues Pflichtfeld `chat.newest_at` und neue Art `color_area`. Neue Version, weil ein Programm mit Version 6 eine Datei mit unbekannter Art oder unbekanntem Feld als ungültig verwerfen würde; mit Version 7 meldet es «neueres Format» (`dss-core --format-pruefen`, Exit-Code 5). Für `text`, `image`, `video`, `background` ändert sich nichts; `dss-core --umwandeln` setzt bei Version 6 `newest_at` auf `bottom` (wie bisher) und hebt die Nummer. Testdaten `tests/daten/formate/` (Fall «format-sieben») |
| 8 | P17b-3 | `background.hue_mode` und `background.hue` entfallen (eine Farbwahl für alles, Entscheid des Nutzers 2026-12-03). Neue Version, weil ein Programm mit Version 7 die Datei ohne diese Pflichtfelder als ungültig verwerfen würde; mit Version 8 meldet es «neueres Format» (`dss-core --format-pruefen`, Exit-Code 5). `dss-core --umwandeln` entfernt bei Version 6 und 7 die beiden Felder (auch `hue_mode` `fixed`, ohne Fehler) und hebt die Nummer; für die übrigen Arten ändert sich nichts. Testdaten `tests/daten/formate/` (Fall «format-sechs» mit `hue_mode` `fixed`) |

Eine Datei mit Version 1 wird gelesen wie bisher, `hold_at_end` ist dann `false`; in Version 1 ist `hold_at_end` ein unbekanntes Feld, ab Version 2 Pflicht. In Version 1 und 2 sind `flip_horizontal` und `flip_vertical` unbekannte Felder, die Quellen sind dann nicht gespiegelt; ab Version 3 sind sie Pflicht. In Version 1 bis 3 ist `output` ein unbekanntes Feld, die Ausgabe ist dann ein; ab Version 4 ist es Pflicht. In Version 1 bis 4 sind `volume` und `muted` unbekannte Felder, Videos haben dann 100 % und sind nicht stumm; ab Version 5 sind sie Pflicht. In Version 1 bis 5 sind die Arten `chat` und `background` unbekannt (die Datei ist ungültig). In Version 6 ist `chat.newest_at` ein unbekanntes Feld, neue Nachrichten erscheinen dann unten (`bottom`); ab Version 7 ist es Pflicht. In Version 1 bis 6 ist die Art `color_area` unbekannt (die Datei ist ungültig). In Version 6 und 7 sind `background.hue_mode` (`vote` oder `fixed`) und `background.hue` (ganze Zahl) Pflicht, werden geprüft und verworfen; ab Version 8 sind sie unbekannte Felder. Beim nächsten Speichern wird die Datei als Version 8 geschrieben. Seit P10a wandelt `scripts/installieren.sh` beim Installieren alle Dateien in älterem Format um (`dss-core --umwandeln`, nach einer Sicherung des ganzen Datenordners); eine Datei in neuerem Format, als die neue Version lesen kann, bricht die Installation ab (`dss-core --format-pruefen`, Exit-Code 5).

## Regeln beim Lesen

- Alle Felder sind Pflicht. Ein fehlendes, ein unbekanntes oder ein ungültiges Feld macht die Datei ungültig; die Meldung nennt das Feld (zum Beispiel `sources[2].text.weight`). Nichts wird still korrigiert.
- Zahlen müssen ganze Zahlen sein (`12.5` ist ungültig).
- Eine ungültige Datei wird beim Start gemeldet (mit Dateiname), übersprungen und nicht überschrieben. Die übrigen Overlays werden geladen.
- Der Dateiname muss `<id>.json` sein, die Adresse muss unter den geladenen Overlays eindeutig sein; sonst ist die Datei ungültig.
- Fehlt eine Datei unter `media/`, auf die eine Quelle verweist, wird das pro Quelle gemeldet; das Overlay wird trotzdem geladen.
- Die Reihenfolge der Felder in der Datei ist ohne Bedeutung (das Programm schreibt sie alphabetisch).

## Adresse

Die Adresse wird beim Anlegen aus dem Namen gebildet:

1. Kleinbuchstaben.
2. `ä` → `ae`, `ö` → `oe`, `ü` → `ue` (auch wenn der Umlaut als Buchstabe mit Akzentzeichen eingegeben ist).
3. `ß` → `ss`, `æ` → `ae`, `ø` → `oe`, `ł` → `l`, gross wie klein (diese Buchstaben haben keine Unicode-Zerlegung; entschieden nach P04, umgesetzt in P05).
4. Andere Akzente fallen weg (`é` → `e`, `ñ` → `n`): Zerlegung nach Unicode NFD, Akzentzeichen (Kategorie Mn) werden entfernt.
5. Jedes andere Zeichen ausser `a-z` und `0-9` wird `-`; mehrere `-` hintereinander werden eines; `-` am Anfang und am Ende fällt weg.
6. Leeres Ergebnis → `overlay`.
7. Ist die Adresse vergeben, wird `-2`, `-3` usw. angehängt.

Beispiele: «Überblick Start» → `ueberblick-start`, «Café Crème» → `cafe-creme`, «Chat & Alerts #2!» → `chat-alerts-2`, «Straße» → `strasse`, «Grüße aus Køge» → `gruesse-aus-koege`, «!!!» → `overlay`, zweites «Überblick Start» → `ueberblick-start-2`.

Beim Umbenennen bleibt die Adresse gleich, ausser der Aufrufer verlangt ausdrücklich eine neue (dann nach denselben Regeln, die eigene alte Adresse gilt dabei nicht als vergeben). Beim Kopieren heisst die Kopie «<Name> Kopie» und bekommt eine eigene Adresse und einen eigenen Token.

## Vollständiges Beispiel

Overlay «Überblick Start» mit je einer Quelle `background` (hinten), `image`, `video`, `text`, `chat` und `color_area` (vorne). Die Chat-Quelle nutzt im Beispiel für Text und Name dieselbe Schrift wie die Textquelle (im Einsatz Be Vietnam Pro Regular und SemiBold) und zeigt neue Nachrichten oben; die Farbfläche hat die Werte und den Kasten wie beim Hinzufügen. Die Prüfsummen in den Verweisen sind die der Testdateien `bild1.png`, `alpha.webm` (beide aus `prototypes/messung/media_erzeugen.sh`) und `DejaVuSans.ttf` (Paket `fonts-dejavu-core`) im Arbeitsordner des Studio-PCs. `media_erzeugen.sh` erzeugt `alpha.webm` nicht jedes Mal mit demselben Inhalt; der Test legt deshalb die Testdateien unter genau den Namen aus dem Beispiel ab und hängt nicht von den Prüfsummen ab (Punkt 33, P07).

<!-- beispiel-anfang -->
```json
{
    "format_version": 8,
    "id": "db7f47a9-dee3-4de5-b056-40b5b3507607",
    "name": "Überblick Start",
    "address": "ueberblick-start",
    "width": 1920,
    "height": 1080,
    "output": true,
    "sources": [
        {
            "id": "5b0e6f3c-2d8a-4c71-9e4b-a1f07c3d2e95",
            "kind": "background",
            "name": "Hintergrund",
            "x": 0,
            "y": 0,
            "width": 1920,
            "height": 1080,
            "rotation": 0,
            "flip_horizontal": false,
            "flip_vertical": false,
            "visible": true,
            "background": {
                "saturation": 50,
                "glow": 20,
                "bar": true,
                "bar_height": 12
            }
        },
        {
            "id": "e7992e97-e48e-42dc-a15b-0438e7c19f50",
            "kind": "image",
            "name": "bild1.png",
            "x": -100,
            "y": 200,
            "width": 640,
            "height": 360,
            "rotation": 125,
            "flip_horizontal": true,
            "flip_vertical": false,
            "visible": true,
            "image": {
                "file": "media/3bb2f4e86362dd6d44bfa852d36109788d1854c38cded41ce74f3758cecb099e.png"
            }
        },
        {
            "id": "b814d820-5d53-42a8-9683-ef3419cf4d7e",
            "kind": "video",
            "name": "alpha.webm",
            "x": 1300,
            "y": 100,
            "width": 512,
            "height": 512,
            "rotation": 0,
            "flip_horizontal": false,
            "flip_vertical": false,
            "visible": false,
            "video": {
                "file": "media/09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm",
                "loop": false,
                "hold_at_end": true,
                "volume": 80,
                "muted": false
            }
        },
        {
            "id": "24b4efb3-8bde-45fe-af64-75f947cbdb95",
            "kind": "text",
            "name": "Text: Willkommen",
            "x": 400,
            "y": 900,
            "width": 800,
            "height": 140,
            "rotation": 0,
            "flip_horizontal": false,
            "flip_vertical": false,
            "visible": true,
            "text": {
                "content": "Willkommen\nZweite Zeile",
                "font_file": "media/57f73e11f51999432bf7ab22ce55b6f945d5eca1bf824404cfa9ec2e3718c84e.ttf",
                "weight": 700,
                "italic": false,
                "font_size": 56,
                "color": "#FFFFFFFF",
                "align": "center"
            }
        },
        {
            "id": "c3a19d52-7e04-4b6f-8a2d-f95e1b07c468",
            "kind": "chat",
            "name": "Chat",
            "x": 1400,
            "y": 440,
            "width": 520,
            "height": 640,
            "rotation": 0,
            "flip_horizontal": false,
            "flip_vertical": false,
            "visible": true,
            "chat": {
                "platforms": "both",
                "font_file": "media/57f73e11f51999432bf7ab22ce55b6f945d5eca1bf824404cfa9ec2e3718c84e.ttf",
                "name_font_file": "media/57f73e11f51999432bf7ab22ce55b6f945d5eca1bf824404cfa9ec2e3718c84e.ttf",
                "font_size": 26,
                "max_messages": 0,
                "fade_after_s": 60,
                "text_color": "#F4F4F5FF",
                "shadow": true,
                "platform_icon": true,
                "newest_at": "top"
            }
        },
        {
            "id": "8f2b6c19-4d73-4e5a-b1c8-62e0d9a47f31",
            "kind": "color_area",
            "name": "Farbfläche",
            "x": 628,
            "y": 348,
            "width": 664,
            "height": 384,
            "rotation": 0,
            "flip_horizontal": false,
            "flip_vertical": false,
            "visible": true,
            "color_area": {
                "shape": "frame",
                "border": 12,
                "radius": 16,
                "glow": false
            }
        }
    ]
}
```
<!-- beispiel-ende -->

Dazu passend in `tokens.json` (Token hier nur als Platzhalter):

```json
{
    "format_version": 1,
    "tokens": {
        "db7f47a9-dee3-4de5-b056-40b5b3507607": "<43 Zeichen Base64url>"
    }
}
```
