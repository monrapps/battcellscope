#include "panel.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <format>
#include <initializer_list>

#include "segments.h"
#include "text.h"
#include "theme.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kMargin = 20;
constexpr float kColumnGap = 20;
constexpr float kColumn = (Panel::kWidth - 2 * kMargin - kColumnGap) / 2;
constexpr float kRowHeight = 20;

// Área clicável do botão de fechar. O X fica alinhado à margem direita do conteúdo.
constexpr D2D1_RECT_F kCloseButton{Panel::kWidth - kMargin - 22, 8, Panel::kWidth - kMargin + 10, 40};

bool contains(const D2D1_RECT_F& r, D2D1_POINT_2F p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }

const wchar_t* firstInstalled(IDWriteFactory* dwrite, std::initializer_list<const wchar_t*> families, const wchar_t* fallback) {
    ComPtr<IDWriteFontCollection> fonts;
    if (SUCCEEDED(dwrite->GetSystemFontCollection(&fonts))) {
        for (const wchar_t* family : families) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists) return family;
        }
    }
    return fallback;
}

std::wstring upper(std::wstring_view s) {
    std::wstring out(s);
    CharUpperBuffW(out.data(), static_cast<DWORD>(out.size()));
    return out;
}

std::wstring clockIn(uint64_t seconds) {
    const time_t when = time(nullptr) + static_cast<time_t>(seconds);
    tm local{};
    localtime_s(&local, &when);
    SYSTEMTIME st{};
    st.wHour = static_cast<WORD>(local.tm_hour);
    st.wMinute = static_cast<WORD>(local.tm_min);
    wchar_t out[32]{};
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, out, static_cast<int>(std::size(out)));
    return out;
}

std::wstring orUnknown(const std::wstring& s) { return s.empty() ? tr().unknown : s; }

std::wstring energy(uint32_t mwh, const PanelData& d) {
    if (d.snapshot.info.relativeUnits || !mwh) return tr().unknown;
    std::wstring s = num(mwh / 1000.0, 1) + L" Wh";
    if (d.cells.nominalMv) s += std::format(L" · {} mAh", std::llround(mwh * 1000.0 / *d.cells.nominalMv));
    return s;
}

std::optional<double> chargeLevel(const Snapshot& s) {
    if (!s.status.capacityMwh || !s.info.fullMwh) return std::nullopt;
    return std::clamp(static_cast<double>(*s.status.capacityMwh) / s.info.fullMwh, 0.0, 1.0);
}

std::optional<double> cellVolts(const PanelData& d) {
    if (!d.snapshot.status.voltageMv || !d.cells.series) return std::nullopt;
    return *d.snapshot.status.voltageMv / 1000.0 / d.cells.series;
}

const wchar_t* stateName(const BatteryStatus& s) {
    if (s.charging) return tr().charging;
    if (s.acOnline) return tr().pluggedIdle;
    return tr().discharging;
}

const wchar_t* confidenceName(Confidence c) {
    switch (c) {
        case Confidence::High: return tr().high;
        case Confidence::Medium: return tr().medium;
        case Confidence::Low: return tr().low;
        default: return tr().none;
    }
}

const wchar_t* modeName(EFFECTIVE_POWER_MODE mode) {
    switch (mode) {
        case EffectivePowerModeBatterySaver: return tr().modeSaver;
        case EffectivePowerModeBetterBattery: return tr().modeEfficiency;
        case EffectivePowerModeBalanced: return tr().modeBalanced;
        case EffectivePowerModeHighPerformance: return tr().modeHigh;
        case EffectivePowerModeMaxPerformance: return tr().modeMax;
        case EffectivePowerModeGameMode: return tr().modeGame;
        case EffectivePowerModeMixedReality: return tr().modeMixed;
        default: return nullptr;
    }
}

float niceStep(float span, int targetTicks) {
    for (float step : {0.005f, 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f}) {
        if (span / step <= static_cast<float>(targetTicks)) return step;
    }
    return 1;
}

}  // namespace

Panel::Panel(HWND hwnd) : hwnd_(hwnd) {
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()));
    setTheme(kDarkTheme);
}

