#include "settings.h"

#include <windows.h>

#include "cells.h"

namespace {

constexpr wchar_t kKey[] = L"Software\\battinfo";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"battinfo";
// Onde o Gerenciador de Tarefas anota que o usuário bloqueou o início; o primeiro byte é ímpar.
constexpr wchar_t kApprovedKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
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

bool startupBlocked() {
    BYTE state[64]{};
    DWORD size = sizeof state;
    return !RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue, RRF_RT_REG_BINARY, nullptr, state, &size) && (state[0] & 1);
}

std::wstring quotedExePath() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return L"\"" + path + L"\"";
}

}  // namespace

namespace settings {

int seriesOverride() {
    const DWORD n = readDword(kKey, L"SeriesOverride").value_or(0);
    return n <= static_cast<DWORD>(kMaxSeries) ? static_cast<int>(n) : 0;
}

void setSeriesOverride(int series) { writeDword(L"SeriesOverride", static_cast<DWORD>(series)); }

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

bool startsWithWindows() {
    return _wcsicmp(readString(kRunKey, kRunValue).c_str(), quotedExePath().c_str()) == 0 && !startupBlocked();
}

void setStartsWithWindows(bool enabled) {
    if (enabled) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue);
        writeString(kRunKey, kRunValue, quotedExePath());
    } else {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    }
}

bool taskbarIsLight() { return readDword(kThemeKey, L"SystemUsesLightTheme").value_or(0) != 0; }

}  // namespace settings
