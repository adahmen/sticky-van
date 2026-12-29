#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "orientation.h"

Path &Path::quad(float cx, float cy, float x, float y)
{
    const Point start = points.back();
    const Point control{ox + cx * scale, oy + cy * scale}, end{ox + x * scale, oy + y * scale};
    constexpr int kSteps = 12;
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps, u = 1 - t;
        points.push_back({u * u * start.x + 2 * u * t * control.x + t * t * end.x,
                          u * u * start.y + 2 * u * t * control.y + t * t * end.y});
    }
    return *this;
}

void Canvas::clear() { std::memset(buffer_, 0xFF, kFrameBytes); }

void Canvas::pixel(int px, int py, Gray color)
{
    if (px < 0 || py < 0 || px >= orientation::kWidth || py >= orientation::kHeight) return;
    int x, y;
    orientation::to_panel(px, py, flip_, x, y);
    uint8_t &cell = buffer_[y * 200 + x / 4];
    const int shift = (3 - (x & 3)) * 2;
    cell = static_cast<uint8_t>((cell & ~(3 << shift)) | (color << shift));
}

Gray Canvas::get(int px, int py) const
{
    int x, y;
    orientation::to_panel(px, py, flip_, x, y);
    return static_cast<Gray>((buffer_[y * 200 + x / 4] >> ((3 - (x & 3)) * 2)) & 3);
}

void Canvas::rect(int x, int y, int w, int h, Gray color)
{
    for (int row = y; row < y + h; ++row) {
        for (int column = x; column < x + w; ++column) pixel(column, row, color);
    }
}

void Canvas::round_rect(int x, int y, int w, int h, int radius, Gray color)
{
    for (int row = 0; row < h; ++row) {
        for (int column = 0; column < w; ++column) {
            const float dx = std::max({radius - (column + 0.5f), (column + 0.5f) - (w - radius), 0.0f});
            const float dy = std::max({radius - (row + 0.5f), (row + 0.5f) - (h - radius), 0.0f});
            if (dx * dx + dy * dy <= static_cast<float>(radius * radius)) {
                pixel(x + column, y + row, color);
            }
        }
    }
}

void Canvas::box(int x, int y, int w, int h, int radius, int border, Gray edge, Gray fill)
{
    round_rect(x, y, w, h, radius, edge);
    round_rect(x + border, y + border, w - 2 * border, h - 2 * border,
               std::max(0, radius - border), fill);
}

void Canvas::polygon(const std::vector<Point> &points, Gray color, float min_y)
{
    if (points.size() < 3) return;
    float low = points[0].y, high = points[0].y;
    for (const Point &p : points) {
        low = std::min(low, p.y);
        high = std::max(high, p.y);
    }
    low = std::max(low, min_y);
    std::vector<float> crossings;
    for (int row = static_cast<int>(std::floor(low)); row < static_cast<int>(std::ceil(high)); ++row) {
        const float y = row + 0.5f;
        if (y < min_y) continue;
        crossings.clear();
        for (size_t i = 0; i < points.size(); ++i) {
            const Point &a = points[i], &b = points[(i + 1) % points.size()];
            if ((a.y <= y) != (b.y <= y)) {
                crossings.push_back(a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y));
            }
        }
        std::sort(crossings.begin(), crossings.end());
        for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
            for (int column = static_cast<int>(std::ceil(crossings[i] - 0.5f));
                 column + 0.5f < crossings[i + 1]; ++column) {
                pixel(column, row, color);
            }
        }
    }
}

void Canvas::line(float x0, float y0, float x1, float y1, float width, Gray color)
{
    const float half = width / 2, dx = x1 - x0, dy = y1 - y0;
    const float length2 = dx * dx + dy * dy;
    for (int row = static_cast<int>(std::min(y0, y1) - half); row <= std::max(y0, y1) + half; ++row) {
        for (int column = static_cast<int>(std::min(x0, x1) - half);
             column <= std::max(x0, x1) + half; ++column) {
            const float px = column + 0.5f, py = row + 0.5f;
            const float t = length2 > 0
                ? std::clamp(((px - x0) * dx + (py - y0) * dy) / length2, 0.0f, 1.0f) : 0.0f;
            const float ex = px - x0 - t * dx, ey = py - y0 - t * dy;
            if (ex * ex + ey * ey <= half * half) pixel(column, row, color);
        }
    }
}

void Canvas::stroke(const std::vector<Point> &points, float width, Gray color, bool closed)
{
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        line(points[i].x, points[i].y, points[i + 1].x, points[i + 1].y, width, color);
    }
    if (closed && points.size() > 2) {
        line(points.back().x, points.back().y, points.front().x, points.front().y, width, color);
    }
}

void Canvas::circle(int cx, int cy, int radius, Gray color)
{
    round_rect(cx - radius, cy - radius, 2 * radius, 2 * radius, radius, color);
}

int Canvas::text(int x, int baseline, const Font &font, const char *value, Gray color)
{
    int pen16 = x * 16;
    while (const uint32_t cp = utf8_next(value)) {
        const Glyph &g = font_glyph(font, cp);
        const int left = (pen16 + 8) / 16 + g.x, top = baseline + g.y;
        for (int i = 0; i < g.width * g.height; ++i) {
            int coverage = (font.bits[g.offset + i / 4] >> (6 - 2 * (i % 4))) & 3;
            if (!antialias) coverage = coverage >= 2 ? 3 : 0;
            if (coverage == 0) continue;
            const int px = left + i % g.width, py = top + i / g.width;
            if (px < 0 || py < 0 || px >= orientation::kWidth || py >= orientation::kHeight) continue;
            const int background = get(px, py);
            const int mixed = background * 3 + (color - background) * coverage;
            pixel(px, py, static_cast<Gray>((mixed + 1) / 3));
        }
        pen16 += g.advance16;
    }
    return (pen16 + 8) / 16 - x;
}
