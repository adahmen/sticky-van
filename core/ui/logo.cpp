#include "logo.h"

#include <cmath>

namespace {

struct Draw {
    Canvas &canvas;
    float x, y, scale;

    Path at() const { return Path(x, y, scale); }
    void fill(const Path &p, Gray color) const { canvas.polygon(p.points, color); }
    void rounded(float left, float top, float w, float h, float r, Gray color) const
    {
        Path p = at();
        p.to(left + r, top).to(left + w - r, top).quad(left + w, top, left + w, top + r)
            .to(left + w, top + h - r).quad(left + w, top + h, left + w - r, top + h)
            .to(left + r, top + h).quad(left, top + h, left, top + h - r)
            .to(left, top + r).quad(left, top, left + r, top);
        fill(p, color);
    }
    void circle(float cx, float cy, float r, Gray color) const
    {
        constexpr int kCorners = 48;
        Path p = at();
        for (int i = 0; i < kCorners; ++i) {
            const float angle = i * 6.2831853f / kCorners;
            p.to(cx + r * std::cos(angle), cy + r * std::sin(angle));
        }
        fill(p, color);
    }
};

}  // namespace

void draw_logo(Canvas &canvas, int x, int y, int width, bool large)
{
    const Draw d{canvas, static_cast<float>(x), static_cast<float>(y), width / 122.0f};
    if (large) d.rounded(51, 56, 18, 3, 1, kBlack);
    d.rounded(7, 2, 72, 5, 2, kBlack);
    Path body = d.at();
    body.to(4, 15).quad(4, 9, 10, 9).to(79, 9).quad(86, 9, 91, 15).to(102, 31).to(112, 35)
        .quad(119, 38, 119, 45).to(119, 50).quad(119, 54, 115, 54).to(8, 54).quad(4, 54, 4, 50);
    d.fill(body, kBlack);
    Path window = d.at();
    window.to(77, 16).to(80, 16).quad(83, 16, 85, 19).to(93, 31).to(77, 31);
    d.fill(window, kWhite);
    d.rounded(14, 17, 26, 14, 2, kWhite);
    d.rounded(47, 17, 23, 14, 2, kWhite);
    for (float wheel : {28.0f, 97.0f}) d.circle(wheel, 54, 12, kWhite);
    for (float wheel : {28.0f, 97.0f}) d.circle(wheel, 54, 8, kBlack);
}