void Panel::setTheme(const Theme& theme) {
    const bool sameFonts = theme_ && theme_->terminal == theme.terminal;
    theme_ = &theme;
    if (sameFonts || !dwrite_) return;

    const wchar_t* text = theme.terminal ? firstInstalled(dwrite_.Get(), {L"Fira Code", L"Cascadia Mono"}, L"Consolas")
                                       : firstInstalled(dwrite_.Get(), {L"Segoe UI Variable Text"}, L"Segoe UI");
    const wchar_t* display = theme.terminal ? text : firstInstalled(dwrite_.Get(), {L"Segoe UI Variable Display"}, L"Segoe UI");
    const auto make = [&](ComPtr<IDWriteTextFormat>& out, const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight) {
        out.Reset();
        if (FAILED(dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, size, L"pt-br", &out))) return;
        out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> ellipsis;
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(out.Get(), &ellipsis)))
            out->SetTrimming(&trimming, ellipsis.Get());
    };
    if (theme.terminal) {
        make(title_, text, 17, DWRITE_FONT_WEIGHT_BOLD);
        make(section_, text, 11, DWRITE_FONT_WEIGHT_BOLD);
        make(body_, text, 12, DWRITE_FONT_WEIGHT_NORMAL);
        make(small_, text, 10.5f, DWRITE_FONT_WEIGHT_NORMAL);
        make(unit_, text, 22, DWRITE_FONT_WEIGHT_BOLD);
    } else {
        make(title_, text, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        make(section_, text, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        make(body_, text, 12.5f, DWRITE_FONT_WEIGHT_NORMAL);
        make(small_, text, 11.5f, DWRITE_FONT_WEIGHT_NORMAL);
        make(unit_, display, 24, DWRITE_FONT_WEIGHT_NORMAL);
    }
    make(hero_, display, 60, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

float Panel::scale() const {
    const UINT dpi = hwnd_ ? GetDpiForWindow(hwnd_) : 0;
    return dpi ? dpi / 96.0f : 1.0f;
}

bool Panel::ensureTarget() {
    if (window_) return true;
    if (!dwrite_) return false;
    if (!d2d_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()))) return false;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const auto size = D2D1::SizeU(rc.right, rc.bottom);
    const float dpi = scale() * 96;
    // Por software: dois quadros por segundo custam a mesma CPU, com menos memória e a GPU dormindo.
    return SUCCEEDED(d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                                               D2D1::PixelFormat(), dpi, dpi),
                                                  D2D1::HwndRenderTargetProperties(hwnd_, size), &window_));
}

void Panel::resize() {
    if (!window_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float dpi = scale() * 96;
    window_->SetDpi(dpi, dpi);
    if (FAILED(window_->Resize(D2D1::SizeU(rc.right, rc.bottom)))) releaseTarget();
}

void Panel::releaseTarget() {
    brush_.Reset();
    target_.Reset();
    window_.Reset();
    d2d_.Reset();
}

void Panel::setHover(std::optional<POINT> px) {
    if (!px) hover_.reset();
    else hover_ = toContent(*px);
}

D2D1_POINT_2F Panel::toContent(POINT px) const { return {px.x / scale(), px.y / scale() + scrollY_}; }

bool Panel::isCloseButton(POINT px) const { return contains(kCloseButton, toContent(px)); }

void Panel::scroll(float dips) {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float overflow = std::max(0.0f, kHeight - rc.bottom / scale());
    const float before = scrollY_;
    scrollY_ = std::clamp(scrollY_ + dips, 0.0f, overflow);
    if (hover_) hover_->y += scrollY_ - before;  // o cursor ficou parado; o conteúdo andou
}

void Panel::resetView() {
    scrollY_ = 0;
    hover_.reset();
    blink_ = true;
}

void Panel::paint(const PanelData& data) {
    PAINTSTRUCT ps;
    BeginPaint(hwnd_, &ps);
    if (ensureTarget()) {
        window_->BeginDraw();
        render(window_.Get(), data);
        if (window_->EndDraw() == D2DERR_RECREATE_TARGET) releaseTarget();
    }
    EndPaint(hwnd_, &ps);
}

// Quem chama cuida de BeginDraw e EndDraw.
void Panel::render(ID2D1RenderTarget* target, const PanelData& data) {
    if (target_.Get() != target) {
        target_ = target;
        brush_.Reset();
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    if (!brush_ && FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0), &brush_))) return;
    target_->SetTransform(D2D1::Matrix3x2F::Translation(0, -scrollY_));
    target_->Clear(D2D1::ColorF(theme_->background));
    draw(data);
}

