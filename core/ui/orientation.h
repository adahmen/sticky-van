// Die eine Abbildung zwischen Hochformat 480x800 und Panel 800x480, für Bild und Touch.
#pragma once

namespace orientation {

constexpr int kWidth = 480, kHeight = 800;
constexpr int kPanelWidth = 800, kPanelHeight = 480;

inline void to_panel(int px, int py, bool flip, int &x, int &y)
{
    x = py;
    y = kPanelHeight - 1 - px;
    if (flip) {
        x = kPanelWidth - 1 - x;
        y = kPanelHeight - 1 - y;
    }
}

inline void to_portrait(int x, int y, bool flip, int &px, int &py)
{
    if (flip) {
        x = kPanelWidth - 1 - x;
        y = kPanelHeight - 1 - y;
    }
    px = kPanelHeight - 1 - y;
    py = x;
}

}  // namespace orientation
