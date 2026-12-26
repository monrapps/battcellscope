#include "panel.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <format>

#include "segments.h"
#include "theme.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kMargin = 20;
constexpr float kColumnGap = 20;
constexpr float kColumn = (Panel::kWidth - 2 * kMargin - kColumnGap) / 2;
constexpr float kRowHeight = 20;
constexpr wchar_t kUnknown[] = L"n/d";

const wchar_t* monospaceFamily(IDWriteFactory* dwrite) {
    ComPtr<IDWriteFontCollection> fonts;
    if (SUCCEEDED(dwrite->GetSystemFontCollection(&fonts))) {
        for (const wchar_t* family : {L"Fira Code", L"Cascadia Mono"}) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists) return family;
        }
    }
    return L"Consolas";
}

std::wstring clockIn(uint64_t seconds) {
    const time_t when = time(nullptr) + static_cast<time_t>(seconds);
    tm local{};
    localtime_s(&local, &when);
    return std::format(L"{:02}:{:02}", local.tm_hour, local.tm_min);
}

std::wstring orUnknown(const std::wstring& s) { return s.empty() ? kUnknown : s; }

std::wstring energy(uint32_t mwh, const PanelData& d) {
    if (d.snapshot.info.relativeUnits || !mwh) return kUnknown;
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

uint32_t cellColor(double volts) {
    return volts < kCellCriticalVolts ? theme::kNegative : volts < kCellLowVolts ? theme::kWarning : theme::kPrimary;
}

const wchar_t* stateName(const BatteryStatus& s) {
    if (s.charging) return L"CARREGANDO";
    if (s.acOnline) return L"NA TOMADA, SEM CARREGAR";
    return L"DESCARREGANDO";
}

const wchar_t* confidenceName(Confidence c) {
    switch (c) {
        case Confidence::High: return L"alta";
        case Confidence::Medium: return L"média";
        case Confidence::Low: return L"baixa";
        default: return L"nenhuma";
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
    if (!dwrite_) return;
    const wchar_t* family = monospaceFamily(dwrite_.Get());
    const auto make = [&](ComPtr<IDWriteTextFormat>& out, float size, DWRITE_FONT_WEIGHT weight) {
        if (FAILED(dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, size, L"pt-br", &out))) return;
        out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> ellipsis;
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(out.Get(), &ellipsis)))
            out->SetTrimming(&trimming, ellipsis.Get());
    };
    make(title_, 17, DWRITE_FONT_WEIGHT_BOLD);
    make(section_, 11, DWRITE_FONT_WEIGHT_BOLD);
    make(body_, 12, DWRITE_FONT_WEIGHT_NORMAL);
    make(small_, 10.5f, DWRITE_FONT_WEIGHT_NORMAL);
    make(unit_, 22, DWRITE_FONT_WEIGHT_BOLD);
}

float Panel::scale() const { return GetDpiForWindow(hwnd_) / 96.0f; }

bool Panel::ensureTarget() {
    if (target_) return true;
    if (!dwrite_) return false;
    if (!d2d_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()))) return false;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const auto size = D2D1::SizeU(rc.right, rc.bottom);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd_));
    // Por software: dois quadros por segundo custam a mesma CPU, com menos memória e a GPU dormindo.
    if (FAILED(d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                                         D2D1::PixelFormat(), dpi, dpi),
                                            D2D1::HwndRenderTargetProperties(hwnd_, size), &target_))) return false;
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    brush_.Reset();
    return SUCCEEDED(target_->CreateSolidColorBrush(D2D1::ColorF(0), &brush_));
}

void Panel::resize() {
    if (!target_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd_));
    target_->SetDpi(dpi, dpi);
    if (FAILED(target_->Resize(D2D1::SizeU(rc.right, rc.bottom)))) target_.Reset();
}

void Panel::releaseTarget() {
    brush_.Reset();
    target_.Reset();
    d2d_.Reset();
}

void Panel::setHover(std::optional<POINT> px) {
    if (!px) hover_.reset();
    else hover_ = D2D1::Point2F(px->x / scale(), px->y / scale() + scrollY_);
}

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
        target_->BeginDraw();
        target_->SetTransform(D2D1::Matrix3x2F::Translation(0, -scrollY_));
        target_->Clear(D2D1::ColorF(theme::kBg));
        draw(data);
        if (target_->EndDraw() == D2DERR_RECREATE_TARGET) target_.Reset();
    }
    EndPaint(hwnd_, &ps);
}

void Panel::fill(const D2D1_RECT_F& r, uint32_t rgb, float alpha) {
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->FillRectangle(r, brush_.Get());
}

