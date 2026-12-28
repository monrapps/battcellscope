// Plano de energia selecionado e modo de energia em vigor.
#pragma once
#include <windows.h>
#include <initguid.h>
#include <powersetting.h>

#include <optional>
#include <string>

struct PowerState {
    std::wstring plan;                       // nome do plano clássico; vazio se o Windows não informar
    std::optional<EFFECTIVE_POWER_MODE> mode;  // o que o Windows 11 chama de modo de energia
};

std::wstring activePlanName();

// Avisa `target` com `message` a cada mudança do modo; wParam é o EFFECTIVE_POWER_MODE. O
// primeiro aviso vem logo depois do registro.
class PowerModeWatcher {
public:
    PowerModeWatcher(HWND target, UINT message);
    ~PowerModeWatcher();
    PowerModeWatcher(const PowerModeWatcher&) = delete;
    PowerModeWatcher& operator=(const PowerModeWatcher&) = delete;

private:
    static void CALLBACK changed(EFFECTIVE_POWER_MODE mode, void* self);

    HWND target_;
    UINT message_;
    void* registration_ = nullptr;
};
