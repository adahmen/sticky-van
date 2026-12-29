#pragma once

#include <cstdint>

struct Glyph {
    uint32_t codepoint;
    uint16_t advance16;  // Vorschub in 1/16 Pixel
    int16_t x, y;        // linke obere Ecke relativ zur Grundlinie
    uint16_t width, height;
    uint32_t offset;
};

struct Font {
    uint16_t weight, size;
    const Glyph *glyphs;
    uint16_t count;
    const uint8_t *bits;
};

extern const Font kFonts[];
extern const unsigned kFontCount;

const Font &font_get(int weight, int size);
const Glyph &font_glyph(const Font &font, uint32_t codepoint);
// Liest das nächste UTF-8-Zeichen und rückt den Zeiger vor. 0 am Ende.
uint32_t utf8_next(const char *&text);
int text_width(const Font &font, const char *text);