void Panel::line(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha, float width) {
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->DrawLine({x0, y0}, {x1, y1}, brush_.Get(), width);
}

void Panel::text(std::wstring_view s, IDWriteTextFormat* format, const D2D1_RECT_F& r, uint32_t rgb,
                 DWRITE_TEXT_ALIGNMENT align, float alpha) {
    if (!format) return;
    format->SetTextAlignment(align);
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
    target_->DrawTextW(s.data(), static_cast<UINT32>(s.size()), format, r, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

// Título espaçado e com brilho; devolve a posição x onde o texto termina.
float Panel::heading(std::wstring_view s, IDWriteTextFormat* format, float x, float y, uint32_t rgb) {
    ComPtr<IDWriteTextLayout> layout;
    if (!format) return x;
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (FAILED(dwrite_->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), format, kWidth, 40, &layout))) return x;
    ComPtr<IDWriteTextLayout1> spaced;
    if (SUCCEEDED(layout.As(&spaced))) spaced->SetCharacterSpacing(0, 1.5f, 0, {0, static_cast<UINT32>(s.size())});
    // Sem efeitos de GPU no HwndRenderTarget: o halo é o próprio texto repetido em volta.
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
        text(d.snapshot.tickMs ? L"Nenhuma bateria encontrada neste computador." : L"Lendo a bateria…", body_.Get(),
             {kMargin, 72, kWidth - kMargin, 100}, theme::kText);
        return;
    }
    drawHero(d);
    drawCharge(d, 140);
    drawChart(d, 192);

    const auto& st = d.snapshot.status;
    const auto& info = d.snapshot.info;
    const auto& h = d.history;
    const double volts = st.voltageMv.value_or(0) / 1000.0;
    const uint32_t flowColor = st.charging ? theme::kInfo : theme::kText;

    std::vector<Row> flow;
    if (st.rateMw && !info.relativeUnits) {
        const double watts = *st.rateMw / 1000.0;
        flow.push_back({L"Potência", num(watts, 1) + L" W", flowColor});
        const auto average = h.averageMw();
        flow.push_back({L"Média de 3 min", average ? num(*average / 1000, 1) + L" W" : kUnknown, flowColor});
        flow.push_back({L"Corrente", volts > 0 ? num(watts / volts, 2) + L" A" : kUnknown, flowColor});
        // O driver converte a potência pela tensão medida e a capacidade pela nominal: com as
        // duas conhecidas, a taxa certa é corrente sobre capacidade em Ah.
        double rate = info.fullMwh ? std::abs(watts) * 1000 / info.fullMwh : 0;
        if (d.cells.nominalMv && volts > 0) rate *= *d.cells.nominalMv / 1000.0 / volts;
        flow.push_back({L"Taxa", info.fullMwh ? num(rate, 2) + L" C" : kUnknown, theme::kText});
    } else {
        for (const wchar_t* label : {L"Potência", L"Média de 3 min", L"Corrente", L"Taxa"}) flow.push_back({label, kUnknown, theme::kMuted});
    }

    const uint32_t capacity = st.capacityMwh.value_or(0);
    const auto toEmpty = capacity ? h.secondsToEmpty(capacity) : std::nullopt;
    const auto toFull = capacity ? h.secondsToFull(capacity, info.fullMwh) : std::nullopt;
    // Sem ter visto a troca de fonte, o tempo desde a abertura é só um piso.
    const uint64_t sourceSeconds = h.sourceMs() / 1000;
    const std::wstring since = h.sourceStartKnown() ? duration(sourceSeconds)
                               : sourceSeconds < 60 ? L"≥ 0 min" : L"≥ " + duration(sourceSeconds);
    std::vector<Row> time;
    if (st.charging) {
        std::optional<uint64_t> now;
        if (st.rateMw && *st.rateMw > 0 && capacity && info.fullMwh > capacity)
            now = (info.fullMwh - capacity) * 3600ull / static_cast<uint64_t>(*st.rateMw);
        time = {{L"Até a carga cheia", toFull ? duration(*toFull) : kUnknown, theme::kInfo},
                {L"No ritmo atual", now ? duration(*now) : kUnknown, theme::kText},
                {L"Cheia às", toFull ? clockIn(*toFull) : kUnknown, theme::kText},
                {L"Na tomada há", since, theme::kText}};
    } else if (st.acOnline) {
        time = {{L"Na tomada há", since, theme::kText}};
    } else {
        std::optional<uint64_t> now;
        if (st.rateMw && *st.rateMw < 0 && capacity) now = capacity * 3600ull / static_cast<uint64_t>(-static_cast<int64_t>(*st.rateMw));
        time = {{L"Autonomia", toEmpty ? duration(*toEmpty) : kUnknown, theme::kPrimary},
                {L"No ritmo atual", now ? duration(*now) : kUnknown, theme::kText},
                {L"Acaba às", toEmpty ? clockIn(*toEmpty) : kUnknown, theme::kText},
                {L"Na bateria há", since, theme::kText}};
    }

    std::wstring health = kUnknown;
    if (info.designMwh && info.fullMwh) health = num(100.0 * info.fullMwh / info.designMwh, 1) + L" %";
    const auto& nominal = d.cells.nominalMv;
    const std::vector<Row> capacityRows = {
        {L"Restante", energy(capacity, d), theme::kText},
        {L"Cheia", energy(info.fullMwh, d), theme::kText},
        {L"Projeto", energy(info.designMwh, d), theme::kText},
        {L"Saúde", health, theme::kPrimary},
        {L"Ciclos", info.cycles ? std::to_wstring(*info.cycles) : kUnknown, theme::kPrimary},
        {L"Nominal do pack", nominal ? num(*nominal / 1000.0, 2) + L" V" : kUnknown, theme::kText},
        {L"Nominal da célula", nominal && d.cells.series ? num(*nominal / 1000.0 / d.cells.series, 2) + L" V" : kUnknown, theme::kText}};
    const std::vector<Row> identity = {
        {L"Modelo", orUnknown(info.name), theme::kText},
        {L"Fabricante", orUnknown(info.manufacturer), theme::kText},
        {L"Química", orUnknown(info.chemistry), theme::kText},
        {L"Série", orUnknown(info.serial), theme::kText},
        {L"Fabricação", orUnknown(info.manufactureDate), theme::kText},
        {L"Temperatura", info.temperatureC ? num(*info.temperatureC, 1) + L" °C" : kUnknown, theme::kText},
        {L"Alerta em", energy(info.alertMwh, d), theme::kText}};

    const float right = kMargin + kColumn + kColumnGap;
    drawSection(L"FLUXO", flow, kMargin, 334);
    drawSection(L"TEMPO", time, right, 334);
    drawConsumption(d, 448);
    drawSection(L"CAPACIDADE", capacityRows, kMargin, 624);
    drawSection(L"BATERIA", identity, right, 624);

    text(L"n/d: o firmware não informa · botão direito no ícone: opções", small_.Get(),
         {kMargin, kHeight - 28, kWidth - kMargin, kHeight - 10}, theme::kMuted);
}

