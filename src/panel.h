// Painel de detalhes, desenhado com Direct2D.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite_1.h>
#include <wrl/client.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cells.h"
#include "consumption.h"
#include "history.h"
#include "monitor.h"
#include "power.h"
#include "theme.h"

struct PanelData {
    const Snapshot& snapshot;
    const History& history;
    const Consumption* consumption;  // nulo se o processador não informa o consumo
    const PowerState& power;
    CellEstimate cells;
    bool manualSeries = false;
};

class Panel {
public:
    // Tamanho do conteúdo, em DIPs.
    static constexpr float kWidth = 480;
    static constexpr float kHeight = 842;

    // Sem janela, serve para desenhar em outro destino com render().
    explicit Panel(HWND hwnd);

    void setTheme(const Theme& theme);
    void paint(const PanelData& data);
    void render(ID2D1RenderTarget* target, const PanelData& data);
    void resize();
    void releaseTarget();  // devolve a memória do Direct2D enquanto o painel está escondido
    void setHover(std::optional<POINT> clientPx);
    bool isCloseButton(POINT clientPx) const;
    void scroll(float dips);  // só tem efeito se a janela for menor que o conteúdo
    void resetView();
    void toggleBlink() { blink_ = !blink_; }

private:
    struct Row {
        std::wstring label, value;
        uint32_t color;
    };

    bool ensureTarget();
    float scale() const;
    D2D1_POINT_2F toContent(POINT clientPx) const;
    void draw(const PanelData& data);
    void drawHeader(const PanelData& data);
    void drawCloseButton();
    void drawHero(const PanelData& data);
    void drawCharge(const PanelData& data, float y);
    void drawChart(const PanelData& data, float y);
    void drawConsumption(const PanelData& data, float y);
    void drawSection(const wchar_t* title, const std::vector<Row>& rows, float x, float y);

    void fill(const D2D1_RECT_F& r, uint32_t rgb, float alpha = 1);
    void line(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha = 1, float width = 1);
    void text(std::wstring_view s, IDWriteTextFormat* format, const D2D1_RECT_F& r, uint32_t rgb,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    float textWidth(std::wstring_view s, IDWriteTextFormat* format) const;
    float heading(std::wstring_view s, IDWriteTextFormat* format, float x, float y, uint32_t rgb);
    // Ajuste vertical dos textos menores, para a linha de base casar com a do título ao lado.
    float captionLift() const { return theme_->terminal ? 0.0f : 2.0f; }
    void bar(const D2D1_RECT_F& r, uint32_t rgb, float alpha = 1);
    uint32_t cellColor(double volts) const;

    HWND hwnd_;
    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> window_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;  // onde se desenha: a janela ou o destino de render()
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> title_, section_, body_, small_, unit_, hero_;
    const Theme* theme_ = nullptr;

    std::optional<D2D1_POINT_2F> hover_;  // em DIPs, já no espaço do conteúdo
    float scrollY_ = 0;
    bool blink_ = true;
};
