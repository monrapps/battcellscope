// Textos da interface em português e inglês, e formatação de números e durações.
#pragma once
#include <cstdint>
#include <format>
#include <string>

inline constexpr wchar_t kAppName[] = L"BattCellScope";

// Os campos com {} são modelos para phrase(). Um campo novo precisa entrar nos dois idiomas; os
// testes conferem se nenhum ficou vazio.
struct Text {
    const wchar_t *charging, *pluggedIdle, *discharging, *perCell, *pack, *cells;
    const wchar_t *inSeries, *confidence, *setTo, *manually, *high, *medium;
    const wchar_t *low, *none, *charge, *cellVoltage, *packVoltage, *minMax;
    const wchar_t *ago, *now, *flow, *power, *average, *current;
    const wchar_t *rate, *time, *untilFull, *atCurrentRate, *fullAt, *pluggedFor;
    const wchar_t *timeLeft, *emptyAt, *onBatteryFor, *consumption, *measuring, *noMeter;
    const wchar_t *lastMinute, *pluggedIn, *onBattery, *programs, *chip, *other;
    const wchar_t *ended, *kernel, *services, *capacity, *remaining, *full;
    const wchar_t *design, *health, *cycles, *packNominal, *cellNominal, *battery;
    const wchar_t *model, *manufacturer, *chemistry, *serial, *madeOn, *temperature;
    const wchar_t *alertAt, *leadAcid, *unknown, *footer, *reading, *noBattery;
    const wchar_t *needsBattery, *underMinute, *minutes, *hours, *days, *tipCell;
    const wchar_t *tipUnknownCells, *tipPack, *tipLeft, *tipFull, *tipNoBattery, *openPanel;
    const wchar_t *cellsInSeries, *automatic, *automaticCells, *theme, *themeSystem, *themeLight;
    const wchar_t *themeDark, *themeTerminal, *report, *startWithWindows, *startBlocked, *pinIcon;
    const wchar_t *trayShows, *metricCell, *metricCharge, *metricTime, *metricPower;
    const wchar_t *powerPlan, *modeSaver, *modeEfficiency, *modeBalanced, *modeHigh, *modeMax, *modeGame, *modeMixed;
    const wchar_t *sourceCode, *privacy, *exit;
};

const Text& tr();
void setLanguage(bool portuguese, wchar_t decimalSeparator);

template <class... Args>
std::wstring phrase(const wchar_t* pattern, const Args&... args) {
    return std::vformat(pattern, std::make_wformat_args(args...));
}

std::wstring num(double v, int decimals);
std::wstring duration(uint64_t seconds);
