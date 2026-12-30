// Ícone na área de notificação, com o valor desenhado no próprio ícone.
#pragma once
#include <windows.h>
#include <shellapi.h>

#include <string>

#include "segments.h"

class Tray {
public:
    // O Windows usa o id para lembrar onde o usuário colocou o ícone. Nas mensagens ele vem em
    // HIWORD(lParam).
    Tray(HWND owner, UINT callbackMessage, UINT id);
    ~Tray();
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;

    void update(const std::string& text, double level, const IconColors& colors, const std::wstring& tip);
    void recreate();  // o Explorer reiniciou e esqueceu os ícones
    RECT rect() const;

private:
    void push();

    NOTIFYICONDATAW data_{};
    bool added_ = false;
    // O que o ícone atual mostra, para não redesenhar à toa.
    std::string drawnText_;
    IconColors drawnColors_;
    int drawnSize_ = 0, drawnLevel_ = 0;
};
