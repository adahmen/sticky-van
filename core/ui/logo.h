// Logo nach docs/ui/logo-*.svg, direkt in Zielgröße und rein schwarz-weiß gezeichnet.
#pragma once

#include "canvas.h"

// (x, y): obere linke Ecke, width: Breite in Pixeln (Höhe = width * 64 / 122).
// large: Fassung für den Ausschaltbildschirm, mit dem Strich zwischen den Rädern.
void draw_logo(Canvas &canvas, int x, int y, int width, bool large);