void Panel::drawHeader(const PanelData& d) {
    const float end = heading(L"BATTINFO", title_.Get(), kMargin, 16, theme::kPrimary);
    if (blink_) fill({end + 1, 33, end + 11, 35}, theme::kPrimary);
    if (!d.snapshot.present) return;
    const auto& st = d.snapshot.status;
    text(stateName(st), small_.Get(), {200, 21, kWidth - kMargin, 38}, st.charging ? theme::kInfo : theme::kSecondary,
         DWRITE_TEXT_ALIGNMENT_TRAILING);
    line(kMargin, 48, kWidth - kMargin, 48, theme::kBorder);
}

void Panel::drawHero(const PanelData& d) {
    constexpr float x = kMargin, y = 64, digitW = 30, digitH = 58, stroke = 7, gap = 6;
    const auto volts = cellVolts(d);
    const uint32_t color = volts ? cellColor(*volts) : theme::kMuted;
    const std::string digits = volts ? std::format("{:.3f}", *volts) : "-.---";
    const auto rects = segmentRects(digits, digitW, digitH, stroke, gap);
    for (float grow : {5.0f, 3.0f, 1.5f}) {
        for (const auto& r : rects) fill({x + r.x - grow, y + r.y - grow, x + r.x + r.w + grow, y + r.y + r.h + grow}, color, 0.07f);
    }
    for (const auto& r : rects) fill({x + r.x, y + r.y, x + r.x + r.w, y + r.y + r.h}, color);

    const float unitX = x + segmentTextWidth(digits, digitW, stroke, gap) + 10;
    text(L"V", unit_.Get(), {unitX, y + digitH - 27, unitX + 24, y + digitH + 4}, color);
    text(L"por célula", small_.Get(), {unitX + 20, y + digitH - 14, unitX + 100, y + digitH + 2}, theme::kMuted);

    const float left = 300, right = kWidth - kMargin;
    const auto& mv = d.snapshot.status.voltageMv;
    const auto row = [&](float top, const std::wstring& label, const std::wstring& value, uint32_t rgb) {
        text(label, small_.Get(), {left, top, right, top + 16}, theme::kMuted);
        text(value, small_.Get(), {left, top, right, top + 16}, rgb, DWRITE_TEXT_ALIGNMENT_TRAILING);
    };
    row(y, L"Pack", mv ? num(*mv / 1000.0, 3) + L" V" : kUnknown, theme::kPrimary);
    row(y + 20, L"Células", d.cells.series ? std::format(L"{} em série", d.cells.series) : kUnknown, theme::kPrimary);
    row(y + 40, d.manualSeries ? L"Definido" : L"Confiança",
        d.manualSeries ? L"manualmente" : confidenceName(d.cells.confidence),
        !d.manualSeries && d.cells.confidence < Confidence::Medium ? theme::kWarning : theme::kText);
}

