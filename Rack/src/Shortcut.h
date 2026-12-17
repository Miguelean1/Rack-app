// Shortcut.h - Acceso directo a la copia fija en el menú Inicio del usuario.
// Solo se crea al instalar o actualizar: si el usuario lo borra, no reaparece al arrancar.
#pragma once
#include "Win32.h"
#include "Install.h"
#include <shlobj.h>
#include <string>

namespace Shortcut {

constexpr wchar_t kFile[] = L"\\Rack.lnk";

// COM solo mientras haga falta: también se usa antes y después del bucle de mensajes.
class ComScope {
public:
    ComScope() : ok_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {}
    ~ComScope() { if (ok_) CoUninitialize(); }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    bool ok_;
};

inline std::wstring Path() {
    PWSTR raw = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &raw))) base = raw;
    CoTaskMemFree(raw);
    return base.empty() ? L"" : base + kFile;
}

inline bool Exists() {
    const std::wstring path = Path();
    return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// true si el acceso directo abre la copia fija; podría haber otro con el mismo nombre.
inline bool IsOurs() {
    const ComScope com;
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))))
        return false;
    wchar_t target[MAX_PATH] = {};
    IPersistFile* file = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
        if (SUCCEEDED(file->Load(Path().c_str(), STGM_READ)))
            link->GetPath(target, _countof(target), nullptr, 0);
        file->Release();
    }
    link->Release();
    return CompareStringOrdinal(target, -1, Install::CopyPath().c_str(), -1, TRUE) == CSTR_EQUAL;
}

// Lo crea si no hay ninguno con ese nombre.
inline bool Create() {
    if (Exists()) return IsOurs();
    const std::wstring path = Path();
    if (path.empty() || !Install::HasCopy()) return false;
    const ComScope com;
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))))
        return false;
    link->SetPath(Install::CopyPath().c_str());
    link->SetWorkingDirectory(Install::Folder().c_str());
    link->SetDescription(L"Organiza archivos y carpetas en racks");
    bool ok = false;
    IPersistFile* file = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
        ok = SUCCEEDED(file->Save(path.c_str(), TRUE));
        file->Release();
    }
    link->Release();
    return ok;
}

// true si no queda ningún acceso directo a la copia.
inline bool Remove() {
    return !Exists() || !IsOurs() || DeleteFileW(Path().c_str());
}

} // namespace Shortcut
