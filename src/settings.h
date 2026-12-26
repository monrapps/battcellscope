// Preferências em HKCU\Software\battinfo e leituras de preferências do Windows.
#pragma once
#include <optional>
#include <string>

namespace settings {

int seriesOverride();  // 0 = automático
void setSeriesOverride(int series);

// Tensão nominal já recuperada para esta bateria, para não reaprender a cada início.
std::optional<int> nominalMv(const std::wstring& batteryKey);
void setNominalMv(const std::wstring& batteryKey, int mv);

bool startsWithWindows();
void setStartsWithWindows(bool enabled);

bool taskbarIsLight();

}  // namespace settings
