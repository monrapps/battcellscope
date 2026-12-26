// Temas do painel e do ícone.
#pragma once
#include <cstdint>

// Escolha gravada nas preferências: os valores não podem mudar.
enum class ThemeChoice { System = 0, Light = 1, Dark = 2, Terminal = 3 };

struct Theme {
    bool terminal;  // aparência de terminal: dígitos de sete segmentos, letra monoespaçada, brilho e cursor
    uint32_t background, card, border, track;
    uint32_t text, strong, section, muted;       // strong: valores em destaque
    uint32_t accent;                             // gráfico, barra de carga e realces
    uint32_t charging, warning, critical;
    uint32_t programs, chip, other;              // partes da barra de consumo
};

inline constexpr Theme kTerminalTheme{
    true, 0x000000, 0x0A0A0A, 0x1A3A1A, 0x1A3A1A, 0xB0FFB0, 0x00FF41, 0x00CC33, 0x4A7A4A,
    0x00FF41, 0x00CCFF, 0xFFAA00, 0xFF3333, 0x00FF41, 0x00992B, 0x2F5F2F};
inline constexpr Theme kDarkTheme{
    false, 0x202020, 0x2D2D2D, 0x3A3A3A, 0x3A3A3A, 0xE6E6E6, 0xFFFFFF, 0xFFFFFF, 0xA6A6A6,
    0x4C9FF0, 0x4CC764, 0xFBB315, 0xFF7A70, 0x4C9FF0, 0x3070B8, 0x8C8C8C};
inline constexpr Theme kLightTheme{
    false, 0xFAFAFA, 0xFFFFFF, 0xE2E2E2, 0xE2E2E2, 0x2B2B2B, 0x111111, 0x111111, 0x616161,
    0x1F6FD0, 0x0B7A1E, 0x8F5600, 0xC42B1C, 0x1F6FD0, 0x5592DB, 0x6B6B6B};

inline const Theme& themeFor(ThemeChoice choice, bool systemIsLight) {
    switch (choice) {
        case ThemeChoice::Light: return kLightTheme;
        case ThemeChoice::Dark: return kDarkTheme;
        case ThemeChoice::Terminal: return kTerminalTheme;
        default: return systemIsLight ? kLightTheme : kDarkTheme;
    }
}

// O ícone fica sobre a barra de tarefas, que tem o próprio modo claro ou escuro.
struct IconColors { uint32_t normal, charging, warning, critical, unknown; };

inline constexpr IconColors iconColors(const Theme& theme, bool taskbarIsLight) {
    if (theme.terminal)
        return taskbarIsLight ? IconColors{0x007A1F, 0x006A99, 0xA86400, 0xC00000, 0x4A7A4A}
                              : IconColors{0x00FF41, 0x00CCFF, 0xFFAA00, 0xFF3333, 0x4A7A4A};
    return taskbarIsLight ? IconColors{0x1B1B1B, 0x0B7A1E, 0xA05F00, 0xC42B1C, 0x767676}
                          : IconColors{0xFFFFFF, 0x5FE07A, 0xFFC040, 0xFF7A70, 0x9A9A9A};
}

// Tensões sob carga em que a célula está perto do fim e no fim da faixa útil.
inline constexpr double kCellLowVolts = 3.50;
inline constexpr double kCellCriticalVolts = 3.30;
