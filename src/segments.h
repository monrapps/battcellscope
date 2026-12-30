// Dígitos de sete segmentos, compartilhados pelo ícone da bandeja e pelo painel.
#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

struct RectF { float x, y, w, h; };

// Retângulos de um texto com dígitos, '.', ':', '-' e 'h'. A origem é o canto superior
// esquerdo; `digitW` e `digitH` são as medidas de um dígito e `stroke` a espessura.
std::vector<RectF> segmentRects(std::string_view text, float digitW, float digitH, float stroke, float gap);
float segmentTextWidth(std::string_view text, float digitW, float stroke, float gap);

struct IconColors {
    uint32_t digits = 0, bar = 0;
    std::optional<uint32_t> plate;  // fundo com cantos arredondados; sem ele o ícone é transparente
    bool operator==(const IconColors&) const = default;
};

// Ícone size x size em BGRA com alfa direto, de cima para baixo: o valor em
// destaque e, embaixo, uma barra com o nível de carga (0..1).
std::vector<uint32_t> renderIcon(int size, std::string_view text, double level, const IconColors& colors);
