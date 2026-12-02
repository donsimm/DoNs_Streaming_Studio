#!/bin/sh
# Erzeugt die Testbilder der Hintergrund-Quelle (P16 B2, Plan Abschnitt 5.1): eigene kleine Bilder
# statt der Vorlage aus dem Lotse-Tool (die kommt nie ins Repo), eingefroren im Repo (Regel 7).
#
#   bild.jpg               64 x 36, JPEG, vier senkrechte Bänder: rot, grün, blau, weiss (je 16 px)
#   maske-wellen.png       64 x 36, PNG RGBA, weiss, waagrechte Bänder mit Alpha 0, 128, 255 (je 12 px)
#   maske-glow.png         32 x 18, PNG RGBA (halbe Grösse wie in der Vorlage), weiss, links Alpha 0,
#                          rechts Alpha 255 (je 16 px)
#   maske-ohne-alpha.png   64 x 36, PNG RGB ohne Alpha (ungültige Maske)
#
# Aufruf: sh tests/daten/hintergrund/erzeugen.sh   (schreibt in den Ordner dieses Skripts)
# Quellen: https://ffmpeg.org/ffmpeg-filters.html (color, drawbox mit replace, format)
#          https://ffmpeg.org/ffmpeg-formats.html (image2)
set -e
DIR=$(cd "$(dirname "$0")" && pwd)
FF="ffmpeg -loglevel error -y -nostdin"

$FF -f lavfi -i "color=c=black:s=64x36:d=1" -frames:v 1 \
    -vf "format=rgb24,drawbox=x=0:y=0:w=16:h=36:color=0xFF0000:t=fill,drawbox=x=16:y=0:w=16:h=36:color=0x00FF00:t=fill,drawbox=x=32:y=0:w=16:h=36:color=0x0000FF:t=fill,drawbox=x=48:y=0:w=16:h=36:color=0xFFFFFF:t=fill" \
    -q:v 2 -bitexact "$DIR/bild.jpg"

$FF -f lavfi -i "color=c=white@0.0:s=64x36:d=1" -frames:v 1 \
    -vf "format=rgba,drawbox=x=0:y=0:w=64:h=12:color=white@0.0:t=fill:replace=1,drawbox=x=0:y=12:w=64:h=12:color=white@0.502:t=fill:replace=1,drawbox=x=0:y=24:w=64:h=12:color=white@1.0:t=fill:replace=1" \
    -bitexact "$DIR/maske-wellen.png"

$FF -f lavfi -i "color=c=white@0.0:s=32x18:d=1" -frames:v 1 \
    -vf "format=rgba,drawbox=x=0:y=0:w=16:h=18:color=white@0.0:t=fill:replace=1,drawbox=x=16:y=0:w=16:h=18:color=white@1.0:t=fill:replace=1" \
    -bitexact "$DIR/maske-glow.png"

$FF -f lavfi -i "color=c=white:s=64x36:d=1" -frames:v 1 -vf "format=rgb24" -bitexact \
    "$DIR/maske-ohne-alpha.png"
