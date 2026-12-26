// Paleta Matrix (skill matrix-theme) e formatação de números em pt-BR.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>

namespace theme {
inline constexpr uint32_t kBg = 0x000000;
inline constexpr uint32_t kCard = 0x0A0A0A;
inline constexpr uint32_t kBorder = 0x1A3A1A;
inline constexpr uint32_t kText = 0xB0FFB0;
inline constexpr uint32_t kPrimary = 0x00FF41;
inline constexpr uint32_t kSecondary = 0x00CC33;
inline constexpr uint32_t kMuted = 0x4A7A4A;
inline constexpr uint32_t kInfo = 0x00CCFF;
inline constexpr uint32_t kWarning = 0xFFAA00;
inline constexpr uint32_t kNegative = 0xFF3333;

// Partes da barra de consumo, da mais clara para a mais escura.
inline constexpr uint32_t kPrograms = 0x00FF41;
inline constexpr uint32_t kChip = 0x00992B;
inline constexpr uint32_t kOther = 0x2F5F2F;

// Versões escuras para o ícone sobre a barra de tarefas clara.
inline constexpr uint32_t kPrimaryOnLight = 0x007A1F;
inline constexpr uint32_t kInfoOnLight = 0x006A99;
inline constexpr uint32_t kWarningOnLight = 0xA86400;
inline constexpr uint32_t kNegativeOnLight = 0xC00000;
}  // namespace theme

// Tensões sob carga em que a célula está perto do fim e no fim da faixa útil.
inline constexpr double kCellLowVolts = 3.50;
inline constexpr double kCellCriticalVolts = 3.30;

inline std::wstring num(double v, int decimals) {
    std::wstring s = std::format(L"{:.{}f}", std::abs(v), decimals);
    const bool isZero = s.find_first_not_of(L"0.") == std::wstring::npos;
    std::ranges::replace(s, L'.', L',');
    return v < 0 && !isZero ? L"\u2212" + s : s;
}

inline std::wstring duration(uint64_t seconds) {
    const uint64_t minutes = (seconds + 30) / 60;
    if (minutes < 1) return L"< 1 min";
    if (minutes < 60) return std::format(L"{} min", minutes);
    if (minutes < 48 * 60) return std::format(L"{}h {:02}min", minutes / 60, minutes % 60);
    return std::format(L"{} dias", minutes / (24 * 60));
}
