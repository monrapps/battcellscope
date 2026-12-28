// Preferências em HKCU\Software\BattCellScope e leituras de preferências do Windows.
#pragma once
#include <optional>
#include <string>

#include "theme.h"

namespace settings {

int seriesOverride();  // 0 = automático
void setSeriesOverride(int series);

ThemeChoice themeChoice();
void setThemeChoice(ThemeChoice choice);

// Tensão nominal já recuperada para esta bateria, para não reaprender a cada início.
std::optional<int> nominalMv(const std::wstring& batteryKey);
void setNominalMv(const std::wstring& batteryKey, int mv);

bool taskbarIsLight();
bool appsAreLight();

}  // namespace settings
