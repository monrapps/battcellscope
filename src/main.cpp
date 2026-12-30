#include <initguid.h>  // materializa GUID_CONSOLE_DISPLAY_STATE
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include "cells.h"
#include "consumption.h"
#include "history.h"
#include "metrics.h"
#include "monitor.h"
#include "panel.h"
#include "power.h"
#include "settings.h"
#include "startup.h"
#include "text.h"
#include "theme.h"
#include "tray.h"

namespace {

constexpr wchar_t kClassName[] = L"BattCellScope.panel";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSnapshotMessage = WM_APP + 2;
constexpr UINT kShowMessage = WM_APP + 3;
constexpr UINT kPowerModeMessage = WM_APP + 4;
constexpr UINT_PTR kBlinkTimer = 1;
constexpr auto kOpenInterval = std::chrono::milliseconds(2000);
constexpr auto kClosedInterval = std::chrono::milliseconds(10000);

constexpr wchar_t kSourceUrl[] = L"https://github.com/monrapps/battcellscope";
constexpr wchar_t kPrivacyUrl[] = L"https://github.com/monrapps/battcellscope/blob/main/PRIVACY.md";

enum Command : UINT { kCmdOpen = 1, kCmdSource, kCmdPrivacy, kCmdStartup, kCmdTaskbar, kCmdReport, kCmdExit, kCmdSeries = 100, kCmdTheme = 200, kCmdMetric = 300 };

// Dentro do pacote da loja, o Windows pode desviar o que se grava em AppData para a pasta do
// pacote. O navegador, que está fora dele, precisa do caminho verdadeiro.
std::wstring realPath(const std::wstring& path) {
    const HANDLE file = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return path;
    std::wstring real(32768, L'\0');
    real.resize(GetFinalPathNameByHandleW(file, real.data(), static_cast<DWORD>(real.size()), FILE_NAME_NORMALIZED));
    CloseHandle(file);
    if (real.starts_with(L"\\\\?\\UNC\\")) return path;  // na rede não há desvio
    if (real.starts_with(L"\\\\?\\")) real.erase(0, 4);
    return real.empty() ? path : real;
}

// powercfg demora segundos; roda fora da thread de UI e abre o HTML no navegador.
void openWindowsReport() {
    std::thread([] {
        wchar_t temp[MAX_PATH + 1]{}, system[MAX_PATH]{};
        if (!GetTempPathW(MAX_PATH, temp) || !GetSystemDirectoryW(system, MAX_PATH)) return;
        const std::wstring report = std::wstring(temp) + L"BattCellScope-battery-report.html";
        const std::wstring exe = std::wstring(system) + L"\\powercfg.exe";
        std::wstring command = std::format(L"\"{}\" /batteryreport /output \"{}\"", exe, report);
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return;
        DWORD code = 1;
        if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (code == 0) ShellExecuteW(nullptr, L"open", realPath(report).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }).detach();
}

class App {
public:
    App(HWND hwnd, bool openPanel)
        : hwnd_(hwnd),
          openPanel_(openPanel),
          panel_(hwnd),
          taskbarCreated_(RegisterWindowMessageW(L"TaskbarCreated")),
          seriesOverride_(settings::seriesOverride()),
          themeChoice_(settings::themeChoice()),
          metrics_(settings::trayMetrics()),
          displayNotify_(RegisterPowerSettingNotification(hwnd, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE)),
          planNotify_(RegisterPowerSettingNotification(hwnd, &GUID_ACTIVE_POWERSCHEME, DEVICE_NOTIFY_WINDOW_HANDLE)),
          powerMode_(hwnd, kPowerModeMessage),
          monitor_(hwnd, kSnapshotMessage) {
        applyTheme();
    }
    ~App() {
        for (const HPOWERNOTIFY n : {displayNotify_, planNotify_}) {
            if (n) UnregisterPowerSettingNotification(n);
        }
    }

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

private:
    void onSnapshot(std::unique_ptr<Snapshot> snapshot);
    void updateTray();
    void applyTheme();
    void show();
    void hide();
    void menu(POINT at);
    void command(UINT id);
    CellEstimate cells() const;
    RECT iconRect() const;

    HWND hwnd_;
    bool openPanel_;  // mostra o painel assim que houver a primeira leitura
    Panel panel_;
    std::array<std::unique_ptr<Tray>, kMetricCount> trays_;  // só os escolhidos existem
    int lastIcon_ = -1;  // o último clicado, perto do qual o painel abre
    UINT taskbarCreated_;
    int seriesOverride_;
    ThemeChoice themeChoice_;
    const Theme* theme_ = &kDarkTheme;
    uint32_t metrics_;  // um bit por Metric
    PowerState power_;
    Snapshot snapshot_;
    History history_;
    Consumption consumption_;
    CellInference inference_;
    std::wstring batteryKey_;
    bool nominalSaved_ = false;
    bool energyKnown_ = false;  // o processador informa quanto consome
    uint64_t hiddenTick_ = 0;
    bool pressedClose_ = false;  // o botão do mouse desceu sobre o X do painel
    RECT closedByIcon_{};  // o ícone sobre o qual o botão desceu, fechando o painel; vazio se nenhum
    HPOWERNOTIFY displayNotify_, planNotify_;
    PowerModeWatcher powerMode_;
    Monitor monitor_;  // por último: é destruído primeiro, antes de quem recebe as leituras
};

CellEstimate App::cells() const {
    CellEstimate e = inference_.estimate();
    if (seriesOverride_) e.series = seriesOverride_;
    return e;
}

void App::onSnapshot(std::unique_ptr<Snapshot> snapshot) {
    const bool first = !snapshot_.tickMs;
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
    // Quem abre o app espera ver alguma coisa; no início automático ele fica só no ícone.
    if (first && openPanel_) show();
    if (IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::applyTheme() {
    theme_ = &themeFor(themeChoice_, settings::appsAreLight());
    panel_.setTheme(*theme_);
    const uint32_t c = theme_->border;
    const COLORREF border = RGB(c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF);
    DwmSetWindowAttribute(hwnd_, DWMWA_BORDER_COLOR, &border, sizeof border);
    if (snapshot_.tickMs) updateTray();
    if (IsWindowVisible(hwnd_)) {
        // Só o tema de terminal tem algo piscando.
        if (theme_->terminal) SetTimer(hwnd_, kBlinkTimer, 500, nullptr);
        else KillTimer(hwnd_, kBlinkTimer);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

// Perto de qual ícone abrir o painel: o último clicado ou, se não houver, o primeiro.
RECT App::iconRect() const {
    if (lastIcon_ >= 0 && trays_[lastIcon_]) return trays_[lastIcon_]->rect();
    for (const auto& tray : trays_) {
        if (tray) return tray->rect();
    }
    return {};
}

void App::updateTray() {
    const IconLook look = iconLook(themeChoice_, settings::taskbarIsLight());
    const Theme& theme = *look.theme;
    const auto update = [&](const MetricValues& values, double level, uint32_t digits, uint32_t bar, const std::wstring& tip) {
        const IconColors colors{digits, bar, look.plate ? std::optional(theme.background) : std::nullopt};
        for (int i = 0; i < kMetricCount; ++i) {
            auto& tray = trays_[i];
            if (!(metrics_ >> i & 1)) {
                tray.reset();
                continue;
            }
            if (!tray) tray = std::make_unique<Tray>(hwnd_, kTrayMessage, i + 1);
            tray->update(iconText(static_cast<Metric>(i), values), level, colors, tip);
        }
    };
    const auto& st = snapshot_.status;
    if (!snapshot_.present) {
        update({}, 0, theme.muted, theme.muted, phrase(tr().tipNoBattery, kAppName));
        return;
    }
    CellEstimate e = cells();
    if (!st.voltageMv) e.series = 0;  // sem tensão, a carga e a potência ainda valem
    const double pack = st.voltageMv.value_or(0) / 1000.0;
    const bool levelKnown = st.capacityMwh && snapshot_.info.fullMwh;
    const double level = levelKnown ? std::min(1.0, static_cast<double>(*st.capacityMwh) / snapshot_.info.fullMwh) : 0;
    const double cell = e.series ? pack / e.series : 0;

    // No uso normal, algarismos na cor do texto e barra na de destaque, como no painel. Os
    // outros estados tingem tudo.
    uint32_t digits = theme.strong, bar = theme.accent;
    if (st.charging) digits = bar = theme.charging;
    else if (e.series && cell < kCellCriticalVolts) digits = bar = theme.critical;
    else if (e.series && cell < kCellLowVolts) digits = bar = theme.warning;

    MetricValues values;
    if (e.series) values.cellVolts = cell;
    if (levelKnown) values.charge = level;
    if (st.rateMw && !snapshot_.info.relativeUnits) values.watts = *st.rateMw / 1000.0;

    std::wstring tip = e.series ? phrase(tr().tipCell, num(cell, 3), e.series) : std::wstring(tr().tipUnknownCells);
    if (st.voltageMv) tip += L"\n" + phrase(tr().tipPack, num(pack, 2));
    if (levelKnown) tip += (st.voltageMv ? L" · " : L"\n") + num(level * 100, 0) + L" %";
    if (values.watts) tip += std::format(L"\n{} W", num(*values.watts, 1));
    if (const uint32_t mwh = st.capacityMwh.value_or(0)) {
        if ((values.seconds = history_.secondsToEmpty(mwh))) tip += L" · " + phrase(tr().tipLeft, duration(*values.seconds));
        else if ((values.seconds = history_.secondsToFull(mwh, snapshot_.info.fullMwh))) tip += L" · " + phrase(tr().tipFull, duration(*values.seconds));
    }
    update(values, level, digits, bar, tip);
}

void App::show() {
    const RECT icon = iconRect();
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

    closedByIcon_ = {};
    panel_.resetView();
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
    // Ao entrar num monitor de outro DPI o Windows reescala a janela; a segunda chamada,
    // já no DPI certo, restaura o tamanho calculado.
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd_);
    applyTheme();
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
    AppendMenuW(series, MF_STRING, kCmdSeries, automatic ? phrase(tr().automaticCells, automatic).c_str() : tr().automatic);
    AppendMenuW(series, MF_SEPARATOR, 0, nullptr);
    for (int n = 1; n <= kMaxSeries; ++n) AppendMenuW(series, MF_STRING, kCmdSeries + n, std::format(L"{}S", n).c_str());
    CheckMenuRadioItem(series, kCmdSeries, kCmdSeries + kMaxSeries, kCmdSeries + seriesOverride_, MF_BYCOMMAND);

    const HMENU themes = CreatePopupMenu();
    AppendMenuW(themes, MF_STRING, kCmdTheme, tr().themeSystem);
    AppendMenuW(themes, MF_STRING, kCmdTheme + 1, tr().themeLight);
    AppendMenuW(themes, MF_STRING, kCmdTheme + 2, tr().themeDark);
    AppendMenuW(themes, MF_STRING, kCmdTheme + 3, tr().themeTerminal);
    CheckMenuRadioItem(themes, kCmdTheme, kCmdTheme + 3, kCmdTheme + static_cast<UINT>(themeChoice_), MF_BYCOMMAND);

    const HMENU metrics = CreatePopupMenu();
    const wchar_t* const metricNames[kMetricCount] = {tr().metricCell, tr().metricCharge, tr().metricTime, tr().metricPower};
    for (int i = 0; i < kMetricCount; ++i) {
        const bool shown = metrics_ >> i & 1;
        // O último ícone não pode sair: sem nenhum não haveria como voltar ao menu.
        const bool only = shown && metrics_ == 1u << i;
        AppendMenuW(metrics, MF_STRING | (shown ? MF_CHECKED : 0) | (only ? MF_GRAYED : 0), kCmdMetric + i, metricNames[i]);
    }

    AppendMenuW(root, MF_STRING, kCmdOpen, tr().openPanel);
    SetMenuDefaultItem(root, kCmdOpen, FALSE);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(metrics), tr().trayShows);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(series), tr().cellsInSeries);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(themes), tr().theme);
    AppendMenuW(root, MF_STRING, kCmdReport, tr().report);
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    const auto starts = startup::state();
    AppendMenuW(root, MF_STRING | (starts == startup::State::On ? MF_CHECKED : 0), kCmdStartup,
                starts == startup::State::Blocked ? tr().startBlocked : tr().startWithWindows);
    AppendMenuW(root, MF_STRING, kCmdTaskbar, tr().pinIcon);
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, kCmdSource, tr().sourceCode);
    AppendMenuW(root, MF_STRING, kCmdPrivacy, tr().privacy);
    AppendMenuW(root, MF_STRING, kCmdExit, tr().exit);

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
        case kCmdStartup:
            // Bloqueado pelo usuário: só a página de aplicativos de inicialização reativa.
            if (startup::set(startup::state() != startup::State::On) == startup::State::Blocked)
                ShellExecuteW(nullptr, L"open", L"ms-settings:startupapps", nullptr, nullptr, SW_SHOWNORMAL);
            return;
        case kCmdTaskbar: ShellExecuteW(nullptr, L"open", L"ms-settings:taskbar", nullptr, nullptr, SW_SHOWNORMAL); return;
        case kCmdSource: ShellExecuteW(nullptr, L"open", kSourceUrl, nullptr, nullptr, SW_SHOWNORMAL); return;
        case kCmdPrivacy: ShellExecuteW(nullptr, L"open", kPrivacyUrl, nullptr, nullptr, SW_SHOWNORMAL); return;
        case kCmdExit: PostQuitMessage(0); return;
    }
    if (id >= kCmdSeries && id <= kCmdSeries + static_cast<UINT>(kMaxSeries)) {
        seriesOverride_ = static_cast<int>(id - kCmdSeries);
        settings::setSeriesOverride(seriesOverride_);
        updateTray();
    }
    if (id >= kCmdTheme && id <= kCmdTheme + static_cast<UINT>(ThemeChoice::Terminal)) {
        themeChoice_ = static_cast<ThemeChoice>(id - kCmdTheme);
        settings::setThemeChoice(themeChoice_);
        applyTheme();
    }
    if (id >= kCmdMetric && id < kCmdMetric + static_cast<UINT>(kMetricCount)) {
        metrics_ = validMetrics(metrics_ ^ 1u << (id - kCmdMetric));
        settings::setTrayMetrics(metrics_);
        updateTray();
    }
}

