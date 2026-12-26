#include <initguid.h>  // materializa GUID_CONSOLE_DISPLAY_STATE
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <format>
#include <memory>
#include <string>
#include <thread>

#include "cells.h"
#include "consumption.h"
#include "history.h"
#include "monitor.h"
#include "panel.h"
#include "settings.h"
#include "theme.h"
#include "tray.h"

namespace {

constexpr wchar_t kClassName[] = L"battinfo.panel";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSnapshotMessage = WM_APP + 2;
constexpr UINT kShowMessage = WM_APP + 3;
constexpr UINT_PTR kBlinkTimer = 1;
constexpr auto kOpenInterval = std::chrono::milliseconds(2000);
constexpr auto kClosedInterval = std::chrono::milliseconds(10000);

enum Command : UINT { kCmdOpen = 1, kCmdStartup, kCmdTaskbar, kCmdReport, kCmdExit, kCmdSeries = 100 };

// powercfg demora segundos; roda fora da thread de UI e abre o HTML no navegador.
void openWindowsReport() {
    std::thread([] {
        wchar_t temp[MAX_PATH + 1]{}, system[MAX_PATH]{};
        if (!GetTempPathW(MAX_PATH, temp) || !GetSystemDirectoryW(system, MAX_PATH)) return;
        const std::wstring report = std::wstring(temp) + L"battinfo-battery-report.html";
        const std::wstring exe = std::wstring(system) + L"\\powercfg.exe";
        std::wstring command = std::format(L"\"{}\" /batteryreport /output \"{}\"", exe, report);
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return;
        DWORD code = 1;
        if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (code == 0) ShellExecuteW(nullptr, L"open", report.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }).detach();
}

class App {
public:
    explicit App(HWND hwnd)
        : hwnd_(hwnd),
          panel_(hwnd),
          tray_(hwnd, kTrayMessage),
          taskbarCreated_(RegisterWindowMessageW(L"TaskbarCreated")),
          seriesOverride_(settings::seriesOverride()),
          displayNotify_(RegisterPowerSettingNotification(hwnd, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE)),
          monitor_(hwnd, kSnapshotMessage) {}
    ~App() {
        if (displayNotify_) UnregisterPowerSettingNotification(displayNotify_);
    }

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

private:
    void onSnapshot(std::unique_ptr<Snapshot> snapshot);
    void updateTray();
    void show();
    void hide();
    void menu(POINT at);
    void command(UINT id);
    CellEstimate cells() const;

    HWND hwnd_;
    Panel panel_;
    Tray tray_;
    UINT taskbarCreated_;
    int seriesOverride_;
    Snapshot snapshot_;
    History history_;
    Consumption consumption_;
    CellInference inference_;
    std::wstring batteryKey_;
    bool nominalSaved_ = false;
    bool energyKnown_ = false;  // o processador informa quanto consome
    uint64_t hiddenTick_ = 0;
    bool closedByIcon_ = false;  // o painel fechou porque o botão desceu sobre o ícone
    HPOWERNOTIFY displayNotify_;
    Monitor monitor_;  // por último: é destruído primeiro, antes de quem recebe as leituras
};

CellEstimate App::cells() const {
    CellEstimate e = inference_.estimate();
    if (seriesOverride_) e.series = seriesOverride_;
    return e;
}

void App::onSnapshot(std::unique_ptr<Snapshot> snapshot) {
    snapshot_ = std::move(*snapshot);
    const auto& info = snapshot_.info;
    const auto& st = snapshot_.status;

    if (snapshot_.present) {
        const std::wstring key = std::format(L"{}|{}", info.id, info.designMwh);
        if (key != batteryKey_) {
            batteryKey_ = key;
            inference_ = {};
            history_ = {};
            const auto known = settings::nominalMv(key);
            if (known) inference_.setKnownNominal(*known);
            nominalSaved_ = known.has_value();
        }
        if (st.voltageMv) {
            const int mv = static_cast<int>(*st.voltageMv);
            if (st.capacityMwh && info.fullMwh) inference_.addVoltage(mv, static_cast<double>(*st.capacityMwh) / info.fullMwh);
            if (!info.relativeUnits) {
                for (uint32_t c : {info.designMwh, info.fullMwh, info.alertMwh, st.capacityMwh.value_or(0)}) inference_.addCapacity(c);
            }
            history_.add({snapshot_.tickMs, mv, st.rateMw, st.acOnline});
        }
        if (const auto nominal = inference_.estimate().nominalMv; nominal && !nominalSaved_) {
            settings::setNominalMv(key, *nominal);
            nominalSaved_ = true;
        }
    }
    if (snapshot_.energy) {
        consumption_.add(std::move(*snapshot_.energy));
        snapshot_.energy.reset();
        energyKnown_ = true;
    }
    updateTray();
    if (IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::updateTray() {
    const bool light = settings::taskbarIsLight();
    const auto& st = snapshot_.status;
    if (!snapshot_.present || !st.voltageMv) {
        tray_.update("-.--", 0, theme::kMuted, L"battinfo: bateria não encontrada");
        return;
    }
    const CellEstimate e = cells();
    const double pack = *st.voltageMv / 1000.0;
    const bool levelKnown = st.capacityMwh && snapshot_.info.fullMwh;
    const double level = levelKnown ? std::min(1.0, static_cast<double>(*st.capacityMwh) / snapshot_.info.fullMwh) : 0;
    const double cell = e.series ? pack / e.series : 0;

    uint32_t color = light ? theme::kPrimaryOnLight : theme::kPrimary;
    if (st.charging) color = light ? theme::kInfoOnLight : theme::kInfo;
    else if (e.series && cell < kCellCriticalVolts) color = light ? theme::kNegativeOnLight : theme::kNegative;
    else if (e.series && cell < kCellLowVolts) color = light ? theme::kWarningOnLight : theme::kWarning;

    std::wstring tip = e.series ? std::format(L"{} V por célula ({}S)\n", num(cell, 3), e.series) : L"Número de células desconhecido\n";
    tip += L"Pack " + num(pack, 2) + L" V";
    if (levelKnown) tip += L" · " + num(level * 100, 0) + L" %";
    if (st.rateMw && !snapshot_.info.relativeUnits) tip += std::format(L"\n{} W", num(*st.rateMw / 1000.0, 1));
    if (const uint32_t mwh = st.capacityMwh.value_or(0)) {
        if (const auto left = history_.secondsToEmpty(mwh)) tip += L" · restam " + duration(*left);
        else if (const auto full = history_.secondsToFull(mwh, snapshot_.info.fullMwh)) tip += L" · cheia em " + duration(*full);
    }
    tray_.update(e.series ? std::format("{:.2f}", cell) : "-.--", level, color, tip);
}

void App::show() {
    const RECT icon = tray_.rect();
    const HMONITOR monitor = MonitorFromRect(&icon, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(monitor, &mi);
    UINT dpi = 96, dpiY = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpiY);

    RECT work = mi.rcWork;
    // Com a barra em ocultação automática, a área de trabalho é a tela toda; sem este
    // desconto o painel cobriria a barra e o próprio ícone.
    APPBARDATA bar{sizeof bar};
    if ((SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE) && SHAppBarMessage(ABM_GETTASKBARPOS, &bar) && bar.uEdge == ABE_BOTTOM)
        work.bottom = std::min(work.bottom, mi.rcMonitor.bottom - (bar.rc.bottom - bar.rc.top));
    const int margin = MulDiv(12, dpi, 96);
    const int width = std::min<int>(MulDiv(static_cast<int>(Panel::kWidth), dpi, 96), work.right - work.left - 2 * margin);
    const int height = std::min<int>(MulDiv(static_cast<int>(Panel::kHeight), dpi, 96), work.bottom - work.top - 2 * margin);
    const int x = std::clamp<int>((icon.left + icon.right - width) / 2, work.left + margin, work.right - margin - width);
    // Encosta na borda da área de trabalho mais próxima do ícone.
    const int y = icon.top < (work.top + work.bottom) / 2 ? work.top + margin : work.bottom - margin - height;

    panel_.resetView();
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
    // Ao entrar num monitor de outro DPI o Windows reescala a janela; a segunda chamada,
    // já no DPI certo, restaura o tamanho calculado.
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd_);
    SetTimer(hwnd_, kBlinkTimer, 500, nullptr);
    InvalidateRect(hwnd_, nullptr, FALSE);
    monitor_.setInterval(kOpenInterval);
}

void App::hide() {
    if (!IsWindowVisible(hwnd_)) return;
    KillTimer(hwnd_, kBlinkTimer);
    ShowWindow(hwnd_, SW_HIDE);
    panel_.releaseTarget();
    hiddenTick_ = GetTickCount64();
    monitor_.setInterval(kClosedInterval);
}

void App::menu(POINT at) {
    const HMENU root = CreatePopupMenu();
    const HMENU series = CreatePopupMenu();
    const int automatic = inference_.estimate().series;
    AppendMenuW(series, MF_STRING, kCmdSeries, automatic ? std::format(L"Automático ({}S)", automatic).c_str() : L"Automático");
    AppendMenuW(series, MF_SEPARATOR, 0, nullptr);
    for (int n = 1; n <= kMaxSeries; ++n) AppendMenuW(series, MF_STRING, kCmdSeries + n, std::format(L"{}S", n).c_str());
    CheckMenuRadioItem(series, kCmdSeries, kCmdSeries + kMaxSeries, kCmdSeries + seriesOverride_, MF_BYCOMMAND);

    AppendMenuW(root, MF_STRING, kCmdOpen, L"Abrir painel");
    SetMenuDefaultItem(root, kCmdOpen, FALSE);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(series), L"Células em série");
    AppendMenuW(root, MF_STRING, kCmdReport, L"Relatório completo do Windows");
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING | (settings::startsWithWindows() ? MF_CHECKED : 0), kCmdStartup, L"Iniciar com o Windows");
    AppendMenuW(root, MF_STRING, kCmdTaskbar, L"Fixar o ícone na barra de tarefas…");
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, kCmdExit, L"Sair");

