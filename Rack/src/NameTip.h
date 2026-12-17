// NameTip.h - Etiqueta flotante con el nombre completo de un rack.
#pragma once
#include "Win32.h"

class NameTip {
public:
    NameTip() = default;
    ~NameTip();
    NameTip(const NameTip&) = delete;
    NameTip& operator=(const NameTip&) = delete;

    // Muestra el texto centrado encima de `anchor` (coordenadas de pantalla), o
    // debajo si no hay sitio. No recibe ratón ni foco.
    void Show(const wchar_t* text, const RECT& anchor, UINT dpi, COLORREF accent);
    void Hide();

private:
    HWND hwnd_ = nullptr;
};
