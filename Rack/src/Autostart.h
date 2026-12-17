// Autostart.h - Inicio automático con la sesión de Windows.
// El registro es la única fuente de verdad: no se duplica el estado en config.ini.
#pragma once
#include "Win32.h"
#include "Install.h"
#include "Shortcut.h"
#include <string>

namespace Autostart {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Aquí anota Windows las entradas desactivadas desde el Administrador de tareas.
constexpr wchar_t kApprovedKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t kValue[] = L"Rack";

// Siempre se registra la copia fija, no el ejecutable que abrió el usuario.
inline std::wstring Command() {
    const std::wstring path = Install::CopyPath();
    return path.empty() ? L"" : L"\"" + path + L"\"";
}

// Orden registrada, o vacío si no hay ninguna.
inline std::wstring Registered() {
    std::wstring value(32768, L'\0');
    DWORD bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValue, RRF_RT_REG_SZ, nullptr,
                     value.data(), &bytes) != ERROR_SUCCESS)
        return L"";
    return value.c_str();
}

// true si el usuario ha desactivado la entrada desde el Administrador de tareas.
inline bool IsBlocked() {
    // El primer byte es impar cuando la entrada está desactivada.
    BYTE  state[64] = {};
    DWORD size = sizeof(state);
    return RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kValue, RRF_RT_REG_BINARY,
                        nullptr, state, &size) == ERROR_SUCCESS &&
           size > 0 && (state[0] & 1) != 0;
}

// true solo si Windows va a iniciar la copia fija y esta existe.
inline bool IsEnabled() {
    const std::wstring command = Command();
    return !command.empty() && lstrcmpiW(Registered().c_str(), command.c_str()) == 0 &&
           Install::HasCopy() && !IsBlocked();
}

inline bool SetEnabled(bool enabled) {
    if (!enabled) {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValue);
        return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }
    const std::wstring command = Command();
    if (command.empty() || !Install::EnsureCopy()) return false;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kValue, REG_SZ, command.c_str(),
                        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
        return false;
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValue);
    Shortcut::Create(); // es una comodidad: si falla, el inicio automático sigue valiendo
    return IsEnabled();
}

// Borra todo rastro del registro, incluida la marca del Administrador de tareas.
inline bool Remove() {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValue);
    return SetEnabled(false);
}

// Las versiones anteriores registraban el ejecutable original: pasa esa entrada a la copia.
inline void MigrateOldEntry() {
    const std::wstring value = Registered();
    if (!value.empty() && !IsEnabled() && !IsBlocked()) SetEnabled(true);
}

} // namespace Autostart
