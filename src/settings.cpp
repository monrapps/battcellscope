#include "settings.h"

#include <windows.h>

#include "cells.h"
#include "metrics.h"

namespace {

constexpr wchar_t kKey[] = L"Software\\BattCellScope";
constexpr wchar_t kThemeKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

std::optional<DWORD> readDword(const wchar_t* key, const wchar_t* name) {
    DWORD value = 0, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size)) return std::nullopt;
    return value;
}

std::wstring readString(const wchar_t* key, const wchar_t* name) {
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, nullptr, &size)) return {};
    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, value.data(), &size)) return {};
    value.resize(wcslen(value.c_str()));
    return value;
}

void writeDword(const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &value, sizeof value);
}

void writeString(const wchar_t* key, const wchar_t* name, const std::wstring& value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, value.c_str(),
                    static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

}  // namespace

namespace settings {

int seriesOverride() {
    const DWORD n = readDword(kKey, L"SeriesOverride").value_or(0);
    return n <= static_cast<DWORD>(kMaxSeries) ? static_cast<int>(n) : 0;
}

void setSeriesOverride(int series) { writeDword(L"SeriesOverride", static_cast<DWORD>(series)); }

ThemeChoice themeChoice() {
    const DWORD v = readDword(kKey, L"Theme").value_or(0);
    return v <= static_cast<DWORD>(ThemeChoice::Terminal) ? static_cast<ThemeChoice>(v) : ThemeChoice::System;
}

void setThemeChoice(ThemeChoice choice) { writeDword(L"Theme", static_cast<DWORD>(choice)); }

uint32_t trayMetrics() { return validMetrics(readDword(kKey, L"TrayMetrics").value_or(0)); }

void setTrayMetrics(uint32_t mask) { writeDword(L"TrayMetrics", mask); }

std::optional<int> nominalMv(const std::wstring& batteryKey) {
    if (readString(kKey, L"NominalBattery") != batteryKey) return std::nullopt;
    const auto mv = readDword(kKey, L"NominalMv");
    if (!mv || *mv > 30000 || !seriesFromNominal(static_cast<int>(*mv))) return std::nullopt;
    return static_cast<int>(*mv);
}

void setNominalMv(const std::wstring& batteryKey, int mv) {
    writeDword(L"NominalMv", static_cast<DWORD>(mv));
    writeString(kKey, L"NominalBattery", batteryKey);
}

bool taskbarIsLight() { return readDword(kThemeKey, L"SystemUsesLightTheme").value_or(0) != 0; }
bool appsAreLight() { return readDword(kThemeKey, L"AppsUseLightTheme").value_or(1) != 0; }

}  // namespace settings
