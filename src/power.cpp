#include "power.h"

#include <powrprof.h>

std::wstring activePlanName() {
    GUID* plan = nullptr;
    if (PowerGetActiveScheme(nullptr, &plan) != ERROR_SUCCESS) return {};
    wchar_t name[256]{};
    DWORD size = sizeof name - sizeof(wchar_t);
    const DWORD error = PowerReadFriendlyName(nullptr, plan, nullptr, nullptr, reinterpret_cast<UCHAR*>(name), &size);
    LocalFree(plan);
    return error == ERROR_SUCCESS ? name : L"";
}

PowerModeWatcher::PowerModeWatcher(HWND target, UINT message) : target_(target), message_(message) {
    if (FAILED(PowerRegisterForEffectivePowerModeNotifications(EFFECTIVE_POWER_MODE_V2, changed, this, &registration_)))
        registration_ = nullptr;
}

PowerModeWatcher::~PowerModeWatcher() {
    if (registration_) PowerUnregisterFromEffectivePowerModeNotifications(registration_);
}

// Roda numa thread do Windows: só repassa.
void CALLBACK PowerModeWatcher::changed(EFFECTIVE_POWER_MODE mode, void* self) {
    const auto* watcher = static_cast<PowerModeWatcher*>(self);
    PostMessageW(watcher->target_, watcher->message_, static_cast<WPARAM>(mode), 0);
}
