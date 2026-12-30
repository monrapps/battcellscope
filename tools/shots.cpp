// Desenha o painel com dados de demonstração e salva PNGs, para conferir os temas nos
// estados principais. Não serve para a página da loja, que exige capturas do app instalado.
//
// Uso: battcellscope_shots <pasta de saída>
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>
#include <string>

#include "panel.h"
#include "text.h"

using Microsoft::WRL::ComPtr;

namespace {

ComPtr<IWICImagingFactory> wic;
ComPtr<ID2D1Factory> d2d;

struct Canvas {
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;

    Canvas(UINT width, UINT height, float dpi) {
        wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &bitmap);
        d2d->CreateWicBitmapRenderTarget(bitmap.Get(),
                                         D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(), dpi, dpi), &target);
    }

    bool save(const std::wstring& path) const {
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        UINT w = 0, h = 0;
        bitmap->GetSize(&w, &h);
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        const bool ok = SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
                        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
                        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
                        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
                        SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
                        SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
        std::printf("%s %ls\n", ok ? "ok   " : "FALHA", path.c_str());
        return ok;
    }
};

struct Demo {
    Snapshot snapshot;
    History history;
    Consumption consumption;
    PowerState power{L"Equilibrado", EffectivePowerModeBetterBattery};

    explicit Demo(bool charging, double level = 0.62) {
        constexpr uint32_t design = 65520, full = 63960;
        const int rate = charging ? 41800 : -7400;
        snapshot.present = true;
        snapshot.info = {L"demo", L"BAT-4S-65", L"Demo Cell Co.", L"000000001", L"Li-ion", L"14/03/2026", 29.4, false, design, full, 640, 87};
        double v = charging ? 15800 : 16420;
        uint64_t t = 1000;
        for (int i = 0; i < 560; ++i, t += 10000) {
            v += charging ? 1.9 : -1.1 + 0.55 * std::sin(i * 0.045);
            const int noise = static_cast<int>(16 * std::sin(i * 0.7) + 9 * std::sin(i * 0.23));
            history.add({t, static_cast<int>(v) + noise, rate + noise * 40, charging});
        }
        const Sample& last = history.samples().back();
        snapshot.tickMs = last.tickMs;
        snapshot.status = {charging, charging, !charging, false, static_cast<uint32_t>(full * level), static_cast<uint32_t>(last.packMv), rate};

        struct App { const wchar_t* name; uint64_t cycles; };
        const App apps[] = {{L"msedge", 460}, {L"Teams", 270}, {L"Code", 190}, {L"dwm", 110}, {tr().services, 60}, {L"explorer", 25}};
        for (uint64_t step = 0; step < 90; ++step) {
            EnergyReading r;
            r.tickMs = 1000 + step * 60000;
            r.acOnline = charging;
            r.batteryMw = rate;
            const double hours = static_cast<double>(step) / 60;
            r.packageMwh = 3600 * hours, r.coresMwh = 1900 * hours, r.dramMwh = 620 * hours;
            uint32_t pid = 100;
            for (const App& a : apps) r.processes.push_back({++pid, 1, a.name, a.cycles * step, std::nullopt});
            r.capacityCycles = 1130 * step;
            consumption.add(std::move(r));
        }
    }

    PanelData data() const { return {snapshot, history, &consumption, power, {4, Confidence::High, 15600}, false}; }
};

bool drawAll(const std::wstring& out) {
    const Demo discharging(false), charging(true, 0.47), low(false, 0.06);
    Snapshot critical = low.snapshot;
    critical.status.voltageMv = 13720;
    const PowerState longPlan{L"Plano do departamento de engenharia para notebooks em campo", EffectivePowerModeBatterySaver};

    struct Shot { const wchar_t* name; const Theme& theme; PanelData data; std::optional<POINT> hover; };
    const PanelData lowData{critical, low.history, &low.consumption, longPlan, {4, Confidence::Medium, std::nullopt}, false};
    const Shot shots[] = {
        {L"painel-claro", kLightTheme, discharging.data(), {}},
        {L"painel-escuro", kDarkTheme, discharging.data(), POINT{300, 260}},
        {L"painel-terminal", kTerminalTheme, discharging.data(), {}},
        {L"painel-claro-carregando", kLightTheme, charging.data(), POINT{300, 260}},
        {L"painel-escuro-carregando", kDarkTheme, charging.data(), POINT{454, 24}},
        {L"painel-claro-baixa", kLightTheme, lowData, POINT{454, 24}},
        {L"painel-escuro-baixa", kDarkTheme, lowData, {}},
    };
    constexpr float scale = 2;
    bool ok = true;
    for (const Shot& s : shots) {
        Panel panel(nullptr);
        panel.setTheme(s.theme);
        panel.setHover(s.hover);
        Canvas canvas(static_cast<UINT>(Panel::kWidth * scale), static_cast<UINT>(Panel::kHeight * scale), 96 * scale);
        canvas.target->BeginDraw();
        panel.render(canvas.target.Get(), s.data);
        ok = SUCCEEDED(canvas.target->EndDraw()) && canvas.save(out + s.name + L".png") && ok;
    }
    return ok;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2 || FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()))) {
        std::puts("uso: battcellscope_shots <pasta de saída>");
        return 1;
    }
    const std::wstring out = std::wstring(argv[1]) + L"\\";
    // Uma pasta por idioma, para conferir se os textos cabem nos dois.
    bool ok = true;
    for (const bool portuguese : {true, false}) {
        setLanguage(portuguese, portuguese ? L',' : L'.');
        const std::wstring folder = out + (portuguese ? L"pt\\" : L"en\\");
        CreateDirectoryW(folder.c_str(), nullptr);
        ok = drawAll(folder) && ok;
    }
    return ok ? 0 : 1;
}