void Panel::drawCharge(const PanelData& d, float y) {
    const auto level = chargeLevel(d.snapshot);
    heading(L"CARGA", section_.Get(), kMargin, y, theme::kSecondary);
    text(level ? num(*level * 100, 1) + L" %" : kUnknown, body_.Get(), {kMargin, y - 1, kWidth - kMargin, y + 16},
         theme::kPrimary, DWRITE_TEXT_ALIGNMENT_TRAILING);
    const D2D1_RECT_F bar{kMargin, y + 20, kWidth - kMargin, y + 30};
    fill(bar, theme::kBorder);
    if (level) {
        const uint32_t color = d.snapshot.status.charging ? theme::kInfo : *level < 0.1 ? theme::kWarning : theme::kPrimary;
        fill({bar.left, bar.top, bar.left + (bar.right - bar.left) * static_cast<float>(*level), bar.bottom}, color);
    }
}

void Panel::drawChart(const PanelData& d, float y) {
    const auto& samples = d.history.samples();
    if (samples.empty()) return;
    const float div = 1000.0f * std::max(1, d.cells.series);
    heading(d.cells.series ? L"TENSÃO POR CÉLULA" : L"TENSÃO DO PACK", section_.Get(), kMargin, y, theme::kSecondary);
    text(std::format(L"mín {} · máx {} V", num(d.history.minPackMv() / div, 3), num(d.history.maxPackMv() / div, 3)),
         small_.Get(), {200, y, kWidth - kMargin, y + 16}, theme::kMuted, DWRITE_TEXT_ALIGNMENT_TRAILING);

    const D2D1_RECT_F plot{kMargin + 40, y + 26, kWidth - kMargin, y + 116};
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
        line(plot.left, gy, plot.right, gy, theme::kBorder);
        text(num(v, step < 0.01f ? 3 : 2), small_.Get(), {kMargin, gy - 7, plot.left - 6, gy + 8}, theme::kMuted);
    }
    text(L"há " + duration(span / 1000), small_.Get(), {plot.left, plot.bottom + 3, plot.right, plot.bottom + 19}, theme::kMuted);
    text(L"agora", small_.Get(), {plot.left, plot.bottom + 3, plot.right, plot.bottom + 19}, theme::kMuted,
         DWRITE_TEXT_ALIGNMENT_TRAILING);

    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(d2d_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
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
    brush_->SetColor(D2D1::ColorF(theme::kPrimary));
    target_->DrawGeometry(path.Get(), brush_.Get(), 2);

    const Sample* marked = &samples.back();
    const bool hovering = hover_ && hover_->x >= plot.left && hover_->x <= plot.right && hover_->y >= plot.top - 8 &&
                          hover_->y <= plot.bottom + 20;
    if (hovering) {
        marked = &*std::ranges::min_element(samples, {}, [&](const Sample& s) { return std::abs(px(s.tickMs) - hover_->x); });
        line(px(marked->tickMs), plot.top, px(marked->tickMs), plot.bottom, theme::kMuted);
    }
    const D2D1_POINT_2F dot{px(marked->tickMs), py(marked->packMv / div)};
    brush_->SetColor(D2D1::ColorF(theme::kBg));
    target_->FillEllipse({dot, 6, 6}, brush_.Get());
    brush_->SetColor(D2D1::ColorF(theme::kPrimary));
    target_->FillEllipse({dot, 4, 4}, brush_.Get());

    if (hovering) {
        std::wstring tip = num(marked->packMv / div, 3) + L" V";
        if (marked->rateMw && !d.snapshot.info.relativeUnits) tip += L" · " + num(*marked->rateMw / 1000.0, 1) + L" W";
        tip += L" · há " + duration((end - marked->tickMs) / 1000);
        const float width = tip.size() * 6.4f + 16;
        const float left = std::clamp(dot.x - width / 2, plot.left, plot.right - width);
        const float top = dot.y - plot.top > 34 ? dot.y - 32 : dot.y + 12;
        const D2D1_RECT_F box{left, top, left + width, top + 20};
        fill(box, theme::kCard);
        brush_->SetColor(D2D1::ColorF(theme::kSecondary));
        target_->DrawRectangle(box, brush_.Get());
        text(tip, small_.Get(), {box.left, box.top + 3, box.right, box.bottom}, theme::kText, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void Panel::drawConsumption(const PanelData& d, float y) {
    constexpr float right = kWidth - kMargin, wattsRight = right - 96;
    heading(L"CONSUMO POR PROGRAMA", section_.Get(), kMargin, y, theme::kSecondary);
    line(kMargin, y + 19, right, y + 19, theme::kBorder);
    if (!d.consumption || !d.consumption->ready()) {
        text(d.consumption ? L"Medindo…" : L"n/d: este processador não informa quanto consome.", body_.Get(),
             {kMargin, y + 26, right, y + 46}, theme::kMuted);
        return;
    }
    text(L"último minuto", small_.Get(), {wattsRight - 100, y + 2, wattsRight, y + 18}, theme::kMuted, DWRITE_TEXT_ALIGNMENT_TRAILING);
    text(d.snapshot.status.acOnline ? L"na tomada" : L"na bateria", small_.Get(), {wattsRight, y + 2, right, y + 18},
         theme::kMuted, DWRITE_TEXT_ALIGNMENT_TRAILING);

    struct Part { const wchar_t* label; double mw; uint32_t color; };
    const PowerBreakdown b = d.consumption->breakdown();
    std::vector<Part> parts = {{L"programas", b.programsMw, theme::kPrograms}, {L"chip e memória", b.chipMw, theme::kChip}};
    if (b.otherMw) parts.push_back({L"tela e outros", *b.otherMw, theme::kOther});
    double total = 0;
    for (const Part& p : parts) total += p.mw;

    float x = kMargin, labelX = kMargin;
    const float usable = right - kMargin - 2 * static_cast<float>(parts.size() - 1);
    for (const Part& p : parts) {
        const float width = total > 0 ? usable * static_cast<float>(p.mw / total) : 0;
        fill({x, y + 26, x + width, y + 34}, p.color);
        x += width + 2;
        const std::wstring label = std::format(L"{} {} W", p.label, num(p.mw / 1000, 1));
        fill({labelX, y + 43, labelX + 7, y + 50}, p.color);
        text(label, small_.Get(), {labelX + 12, y + 39, right, y + 54}, theme::kText);
        labelX += 12 + label.size() * 6.2f + 14;
    }

    y += 60;
    const auto apps = d.consumption->top(5);
    for (const AppConsumption& app : apps) {
        if (apps.front().mw > 0)
            fill({kMargin, y - 1, kMargin + (right - kMargin) * static_cast<float>(app.mw / apps.front().mw), y + kRowHeight - 3}, theme::kPrimary, 0.08f);
        text(app.name, body_.Get(), {kMargin + 4, y, wattsRight - 64, y + kRowHeight}, theme::kText);
        text(num(app.mw / 1000, 2) + L" W", body_.Get(), {wattsRight - 64, y, wattsRight, y + kRowHeight}, theme::kPrimary,
             DWRITE_TEXT_ALIGNMENT_TRAILING);
        text(app.mwh < 1000 ? num(app.mwh, app.mwh < 10 ? 1 : 0) + L" mWh" : num(app.mwh / 1000, 2) + L" Wh", body_.Get(),
             {wattsRight, y, right - 4, y + kRowHeight}, theme::kMuted, DWRITE_TEXT_ALIGNMENT_TRAILING);
        y += kRowHeight;
    }
}

void Panel::drawSection(const wchar_t* title, const std::vector<Row>& rows, float x, float y) {
    heading(title, section_.Get(), x, y, theme::kSecondary);
    line(x, y + 19, x + kColumn, y + 19, theme::kBorder);
    y += 24;
    for (const Row& row : rows) {
        text(row.label, body_.Get(), {x, y, x + kColumn, y + kRowHeight}, theme::kMuted);
        // O valor começa depois do rótulo e é cortado com reticências se não couber.
        const float left = x + row.label.size() * 7.1f + 3;
        text(row.value, body_.Get(), {left, y, x + kColumn, y + kRowHeight},
             row.value == kUnknown ? theme::kMuted : row.color, DWRITE_TEXT_ALIGNMENT_TRAILING);
        y += kRowHeight;
    }
}
