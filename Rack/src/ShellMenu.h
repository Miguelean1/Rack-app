// ShellMenu.h - Menú contextual del Explorador para un archivo o para el fondo de una carpeta.
#pragma once
#include "Win32.h"
#include <shlobj.h>
#include <string>

class ShellMenu {
public:
    ShellMenu() = default;
    ~ShellMenu();
    ShellMenu(const ShellMenu&) = delete;
    ShellMenu& operator=(const ShellMenu&) = delete;

    bool LoadItem(HWND owner, const std::wstring& path);
    bool LoadBackground(HWND owner, const std::wstring& folder);

    // Añade las opciones al final de `menu`. Con Mayús pulsada incluye las ampliadas.
    bool AppendTo(HMENU menu);
    bool Owns(UINT cmd) const { return cmd >= kFirst && cmd <= kLast; }
    std::wstring Verb(UINT cmd) const;  // nombre interno en minúsculas, o vacío
    void Invoke(HWND owner, UINT cmd, POINT screen) const;

    // Pega en `folder` los archivos del portapapeles: los copia o, si se cortaron, los mueve.
    static bool CanPaste() { return IsClipboardFormatAvailable(CF_HDROP) != FALSE; }
    static void Paste(HWND owner, const std::wstring& folder);

    // Los submenús ("Enviar a", "Nuevo"...) se rellenan y dibujan con estos mensajes,
    // que la ventana dueña debe reenviar mientras el menú está abierto.
    bool HandleMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) const;

    // Cambio de nombre con las reglas del Explorador (extensiones ocultas, avisos...).
    static std::wstring EditableName(const std::wstring& path);
    static bool Rename(HWND owner, const std::wstring& path, const std::wstring& name,
                       std::wstring& newPath);

private:
    static constexpr UINT kFirst = 100;
    static constexpr UINT kLast  = 0x7FFF;

    bool SetMenu(IContextMenu* menu);

    IContextMenu*  menu_  = nullptr;
    IContextMenu2* menu2_ = nullptr;
    IContextMenu3* menu3_ = nullptr;
    bool           item_  = false;
};
