// Painel de detalhes: desenho com Direct2D no tema Matrix.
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

struct PanelData {
    const Snapshot& snapshot;
    const History& history;
    const Consumption* consumption;  // nulo se o processador não informa o consumo
    CellEstimate cells;
    bool manualSeries = false;
};

class Panel {
public:
    // Tamanho do conteúdo, em DIPs.
    static constexpr float kWidth = 480;
    static constexpr float kHeight = 832;

    explicit Panel(HWND hwnd);

    void paint(const PanelData& data);
    void resize();
    void releaseTarget();  // devolve a memória do Direct2D enquanto o painel está escondido
    void setHover(std::optional<POINT> clientPx);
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
    void draw(const PanelData& data);
    void drawHeader(const PanelData& data);
    void drawHero(const PanelData& data);
    void drawCharge(const PanelData& data, float y);
    void drawChart(const PanelData& data, float y);
    void drawConsumption(const PanelData& data, float y);
    void drawSection(const wchar_t* title, const std::vector<Row>& rows, float x, float y);

    void fill(const D2D1_RECT_F& r, uint32_t rgb, float alpha = 1);
    void line(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha = 1, float width = 1);
    void text(std::wstring_view s, IDWriteTextFormat* format, const D2D1_RECT_F& r, uint32_t rgb,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, float alpha = 1);
    float heading(std::wstring_view s, IDWriteTextFormat* format, float x, float y, uint32_t rgb);

    HWND hwnd_;
    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> title_, section_, body_, small_, unit_;

    std::optional<D2D1_POINT_2F> hover_;  // em DIPs, já no espaço do conteúdo
    float scrollY_ = 0;
    bool blink_ = true;
};