LRESULT App::handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == taskbarCreated_) {
        for (const auto& tray : trays_) {
            if (tray) tray->recreate();
        }
        return 0;
    }
    switch (msg) {
        case kSnapshotMessage:
            onSnapshot(std::unique_ptr<Snapshot>(reinterpret_cast<Snapshot*>(lp)));
            return 0;
        case kShowMessage:
            // Antes da primeira leitura não há ícone perto do qual abrir.
            if (snapshot_.tickMs) show();
            else openPanel_ = true;
            return 0;
        case kPowerModeMessage:
            power_.mode = static_cast<EFFECTIVE_POWER_MODE>(wp);
            if (IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case kTrayMessage:
            if (const int icon = HIWORD(lp) - 1; icon >= 0 && icon < kMetricCount && LOWORD(lp) != WM_MOUSEMOVE) lastIcon_ = icon;
            switch (LOWORD(lp)) {
                case NIN_SELECT:
                case NIN_KEYSELECT:
                    // O clique que fecha o painel (por perda de foco) não deve reabri-lo ao
                    // soltar o botão, mesmo que seja um clique lento.
                    if (IsWindowVisible(hwnd_)) {
                        hide();
                    } else {
                        const POINT p{GET_X_LPARAM(wp), GET_Y_LPARAM(wp)};
                        if (GetTickCount64() - hiddenTick_ > (PtInRect(&closedByIcon_, p) ? 2000u : 300u)) show();
                    }
                    break;
                case WM_CONTEXTMENU:
                    menu({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
                    break;
            }
            return 0;
        case WM_PAINT:
            panel_.paint({snapshot_, history_, energyKnown_ ? &consumption_ : nullptr, power_, cells(), seriesOverride_ != 0});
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
        case WM_SETTINGCHANGE:  // inclui a troca entre claro e escuro no Windows
            applyTheme();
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
        case WM_LBUTTONDOWN:
            pressedClose_ = panel_.isCloseButton({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            return 0;
        case WM_LBUTTONUP:
            // Só fecha se o clique começou e terminou no X.
            if (std::exchange(pressedClose_, false) && panel_.isCloseButton({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})) hide();
            return 0;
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
                closedByIcon_ = {};
                for (const auto& tray : trays_) {
                    const RECT icon = tray ? tray->rect() : RECT{};
                    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) && PtInRect(&icon, p)) closedByIcon_ = icon;
                }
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
        case WM_ENDSESSION:  // fim de sessão ou atualização pela loja
            if (wp) {
                EndMenu();
                PostQuitMessage(0);
            }
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMPOWERSTATUSCHANGE || wp == PBT_APMRESUMEAUTOMATIC) {
                monitor_.refresh();
            } else if (wp == PBT_POWERSETTINGCHANGE) {
                const auto* setting = reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
                if (setting->PowerSetting == GUID_CONSOLE_DISPLAY_STATE) monitor_.setPaused(setting->Data[0] == 0);
                if (setting->PowerSetting == GUID_ACTIVE_POWERSCHEME) {
                    power_.plan = activePlanName();
                    if (IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
                }
            }
            return TRUE;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return app ? app->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

// Português para quem usa o Windows em português; inglês para os demais. O separador decimal
// segue a região configurada, que pode não ser a do idioma.
void followWindowsLanguage() {
    wchar_t separator[4]{};
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, separator, static_cast<int>(std::size(separator)));
    setLanguage(PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_PORTUGUESE, separator[0] ? separator[0] : L'.');
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    followWindowsLanguage();
    const bool openPanel = !startup::launchedByWindows(commandLine);
    CreateMutexW(nullptr, FALSE, L"Local\\BattCellScope.instance");
    // Acesso negado também é "já existe": a primeira instância foi aberta como administrador.
    if (const DWORD error = GetLastError(); error == ERROR_ALREADY_EXISTS || error == ERROR_ACCESS_DENIED) {
        // Já está rodando: a segunda execução só abre o painel da primeira.
        if (const HWND other = openPanel ? FindWindowW(kClassName, nullptr) : nullptr) {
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

    const HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName, kAppName, WS_POPUP, 0, 0, 0, 0,
                                      nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);

    // A loja fecha o app para atualizar; com isto o Windows o reabre em seguida.
    RegisterApplicationRestart(startup::kQuietArgument, RESTART_NO_CRASH | RESTART_NO_HANG | RESTART_NO_REBOOT);

    MSG msg{};
    {
        App app(hwnd, openPanel);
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
