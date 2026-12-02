#pragma once

#include "overlay.h"

class QPainter;

// Zeichner der Art «color_area» im Editor (P17). Gerüst aus G2: zeichnet noch nichts, die Quelle
// bleibt durchsichtig, bis Spur A sie zeichnet (gleiches Bild wie web/farbflaeche.js, K-07).
// SourceRenderer ruft paint mit dem Maler in der Ecke des ungedrehten Kastens der Quelle.
class ColorAreaRenderer
{
public:
    void paint(QPainter *painter, const dss::Source &source) const;
};