    // Sem isto o menu não fecha ao clicar fora dele.
    SetForegroundWindow(hwnd_);
    const UINT id = TrackPopupMenuEx(root, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, hwnd_, nullptr);
    DestroyMenu(root);
    if (id) command(id);
}

void App::command(UINT id) {
    switch (id) {
        case kCmdOpen: show(); return;
        case kCmdReport: openWindowsReport(); return;
        case kCmdStartup: settings::setStartsWithWindows(!settings::startsWithWindows()); return;
        case kCmdTaskbar: ShellExecuteW(nullptr, L"open", L"ms-settings:taskbar", nullptr, nullptr, SW_SHOWNORMAL); return;
        case kCmdExit: PostQuitMessage(0); return;
    }
    if (id >= kCmdSeries && id <= kCmdSeries + static_cast<UINT>(kMaxSeries)) {
        seriesOverride_ = static_cast<int>(id - kCmdSeries);
        settings::setSeriesOverride(seriesOverride_);
        updateTray();
    }
}

LRESULT App::handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == taskbarCreated_) {
        tray_.recreate();
        return 0;
    }
    switch (msg) {
        case kSnapshotMessage:
            onSnapshot(std::unique_ptr<Snapshot>(reinterpret_cast<Snapshot*>(lp)));
            return 0;
        case kShowMessage:
            show();
            return 0;
        case kTrayMessage:
            switch (LOWORD(lp)) {
                case NIN_SELECT:
                case NIN_KEYSELECT:
                    // O clique que fecha o painel (por perda de foco) não deve reabri-lo ao
                    // soltar o botão, mesmo que seja um clique lento.
                    if (IsWindowVisible(hwnd_)) hide();
                    else if (GetTickCount64() - hiddenTick_ > (closedByIcon_ ? 2000u : 300u)) show();
                    break;
                case WM_CONTEXTMENU:
                    menu({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
                    break;
            }
            return 0;
        case WM_PAINT:
            panel_.paint({snapshot_, history_, energyKnown_ ? &consumption_ : nullptr, cells(), seriesOverride_ != 0});
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            panel_.resize();
            return 0;
        case WM_DPICHANGED: {
            const auto* r = reinterpret_cast<const RECT*>(lp);
            if (IsWindowVisible(hwnd_)) SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            panel_.resize();
            updateTray();
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            updateTray();
            return 0;
        case WM_TIMER:
            panel_.toggleBlink();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&track);
            panel_.setHover(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSELEAVE:
            panel_.setHover(std::nullopt);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            panel_.scroll(-GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA) * 48);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_CONTEXTMENU: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (p.x == -1 && p.y == -1) GetCursorPos(&p);  // aberto pelo teclado
            menu(p);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) hide();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && IsWindowVisible(hwnd_)) {
                POINT p{};
                GetCursorPos(&p);
                const RECT icon = tray_.rect();
                closedByIcon_ = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) && PtInRect(&icon, p);
                hide();
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_CLOSE) {  // Alt+F4 fecha o painel, não o aplicativo
                hide();
                return 0;
            }
            break;
        case WM_CLOSE:
            EndMenu();  // o laço do menu consumiria o WM_QUIT
            PostQuitMessage(0);
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMPOWERSTATUSCHANGE || wp == PBT_APMRESUMEAUTOMATIC) {
                monitor_.refresh();
            } else if (wp == PBT_POWERSETTINGCHANGE) {
                const auto* setting = reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
                if (setting->PowerSetting == GUID_CONSOLE_DISPLAY_STATE) monitor_.setPaused(setting->Data[0] == 0);
            }
            return TRUE;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return app ? app->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CreateMutexW(nullptr, FALSE, L"Local\\battinfo.instance");
    // Acesso negado também é "já existe": a primeira instância foi aberta como administrador.
    if (const DWORD error = GetLastError(); error == ERROR_ALREADY_EXISTS || error == ERROR_ACCESS_DENIED) {
        // Já está rodando: a segunda execução só abre o painel da primeira.
        if (const HWND other = FindWindowW(kClassName, nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, kShowMessage, 0, 0);
        }
        return 0;
    }

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    const HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName, L"battinfo", WS_POPUP, 0, 0, 0, 0,
                                      nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    const COLORREF border = RGB(0x1A, 0x3A, 0x1A);
    DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof border);

    MSG msg{};
    {
        App app(hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    // Só agora: o ícone da bandeja precisa da janela viva para ser removido.
    DestroyWindow(hwnd);
    return static_cast<int>(msg.wParam);
}
