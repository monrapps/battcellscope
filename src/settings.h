// Preferências em HKCU\Software\BattCellScope e leituras de preferências do Windows.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "theme.h"

namespace settings {

int seriesOverride();  // 0 = automático
void setSeriesOverride(int series);

ThemeChoice themeChoice();
void setThemeChoice(ThemeChoice choice);

// Ícones da bandeja: um bit por Metric.
uint32_t trayMetrics();
void setTrayMetrics(uint32_t mask);

// Tensão nominal já recuperada para esta bateria, para não reaprender a cada início.
std::optional<int> nominalMv(const std::wstring& batteryKey);
void setNominalMv(const std::wstring& batteryKey, int mv);

bool taskbarIsLight();
bool appsAreLight();

}  // namespace settings
