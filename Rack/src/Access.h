// Access.h - Nombres para lectores de pantalla en ventanas que se dibujan a mano.
#pragma once
#include "Win32.h"
#include <oleacc.h>
#include <string>

namespace Access {

// Valores de oleacc.h: allí solo se declaran, y ninguna biblioteca los define.
inline constexpr GUID kPropServices =
    {0xb5f8350b, 0x0548, 0x48b1, {0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7}};
inline constexpr GUID kPropName =
    {0x608d3df8, 0x8128, 0x4aa7, {0xa4, 0x28, 0xf5, 0x5e, 0x49, 0x26, 0x72, 0x91}};

inline IAccPropServices* Services() {
    IAccPropServices* services = nullptr;
    CoCreateInstance(kPropServices, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&services));
    return services;
}

inline void SetName(HWND hwnd, const std::wstring& name) {
    if (IAccPropServices* services = Services()) {
        services->SetHwndPropStr(hwnd, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF,
                                 kPropName, name.c_str());
        services->Release();
    }
}

// Hay que llamarla antes de destruir una ventana a la que se haya dado nombre.
inline void Clear(HWND hwnd) {
    if (IAccPropServices* services = Services()) {
        const MSAAPROPID props[] = {kPropName};
        services->ClearHwndProps(hwnd, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, props, 1);
        services->Release();
    }
}

// Anuncia el elemento elegido con el teclado dentro de una ventana sin controles propios.
inline void Announce(HWND hwnd, const std::wstring& name) {
    SetName(hwnd, name);
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, hwnd, OBJID_CLIENT, CHILDID_SELF);
}

} // namespace Access
