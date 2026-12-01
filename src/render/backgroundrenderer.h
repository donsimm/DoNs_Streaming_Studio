#pragma once

#include "overlay.h"

class QPainter;

// Zeichner der Art «background» im Editor (P16). Gerüst aus G2: zeichnet noch nichts, die Quelle
// bleibt durchsichtig, bis Spur B sie zeichnet (gleiches Bild wie web/hintergrund.js, K-07).
// SourceRenderer ruft paint mit dem Maler in der Ecke des ungedrehten Kastens der Quelle.
class BackgroundRenderer
{
public:
    void paint(QPainter *painter, const dss::Source &source) const;
};
