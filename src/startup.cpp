#include "startup.h"

#include <windows.h>
#include <appmodel.h>
#include <combaseapi.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

#include <string>
#include <thread>

namespace {

constexpr wchar_t kTaskId[] = L"BattCellScope";  // o mesmo TaskId de packaging/AppxManifest.xml
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"BattCellScope";
// Onde o Gerenciador de Tarefas anota que o usuário bloqueou o início; o primeiro byte é ímpar.
constexpr wchar_t kApprovedKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

bool isPackaged() {
    UINT32 length = 0;
    return GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
}

using winrt::Windows::ApplicationModel::StartupTask;
using winrt::Windows::ApplicationModel::StartupTaskState;

startup::State translate(StartupTaskState s) {
    switch (s) {
        case StartupTaskState::Enabled:
        case StartupTaskState::EnabledByPolicy: return startup::State::On;
        case StartupTaskState::DisabledByUser:
        case StartupTaskState::DisabledByPolicy: return startup::State::Blocked;
        default: return startup::State::Off;
    }
}

// As chamadas são assíncronas; esperar por elas exige uma thread fora do apartamento da UI.
// Se o Windows recusar, `action` não chega ao fim e o que ela preencheria fica como estava.
template <class F>
void withWinRt(F action) {
    // O C++/WinRT guarda as fábricas entre chamadas. Se o apartamento morresse com a thread
    // abaixo, a chamada seguinte usaria ponteiros inválidos; este vive até o fim do processo.
    static const HRESULT apartment = [] {
        CO_MTA_USAGE_COOKIE cookie{};
        return CoIncrementMTAUsage(&cookie);
    }();
    if (FAILED(apartment)) return;
    std::thread([&] {
        try {
            action();
        } catch (const winrt::hresult_error&) {
        }
    }).join();
}

std::wstring runCommand() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return L"\"" + path + L"\" " + startup::kQuietArgument;
}

startup::State registryState() {
    std::wstring value(32768, L'\0');
    DWORD size = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, value.data(), &size)) return startup::State::Off;
    if (_wcsicmp(value.c_str(), runCommand().c_str()) != 0) return startup::State::Off;
    BYTE blocked[64]{};
    size = sizeof blocked;
    if (!RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue, RRF_RT_REG_BINARY, nullptr, blocked, &size) && (blocked[0] & 1))
        return startup::State::Off;
    return startup::State::On;
}

void setRegistry(bool enabled) {
    if (enabled) {
        const std::wstring command = runCommand();
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue);
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, command.c_str(), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    }
}

}  // namespace

namespace startup {

bool launchedByWindows(const wchar_t* commandLine) {
    if (wcsstr(commandLine, kQuietArgument)) return true;
    bool byTask = false;
    if (isPackaged()) {
        withWinRt([&] {
            using namespace winrt::Windows::ApplicationModel;
            const auto args = AppInstance::GetActivatedEventArgs();
            byTask = args && args.Kind() == Activation::ActivationKind::StartupTask;
        });
    }
    return byTask;
}

State state() {
    if (!isPackaged()) return registryState();
    State result = State::Off;
    withWinRt([&] { result = translate(StartupTask::GetAsync(kTaskId).get().State()); });
    return result;
}

State set(bool enabled) {
    if (!isPackaged()) {
        setRegistry(enabled);
        return registryState();
    }
    State result = State::Off;
    withWinRt([&] {
        const StartupTask task = StartupTask::GetAsync(kTaskId).get();
        if (!enabled) task.Disable();
        result = translate(enabled ? task.RequestEnableAsync().get() : task.State());
    });
    return result;
}

}  // namespace startup
