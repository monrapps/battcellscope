#include "segments.h"

#include <algorithm>
#include <cmath>

namespace {

// Bits: a=0 (topo), b=1, c=2, d=3 (base), e=4, f=5, g=6 (meio).
constexpr uint8_t kDigits[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

uint8_t maskOf(char c) {
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    return c == '-' ? 0x40 : c == 'h' ? 0x74 : 0;
}

bool isNarrow(char c) { return c == '.' || c == ':'; }

}  // namespace

float segmentTextWidth(std::string_view text, float digitW, float stroke, float gap) {
    float w = 0;
    for (char c : text) w += (isNarrow(c) ? stroke : digitW) + gap;
    return text.empty() ? 0 : w - gap;
}

std::vector<RectF> segmentRects(std::string_view text, float digitW, float digitH, float stroke, float gap) {
    std::vector<RectF> out;
    const float mid = std::floor((digitH - stroke) / 2);
    float x = 0;
    for (char c : text) {
        if (isNarrow(c)) {
            if (c == '.') {
                out.push_back({x, digitH - stroke, stroke, stroke});
            } else {
                out.push_back({x, std::floor(digitH * 0.28f), stroke, stroke});
                out.push_back({x, std::floor(digitH * 0.62f), stroke, stroke});
            }
            x += stroke + gap;
            continue;
        }
        const uint8_t m = maskOf(c);
        const float right = x + digitW - stroke;
        // Horizontais ocupam a largura toda; as verticais preenchem só o vão entre
        // elas quando a horizontal vizinha existe, para não sobrepor transparências.
        if (m & 0x01) out.push_back({x, 0, digitW, stroke});
        if (m & 0x40) out.push_back({x, mid, digitW, stroke});
        if (m & 0x08) out.push_back({x, digitH - stroke, digitW, stroke});
        const auto vertical = [&](float vx, bool top) {
            const bool above = m & (top ? 0x01 : 0x40);
            const bool below = m & (top ? 0x40 : 0x08);
            const float y0 = top ? (above ? stroke : 0) : (above ? mid + stroke : mid);
            const float y1 = top ? mid : (below ? digitH - stroke : digitH);
            out.push_back({vx, y0, stroke, y1 - y0});
        };
        if (m & 0x20) vertical(x, true);
        if (m & 0x02) vertical(right, true);
        if (m & 0x10) vertical(x, false);
        if (m & 0x04) vertical(right, false);
        x += digitW + gap;
    }
    return out;
}

std::vector<uint32_t> renderIcon(int size, std::string_view text, double level, const IconColors& colors) {
    std::vector<uint32_t> px(static_cast<size_t>(size) * size, 0);
    const auto fill = [&](int x, int y, int w, int h, uint32_t argb) {
        for (int j = std::max(0, y); j < std::min(size, y + h); ++j)
            for (int i = std::max(0, x); i < std::min(size, x + w); ++i) px[static_cast<size_t>(j) * size + i] = argb;
    };

    uint32_t emptyBar = 0x50000000u | colors.bar;
    int inset = 0;
    if (colors.plate) {
        const double radius = size / 6.0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                // Distância até o canto arredondado mais próximo; fora dos cantos, zero.
                const double dx = std::max({radius - (x + 0.5), x + 0.5 - (size - radius), 0.0});
                const double dy = std::max({radius - (y + 0.5), y + 0.5 - (size - radius), 0.0});
                const double cover = std::clamp(radius + 0.5 - std::hypot(dx, dy), 0.0, 1.0);
                px[static_cast<size_t>(y) * size + x] = static_cast<uint32_t>(std::lround(cover * 255)) << 24 | *colors.plate;
            }
        }
        inset = std::max(1, size / 16);
        // Sobre o fundo a parte vazia da barra é opaca: transparente, mostraria a barra de tarefas.
        emptyBar = 0xFF000000u;
        for (int shift : {0, 8, 16}) {
            const uint32_t over = colors.bar >> shift & 0xFF, under = *colors.plate >> shift & 0xFF;
            emptyBar |= (over * 0x50 + under * (0xFF - 0x50)) / 0xFF << shift;
        }
    }
    const int area = size - 2 * inset;
    const uint32_t solid = 0xFF000000u | colors.digits;

    const int stroke = std::max(1, static_cast<int>(area * 3 / 32.0 + 0.25));
    const int dot = std::max(1, stroke - 1);
    const int gap = 1;
    const int digits = static_cast<int>(std::ranges::count_if(text, [](char c) { return !isNarrow(c); }));
    const int dots = static_cast<int>(text.size()) - digits;
    const int gaps = static_cast<int>(text.size()) - 1;
    const int bar = std::max(1, area / 12);
    const int digitH = area - bar - std::max(1, area / 10);
    // Com poucos dígitos sobra largura, mas eles não podem ficar mais largos que altos.
    const int digitW = std::min((area - dots * dot - gaps * gap) / std::max(1, digits), digitH * 6 / 10);

    int x = inset + (area - digits * digitW - dots * dot - gaps * gap) / 2;
    for (char c : text) {
        if (isNarrow(c)) {
            if (c == '.') {
                fill(x, inset + digitH - stroke, dot, stroke, solid);
            } else {
                fill(x, inset + digitH * 28 / 100, dot, stroke, solid);
                fill(x, inset + digitH * 62 / 100, dot, stroke, solid);
            }
            x += dot + gap;
            continue;
        }
        for (const RectF& r : segmentRects(std::string_view(&c, 1), static_cast<float>(digitW),
                                           static_cast<float>(digitH), static_cast<float>(stroke), 0)) {
            fill(x + static_cast<int>(r.x), inset + static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h), solid);
        }
        x += digitW + gap;
    }

    // Com fundo, a barra recua mais nas pontas, onde os cantos são arredondados.
    const int left = colors.plate ? inset + std::max(1, size / 16) : 0;
    const int width = size - 2 * left, top = size - inset - bar;
    fill(left, top, width, bar, emptyBar);
    fill(left, top, static_cast<int>(std::lround(width * std::clamp(level, 0.0, 1.0))), bar, 0xFF000000u | colors.bar);
    return px;
}