uint32_t Panel::cellColor(double volts) const {
    return volts < kCellCriticalVolts ? theme_->critical : volts < kCellLowVolts ? theme_->warning : theme_->strong;
}

void Panel::fill(const D2D1_RECT_F& r, uint32_t rgb, float alpha) {
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->FillRectangle(r, brush_.Get());
}

// Barra de medida: cantos arredondados, exceto no terminal.
void Panel::bar(const D2D1_RECT_F& r, uint32_t rgb, float alpha) {
    if (theme_->terminal) return fill(r, rgb, alpha);
    const float radius = std::min({3.0f, (r.right - r.left) / 2, (r.bottom - r.top) / 2});
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->FillRoundedRectangle({r, radius, radius}, brush_.Get());
}

void Panel::line(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha, float width) {
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->DrawLine({x0, y0}, {x1, y1}, brush_.Get(), width);
}

void Panel::text(std::wstring_view s, IDWriteTextFormat* format, const D2D1_RECT_F& r, uint32_t rgb,
                 DWRITE_TEXT_ALIGNMENT align) {
    if (!format) return;
    format->SetTextAlignment(align);
    brush_->SetColor(D2D1::ColorF(rgb));
    target_->DrawTextW(s.data(), static_cast<UINT32>(s.size()), format, r, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Panel::textWidth(std::wstring_view s, IDWriteTextFormat* format) const {
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS m{};
    if (!format) return 0;
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (SUCCEEDED(dwrite_->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), format, kWidth, 100, &layout))) layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

// Título; no terminal, em maiúsculas espaçadas e com brilho. Devolve o x onde o texto termina.
float Panel::heading(std::wstring_view s, IDWriteTextFormat* format, float x, float y, uint32_t rgb) {
    if (!theme_->terminal) {
        text(s, format, {x, y - 2, kWidth, y + 22}, rgb);
        return x + textWidth(s, format);
    }
    ComPtr<IDWriteTextLayout> layout;
    if (!format) return x;
    const std::wstring caps = upper(s);
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (FAILED(dwrite_->CreateTextLayout(caps.data(), static_cast<UINT32>(caps.size()), format, kWidth, 40, &layout))) return x;
    ComPtr<IDWriteTextLayout1> spaced;
    if (SUCCEEDED(layout.As(&spaced))) spaced->SetCharacterSpacing(0, 1.5f, 0, {0, static_cast<UINT32>(caps.size())});
    // Sem efeitos de GPU neste destino: o halo é o próprio texto repetido em volta.
    brush_->SetColor(D2D1::ColorF(rgb, 0.05f));
    for (float radius : {1.0f, 2.0f, 3.0f}) {
        for (int i = 0; i < 8; ++i) {
            const float a = i * 0.7853982f;
            target_->DrawTextLayout({x + radius * std::cos(a), y + radius * std::sin(a)}, layout.Get(), brush_.Get());
        }
    }
    brush_->SetColor(D2D1::ColorF(rgb));
    target_->DrawTextLayout({x, y}, layout.Get(), brush_.Get());
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return x + m.widthIncludingTrailingWhitespace;
}

void Panel::draw(const PanelData& d) {
    drawHeader(d);
    if (!d.snapshot.present) {
        const bool searched = d.snapshot.tickMs != 0;
        text(searched ? tr().noBattery : tr().reading, body_.Get(),
             {kMargin, 68, kWidth - kMargin, 88}, theme_->text);
        if (searched)
            text(phrase(tr().needsBattery, kAppName), body_.Get(), {kMargin, 90, kWidth - kMargin, 110}, theme_->muted);
        return;
    }
    drawHero(d);
    drawCharge(d, 140);
    drawChart(d, 192);

    const auto& st = d.snapshot.status;
    const auto& info = d.snapshot.info;
    const auto& h = d.history;
    const double volts = st.voltageMv.value_or(0) / 1000.0;
    const uint32_t flowColor = st.charging ? theme_->charging : theme_->text;

    std::vector<Row> flow;
    if (st.rateMw && !info.relativeUnits) {
        const double watts = *st.rateMw / 1000.0;
        flow.push_back({tr().power, num(watts, 1) + L" W", flowColor});
        const auto average = h.averageMw();
        flow.push_back({tr().average, average ? num(*average / 1000, 1) + L" W" : tr().unknown, flowColor});
        flow.push_back({tr().current, volts > 0 ? num(watts / volts, 2) + L" A" : tr().unknown, flowColor});
        // O driver converte a potência pela tensão medida e a capacidade pela nominal: com as
        // duas conhecidas, a taxa certa é corrente sobre capacidade em Ah.
        double rate = info.fullMwh ? std::abs(watts) * 1000 / info.fullMwh : 0;
        if (d.cells.nominalMv && volts > 0) rate *= *d.cells.nominalMv / 1000.0 / volts;
        flow.push_back({tr().rate, info.fullMwh ? num(rate, 2) + L" C" : tr().unknown, theme_->text});
    } else {
        for (const wchar_t* label : {tr().power, tr().average, tr().current, tr().rate}) flow.push_back({label, tr().unknown, theme_->muted});
    }

    const uint32_t capacity = st.capacityMwh.value_or(0);
    const auto toEmpty = capacity ? h.secondsToEmpty(capacity) : std::nullopt;
    const auto toFull = capacity ? h.secondsToFull(capacity, info.fullMwh) : std::nullopt;
    // Sem ter visto a troca de fonte, o tempo desde a abertura é só um piso.
    const uint64_t sourceSeconds = h.sourceMs() / 1000;
    const std::wstring since = h.sourceStartKnown() ? duration(sourceSeconds)
                               : sourceSeconds < 60 ? L"≥ " + phrase(tr().minutes, 0) : L"≥ " + duration(sourceSeconds);
    std::vector<Row> time;
    if (st.charging) {
        std::optional<uint64_t> now;
        if (st.rateMw && *st.rateMw > 0 && capacity && info.fullMwh > capacity)
            now = (info.fullMwh - capacity) * 3600ull / static_cast<uint64_t>(*st.rateMw);
        time = {{tr().untilFull, toFull ? duration(*toFull) : tr().unknown, theme_->charging},
                {tr().atCurrentRate, now ? duration(*now) : tr().unknown, theme_->text},
                {tr().fullAt, toFull ? clockIn(*toFull) : tr().unknown, theme_->text},
                {tr().pluggedFor, since, theme_->text}};
    } else if (st.acOnline) {
        time = {{tr().pluggedFor, since, theme_->text}};
    } else {
        std::optional<uint64_t> now;
        if (st.rateMw && *st.rateMw < 0 && capacity) now = capacity * 3600ull / static_cast<uint64_t>(-static_cast<int64_t>(*st.rateMw));
        time = {{tr().timeLeft, toEmpty ? duration(*toEmpty) : tr().unknown, theme_->strong},
                {tr().atCurrentRate, now ? duration(*now) : tr().unknown, theme_->text},
                {tr().emptyAt, toEmpty ? clockIn(*toEmpty) : tr().unknown, theme_->text},
                {tr().onBatteryFor, since, theme_->text}};
    }

    std::wstring health = tr().unknown;
    if (info.designMwh && info.fullMwh) health = num(100.0 * info.fullMwh / info.designMwh, 1) + L" %";
    const auto& nominal = d.cells.nominalMv;
    const std::vector<Row> capacityRows = {
        {tr().remaining, energy(capacity, d), theme_->text},
        {tr().full, energy(info.fullMwh, d), theme_->text},
        {tr().design, energy(info.designMwh, d), theme_->text},
        {tr().health, health, theme_->strong},
        {tr().cycles, info.cycles ? std::to_wstring(*info.cycles) : tr().unknown, theme_->strong},
        {tr().packNominal, nominal ? num(*nominal / 1000.0, 2) + L" V" : tr().unknown, theme_->text},
        {tr().cellNominal, nominal && d.cells.series ? num(*nominal / 1000.0 / d.cells.series, 2) + L" V" : tr().unknown, theme_->text}};
    const std::vector<Row> identity = {
        {tr().model, orUnknown(info.name), theme_->text},
        {tr().manufacturer, orUnknown(info.manufacturer), theme_->text},
        {tr().chemistry, orUnknown(info.chemistry), theme_->text},
        {tr().serial, orUnknown(info.serial), theme_->text},
        {tr().madeOn, orUnknown(info.manufactureDate), theme_->text},
        {tr().temperature, info.temperatureC ? num(*info.temperatureC, 1) + L" °C" : tr().unknown, theme_->text},
        {tr().alertAt, energy(info.alertMwh, d), theme_->text}};

    const float right = kMargin + kColumn + kColumnGap;
    drawSection(tr().flow, flow, kMargin, 324);
    drawSection(tr().time, time, right, 324);
    // Ocupa as duas colunas: o nome do plano vem do fabricante e pode ser longo.
    text(tr().powerPlan, body_.Get(), {kMargin, 428, kWidth - kMargin, 428 + kRowHeight}, theme_->muted);
    const wchar_t* mode = d.power.mode ? modeName(*d.power.mode) : nullptr;
    const float planLeft = kMargin + textWidth(tr().powerPlan, body_.Get()) + 12;
    float planRight = kWidth - kMargin;
    // O modo é desenhado à parte: se faltar espaço, as reticências cortam só o nome do plano.
    if (mode) {
        const std::wstring suffix = d.power.plan.empty() ? mode : std::wstring(L" · ") + mode;
        text(suffix, body_.Get(), {planLeft, 428, planRight, 428 + kRowHeight}, theme_->text, DWRITE_TEXT_ALIGNMENT_TRAILING);
        planRight -= textWidth(suffix, body_.Get());
    }
    if (!mode || !d.power.plan.empty()) {
        text(orUnknown(d.power.plan), body_.Get(), {planLeft, 428, planRight, 428 + kRowHeight},
             d.power.plan.empty() ? theme_->muted : theme_->text, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    drawConsumption(d, 458);
    drawSection(tr().capacity, capacityRows, kMargin, 634);
    drawSection(tr().battery, identity, right, 634);

    text(tr().footer, small_.Get(),
         {kMargin, kHeight - 28, kWidth - kMargin, kHeight - 10}, theme_->muted);
}

void Panel::drawHeader(const PanelData& d) {
    const float end = heading(kAppName, title_.Get(), kMargin, 16, theme_->strong);
    if (theme_->terminal && blink_) fill({end + 1, 33, end + 11, 35}, theme_->strong);
    drawCloseButton();
    if (!d.snapshot.present) return;
    const auto& st = d.snapshot.status;
    const std::wstring state = theme_->terminal ? upper(stateName(st)) : stateName(st);
    text(state, small_.Get(), {200, theme_->terminal ? 21.0f : 17.0f, kCloseButton.left - 4, 38},
         st.charging ? theme_->charging : theme_->terminal ? theme_->section : theme_->muted,
         DWRITE_TEXT_ALIGNMENT_TRAILING);
    line(kMargin, 48, kWidth - kMargin, 48, theme_->border);
}

void Panel::drawCloseButton() {
    const bool hovered = hover_ && contains(kCloseButton, *hover_);
    if (hovered) {
        const float radius = theme_->terminal ? 0.0f : 4.0f;
        brush_->SetColor(D2D1::ColorF(theme_->track));
        target_->FillRoundedRectangle({kCloseButton, radius, radius}, brush_.Get());
    }
    constexpr float arm = 5, x = (kCloseButton.left + kCloseButton.right) / 2, y = (kCloseButton.top + kCloseButton.bottom) / 2;
    const uint32_t color = hovered ? theme_->strong : theme_->muted;
    line(x - arm, y - arm, x + arm, y + arm, color, 1, 1.4f);
    line(x - arm, y + arm, x + arm, y - arm, color, 1, 1.4f);
}

void Panel::drawHero(const PanelData& d) {
    constexpr float left = 300, right = kWidth - kMargin;
    constexpr float x = kMargin, y = 64, digitH = 58;
    const auto volts = cellVolts(d);
    const uint32_t color = volts ? cellColor(*volts) : theme_->muted;
    float unitX = x;
    if (theme_->terminal) {
        constexpr float digitW = 30, stroke = 7, gap = 6;
        const std::string digits = volts ? std::format("{:.3f}", *volts) : "-.---";
        const auto rects = segmentRects(digits, digitW, digitH, stroke, gap);
        for (float grow : {5.0f, 3.0f, 1.5f}) {
            for (const auto& r : rects) fill({x + r.x - grow, y + r.y - grow, x + r.x + r.w + grow, y + r.y + r.h + grow}, color, 0.07f);
        }
        for (const auto& r : rects) fill({x + r.x, y + r.y, x + r.x + r.w, y + r.y + r.h}, color);
        unitX += segmentTextWidth(digits, digitW, stroke, gap) + 10;
    } else {
        const std::wstring digits = volts ? num(*volts, 3) : L"–";
        // Desconta o recuo lateral do primeiro algarismo, para alinhar com o resto do painel.
        text(digits, hero_.Get(), {x - 3, y - 14, left - 10, y + 76}, color);
        unitX += textWidth(digits, hero_.Get()) + 3;
    }
    const float baseline = y + digitH;
    text(L"V", unit_.Get(), {unitX, baseline - (theme_->terminal ? 27.0f : 33.0f), unitX + 24, baseline + 6}, color);
    text(tr().perCell, small_.Get(), {unitX + 20, baseline - (theme_->terminal ? 14.0f : 18.5f), unitX + 100, baseline + 3}, theme_->muted);

    const auto& mv = d.snapshot.status.voltageMv;
    const auto row = [&](float top, const std::wstring& label, const std::wstring& value, uint32_t rgb) {
        text(label, small_.Get(), {left, top, right, top + 16}, theme_->muted);
        text(value, small_.Get(), {left, top, right, top + 16}, rgb, DWRITE_TEXT_ALIGNMENT_TRAILING);
    };
    row(y, tr().pack, mv ? num(*mv / 1000.0, 3) + L" V" : tr().unknown, theme_->strong);
    row(y + 20, tr().cells, d.cells.series ? phrase(tr().inSeries, d.cells.series) : tr().unknown, theme_->strong);
    row(y + 40, d.manualSeries ? tr().setTo : tr().confidence,
        d.manualSeries ? tr().manually : confidenceName(d.cells.confidence),
        !d.manualSeries && d.cells.confidence < Confidence::Medium ? theme_->warning : theme_->text);
}

void Panel::drawCharge(const PanelData& d, float y) {
    const auto level = chargeLevel(d.snapshot);
    heading(tr().charge, section_.Get(), kMargin, y, theme_->section);
    text(level ? num(*level * 100, 1) + L" %" : tr().unknown, body_.Get(), {kMargin, y - 1 - captionLift() / 2, kWidth - kMargin, y + 16},
         theme_->strong, DWRITE_TEXT_ALIGNMENT_TRAILING);
    const D2D1_RECT_F track{kMargin, y + 20, kWidth - kMargin, y + 30};
    bar(track, theme_->track);
    if (level) {
        const uint32_t color = d.snapshot.status.charging ? theme_->charging : *level < 0.1 ? theme_->warning : theme_->accent;
        bar({track.left, track.top, track.left + (track.right - track.left) * static_cast<float>(*level), track.bottom}, color);
    }
}

void Panel::drawChart(const PanelData& d, float y) {
    const auto& samples = d.history.samples();
    if (samples.empty()) return;
    const float div = 1000.0f * std::max(1, d.cells.series);
    heading(d.cells.series ? tr().cellVoltage : tr().packVoltage, section_.Get(), kMargin, y, theme_->section);
    text(phrase(tr().minMax, num(d.history.minPackMv() / div, 3), num(d.history.maxPackMv() / div, 3)),
         small_.Get(), {200, y - captionLift(), kWidth - kMargin, y + 16}, theme_->muted, DWRITE_TEXT_ALIGNMENT_TRAILING);

    const D2D1_RECT_F plot{kMargin + 40, y + 26, kWidth - kMargin, y + 106};
    const uint64_t end = samples.back().tickMs;
    const uint64_t span = std::max<uint64_t>(end - samples.front().tickMs, 5 * 60 * 1000);

    const auto [minIt, maxIt] = std::ranges::minmax_element(samples, {}, &Sample::packMv);
    float lo = minIt->packMv / div, hi = maxIt->packMv / div;
    const float pad = std::max((hi - lo) * 0.12f, (0.04f - (hi - lo)) / 2);  // no mínimo 40 mV de escala
    lo -= std::max(pad, 0.0f);
    hi += std::max(pad, 0.0f);

    const auto px = [&](uint64_t t) {
        return plot.right - static_cast<float>(static_cast<double>(end - t) / static_cast<double>(span)) * (plot.right - plot.left);
    };
    const auto py = [&](float v) { return plot.bottom - (v - lo) / (hi - lo) * (plot.bottom - plot.top); };

    const float step = niceStep(hi - lo, 4);
    for (float v = std::ceil(lo / step) * step; v <= hi; v += step) {
        const float gy = std::round(py(v)) + 0.5f;
        line(plot.left, gy, plot.right, gy, theme_->border);
        text(num(v, step < 0.01f ? 3 : 2), small_.Get(), {kMargin, gy - 7 - captionLift() / 2, plot.left - 6, gy + 8}, theme_->muted);
    }
    text(phrase(tr().ago, duration(span / 1000)), small_.Get(), {plot.left, plot.bottom + 3, plot.right, plot.bottom + 19}, theme_->muted);
    text(tr().now, small_.Get(), {plot.left, plot.bottom + 3, plot.right, plot.bottom + 19}, theme_->muted,
         DWRITE_TEXT_ALIGNMENT_TRAILING);

    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    target_->GetFactory(&factory);
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    for (size_t i = 0; i < samples.size(); ++i) {
        const D2D1_POINT_2F p{px(samples[i].tickMs), py(samples[i].packMv / div)};
        // Suspensão ou tela apagada: não ligar pontos sobre um período não medido.
        const bool starts = i == 0 || samples[i].tickMs - samples[i - 1].tickMs > History::kGapMs;
        if (starts) {
            if (i) sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW);
        } else {
            sink->AddLine(p);
        }
    }
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    brush_->SetColor(D2D1::ColorF(theme_->accent));
    target_->DrawGeometry(path.Get(), brush_.Get(), 2);

    const Sample* marked = &samples.back();
    const bool hovering = hover_ && hover_->x >= plot.left && hover_->x <= plot.right && hover_->y >= plot.top - 8 &&
                          hover_->y <= plot.bottom + 20;
    if (hovering) {
        marked = &*std::ranges::min_element(samples, {}, [&](const Sample& s) { return std::abs(px(s.tickMs) - hover_->x); });
        line(px(marked->tickMs), plot.top, px(marked->tickMs), plot.bottom, theme_->muted);
    }
    const D2D1_POINT_2F dot{px(marked->tickMs), py(marked->packMv / div)};
    brush_->SetColor(D2D1::ColorF(theme_->background));
    target_->FillEllipse({dot, 6, 6}, brush_.Get());
    brush_->SetColor(D2D1::ColorF(theme_->accent));
    target_->FillEllipse({dot, 4, 4}, brush_.Get());

    if (hovering) {
        std::wstring tip = num(marked->packMv / div, 3) + L" V";
        if (marked->rateMw && !d.snapshot.info.relativeUnits) tip += L" · " + num(*marked->rateMw / 1000.0, 1) + L" W";
        tip += L" · " + phrase(tr().ago, duration((end - marked->tickMs) / 1000));
        const float width = textWidth(tip, small_.Get()) + 16;
        const float left = std::clamp(dot.x - width / 2, plot.left, plot.right - width);
        const float top = dot.y - plot.top > 34 ? dot.y - 32 : dot.y + 12;
        const D2D1_RECT_F box{left, top, left + width, top + 20};
        const float radius = theme_->terminal ? 0.0f : 4.0f;
        brush_->SetColor(D2D1::ColorF(theme_->card));
        target_->FillRoundedRectangle({box, radius, radius}, brush_.Get());
        brush_->SetColor(D2D1::ColorF(theme_->terminal ? theme_->section : theme_->border));
        target_->DrawRoundedRectangle({box, radius, radius}, brush_.Get());
        text(tip, small_.Get(), {box.left, box.top + (theme_->terminal ? 3.0f : 2.0f), box.right, box.bottom}, theme_->text, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void Panel::drawConsumption(const PanelData& d, float y) {
    constexpr float right = kWidth - kMargin, wattsRight = right - 96;
    heading(tr().consumption, section_.Get(), kMargin, y, theme_->section);
    line(kMargin, y + 19, right, y + 19, theme_->border);
    if (!d.consumption || !d.consumption->ready()) {
        text(d.consumption ? tr().measuring : tr().noMeter, body_.Get(),
             {kMargin, y + 26, right, y + 46}, theme_->muted);
        return;
    }
    text(tr().lastMinute, small_.Get(), {wattsRight - 100, y + 2 - 1.5f * captionLift(), wattsRight, y + 18}, theme_->muted, DWRITE_TEXT_ALIGNMENT_TRAILING);
    text(d.snapshot.status.acOnline ? tr().pluggedIn : tr().onBattery, small_.Get(), {wattsRight, y + 2 - 1.5f * captionLift(), right, y + 18},
         theme_->muted, DWRITE_TEXT_ALIGNMENT_TRAILING);

    struct Part { const wchar_t* label; double mw; uint32_t color; };
    const PowerBreakdown b = d.consumption->breakdown();
    std::vector<Part> parts = {{tr().programs, b.programsMw, theme_->programs}, {tr().chip, b.chipMw, theme_->chip}};
    if (b.otherMw) parts.push_back({tr().other, *b.otherMw, theme_->other});
    double total = 0;
    for (const Part& p : parts) total += p.mw;

    float x = kMargin, labelX = kMargin;
    const float usable = right - kMargin - 2 * static_cast<float>(parts.size() - 1);
    for (const Part& p : parts) {
        const float width = total > 0 ? usable * static_cast<float>(p.mw / total) : 0;
        bar({x, y + 26, x + width, y + 34}, p.color);
        x += width + 2;
        const std::wstring label = std::format(L"{} {} W", p.label, num(p.mw / 1000, 1));
        bar({labelX, y + 43, labelX + 7, y + 50}, p.color);
        text(label, small_.Get(), {labelX + 12, y + 39, right, y + 54}, theme_->text);
        labelX += 12 + textWidth(label, small_.Get()) + 14;
    }

    y += 60;
    const auto apps = d.consumption->top(5);
    for (const AppConsumption& app : apps) {
        if (apps.front().mw > 0)
            bar({kMargin, y - 1, kMargin + (right - kMargin) * static_cast<float>(app.mw / apps.front().mw), y + kRowHeight - 3}, theme_->accent, theme_->terminal ? 0.08f : 0.13f);
        text(app.name.empty() ? tr().ended : app.name, body_.Get(), {kMargin + 4, y, wattsRight - 64, y + kRowHeight}, theme_->text);
        text(num(app.mw / 1000, 2) + L" W", body_.Get(), {wattsRight - 64, y, wattsRight, y + kRowHeight}, theme_->strong,
             DWRITE_TEXT_ALIGNMENT_TRAILING);
        text(app.mwh < 1000 ? num(app.mwh, app.mwh < 10 ? 1 : 0) + L" mWh" : num(app.mwh / 1000, 2) + L" Wh", body_.Get(),
             {wattsRight, y, right - 4, y + kRowHeight}, theme_->muted, DWRITE_TEXT_ALIGNMENT_TRAILING);
        y += kRowHeight;
    }
}

void Panel::drawSection(const wchar_t* title, const std::vector<Row>& rows, float x, float y) {
    heading(title, section_.Get(), x, y, theme_->section);
    line(x, y + 19, x + kColumn, y + 19, theme_->border);
    y += 24;
    for (const Row& row : rows) {
        text(row.label, body_.Get(), {x, y, x + kColumn, y + kRowHeight}, theme_->muted);
        // O valor começa depois do rótulo e é cortado com reticências se não couber.
        const float left = x + textWidth(row.label, body_.Get()) + 4;
        text(row.value, body_.Get(), {left, y, x + kColumn, y + kRowHeight},
             row.value == tr().unknown ? theme_->muted : row.color, DWRITE_TEXT_ALIGNMENT_TRAILING);
        y += kRowHeight;
    }
}
