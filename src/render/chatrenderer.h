#pragma once

#include "overlay.h"

class QPainter;

// Zeichner der Art «chat» im Editor (P16). Gerüst aus G2: zeichnet noch nichts, die Quelle bleibt
// durchsichtig, bis Spur A sie zeichnet (gleiches Bild wie web/chat.js, K-07). SourceRenderer ruft
// paint mit dem Maler in der Ecke des ungedrehten Kastens der Quelle (Breite × Höhe der Quelle).
class ChatRenderer
{
public:
    void paint(QPainter *painter, const dss::Source &source) const;
};
