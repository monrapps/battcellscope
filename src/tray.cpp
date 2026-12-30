#include "tray.h"

#include <cstring>

namespace {

int iconSize() {
    const HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    return GetSystemMetricsForDpi(SM_CXSMICON, taskbar ? GetDpiForWindow(taskbar) : GetDpiForSystem());
}

HICON makeIcon(int size, const std::string& text, double level, const IconColors& colors) {
    BITMAPINFO bmi{};
    bmi.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    info.hbmMask = CreateBitmap(size, size, 1, 1, nullptr);
    HICON icon = nullptr;
    if (info.hbmColor && info.hbmMask) {
        const auto px = renderIcon(size, text, level, colors);
        std::memcpy(bits, px.data(), px.size() * sizeof(uint32_t));
        icon = CreateIconIndirect(&info);
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return icon;
}

}  // namespace

Tray::Tray(HWND owner, UINT callbackMessage, UINT id) {
    data_.cbSize = sizeof data_;
    data_.hWnd = owner;
    data_.uID = id;
    data_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data_.uCallbackMessage = callbackMessage;
    data_.uVersion = NOTIFYICON_VERSION_4;
}

Tray::~Tray() {
    Shell_NotifyIconW(NIM_DELETE, &data_);
    if (data_.hIcon) DestroyIcon(data_.hIcon);
}

void Tray::update(const std::string& text, double level, const IconColors& colors, const std::wstring& tip) {
    const int size = iconSize();
    const int pixels = static_cast<int>(level * size + 0.5);  // a barra só muda de pixel em pixel
    const bool sameIcon = size == drawnSize_ && pixels == drawnLevel_ && text == drawnText_ && colors == drawnColors_;
    if (added_ && sameIcon && tip == data_.szTip) return;

    HICON old = nullptr;
    if (!sameIcon) {
        if (const HICON icon = makeIcon(size, text, level, colors)) {
            old = data_.hIcon;
            data_.hIcon = icon;
            drawnText_ = text;
            drawnColors_ = colors;
            drawnSize_ = size;
            drawnLevel_ = pixels;
        }
    }
    wcsncpy_s(data_.szTip, tip.c_str(), _TRUNCATE);
    push();
    if (old) DestroyIcon(old);
}

void Tray::recreate() {
    added_ = false;
    if (data_.hIcon) push();
}

void Tray::push() {
    // O ícone pode já existir mesmo sem sabermos: o Explorer também manda TaskbarCreated
    // quando a escala da tela muda, e NIM_ADD falha enquanto ele estiver lá.
    const bool modified = Shell_NotifyIconW(NIM_MODIFY, &data_);
    if (modified && added_) return;
    // Se falhar (no logon o Explorer pode não estar pronto), a próxima leitura tenta de novo.
    added_ = (modified || Shell_NotifyIconW(NIM_ADD, &data_)) && Shell_NotifyIconW(NIM_SETVERSION, &data_);
}

RECT Tray::rect() const {
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof id;
    id.hWnd = data_.hWnd;
    id.uID = data_.uID;
    RECT r{};
    if (FAILED(Shell_NotifyIconGetRect(&id, &r))) {
        POINT p{};
        GetCursorPos(&p);
        r = {p.x, p.y, p.x, p.y};
    }
    return r;
}
