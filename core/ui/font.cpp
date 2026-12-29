#include "font.h"

const Font &font_get(int weight, int size)
{
    for (unsigned i = 0; i < kFontCount; ++i) {
        if (kFonts[i].weight == weight && kFonts[i].size == size) return kFonts[i];
    }
    return kFonts[0];
}

const Glyph &font_glyph(const Font &font, uint32_t codepoint)
{
    int low = 0, high = font.count - 1;
    while (low <= high) {
        const int mid = (low + high) / 2;
        if (font.glyphs[mid].codepoint == codepoint) return font.glyphs[mid];
        if (font.glyphs[mid].codepoint < codepoint) low = mid + 1;
        else high = mid - 1;
    }
    return codepoint == '?' ? font.glyphs[0] : font_glyph(font, '?');
}

uint32_t utf8_next(const char *&text)
{
    const auto *p = reinterpret_cast<const unsigned char *>(text);
    if (*p == 0) return 0;
    uint32_t value = *p;
    int extra = 0;
    if (*p >= 0xF0 && *p < 0xF8) { value = *p & 0x07; extra = 3; }
    else if (*p >= 0xE0 && *p < 0xF0) { value = *p & 0x0F; extra = 2; }
    else if (*p >= 0xC0 && *p < 0xE0) { value = *p & 0x1F; extra = 1; }
    else if (*p >= 0x80) { value = '?'; }
    ++p;
    for (int i = 0; i < extra; ++i) {
        if ((*p & 0xC0) != 0x80) { value = '?'; break; }
        value = (value << 6) | (*p & 0x3F);
        ++p;
    }
    text = reinterpret_cast<const char *>(p);
    return value;
}

int text_width(const Font &font, const char *text)
{
    int total16 = 0;
    while (const uint32_t cp = utf8_next(text)) total16 += font_glyph(font, cp).advance16;
    return (total16 + 8) / 16;
}
