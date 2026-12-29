// Zeichenfläche im Hochformat, schreibt 2 Bit je Pixel in den Panel-Puffer (800x480).
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "font.h"

enum Gray : uint8_t { kBlack = 0, kDarkGray = 1, kLightGray = 2, kWhite = 3 };

constexpr size_t kFrameBytes = 800 / 4 * 480;

struct Point {
    float x, y;
};

// Teilmenge der SVG-Pfadbefehle aus den Mockups.
struct Path {
    std::vector<Point> points;
    float ox, oy, scale;
    Path(float origin_x, float origin_y, float factor = 1) : ox(origin_x), oy(origin_y), scale(factor) {}
    Path &to(float x, float y) { points.push_back({ox + x * scale, oy + y * scale}); return *this; }
    Path &quad(float cx, float cy, float x, float y);
};

class Canvas {
public:
    Canvas(uint8_t *buffer, bool flip) : buffer_(buffer), flip_(flip) {}
    bool antialias = true;

    void clear();
    void pixel(int x, int y, Gray color);
    Gray get(int x, int y) const;
    void rect(int x, int y, int w, int h, Gray color);
    void round_rect(int x, int y, int w, int h, int radius, Gray color);
    // Gefüllter Rahmen wie eine CSS-Box mit Rand.
    void box(int x, int y, int w, int h, int radius, int border, Gray edge, Gray fill);
    // Füllt ein Vieleck, nur unterhalb von min_y.
    void polygon(const std::vector<Point> &points, Gray color, float min_y = -1e9f);
    void stroke(const std::vector<Point> &points, float width, Gray color, bool closed = false);
    void line(float x0, float y0, float x1, float y1, float width, Gray color);
    void circle(int cx, int cy, int radius, Gray color);
    // Gibt die Breite zurück.
    int text(int x, int baseline, const Font &font, const char *value, Gray color);

private:
    uint8_t *buffer_;
    bool flip_;
};
