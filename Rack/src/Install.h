// Install.h - Copia fija de Rack para el inicio con Windows.
// El ejecutable original puede estar en Descargas, en un ZIP o en un USB. Al activar el
// inicio automático se copia a una carpeta estable del usuario, y se registra esa copia.
#pragma once
#include "Win32.h"
#include <shlobj.h>
#include <string>

namespace Install {

// Ruta de este ejecutable, o vacío si no se puede obtener.
inline std::wstring SelfPath() {
    std::wstring path(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (len == 0 || len >= path.size()) return L"";
    path.resize(len);
    return path;
}

// %LOCALAPPDATA%\Programs\Rack, o vacío si no se puede obtener.
inline std::wstring Folder() {
    PWSTR raw = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw))) base = raw;
    CoTaskMemFree(raw);
    return base.empty() ? L"" : base + L"\\Programs\\Rack";
}

inline std::wstring CopyPath() {
    const std::wstring folder = Folder();
    return folder.empty() ? L"" : folder + L"\\Rack.exe";
}

inline bool HasCopy() {
    const DWORD attrs = GetFileAttributesW(CopyPath().c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

// true si este proceso es la copia instalada.
inline bool IsCopy() {
    return CompareStringOrdinal(SelfPath().c_str(), -1, CopyPath().c_str(), -1, TRUE) == CSTR_EQUAL;
}

// Versión de un ejecutable (FILEVERSION de app.rc), o 0 si no tiene.
inline ULONGLONG FileVersion(const std::wstring& path) {
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
    if (!size) return 0;
    std::string data(size, '\0');
    VS_FIXEDFILEINFO* info = nullptr;
    UINT len = 0;
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) ||
        !info || len < sizeof(*info))
        return 0;
    return (static_cast<ULONGLONG>(info->dwFileVersionMS) << 32) | info->dwFileVersionLS;
}

inline bool ReadAll(const std::wstring& path, std::string& out) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    DWORD read = 0;
    bool ok = GetFileSizeEx(file, &size) && size.HighPart == 0;
    if (ok) {
        out.resize(size.LowPart);
        ok = ReadFile(file, out.data(), size.LowPart, &read, nullptr) && read == size.LowPart;
    }
    CloseHandle(file);
    return ok;
}

// true si este ejecutable debe sustituir a la copia: es distinto y no es más antiguo.
inline bool ShouldReplaceCopy() {
    const std::wstring self = SelfPath(), copy = CopyPath();
    if (FileVersion(self) < FileVersion(copy)) return false;
    std::string a, b;
    if (!ReadAll(self, a)) return false;
    return !ReadAll(copy, b) || a != b;
}

// Crea o actualiza la copia. Se escribe aparte y se cambia al final, para no dejar
// nunca un ejecutable a medias.
inline bool EnsureCopy() {
    if (IsCopy() || (HasCopy() && !ShouldReplaceCopy())) return true;

    const std::wstring self = SelfPath(), folder = Folder();
    if (self.empty() || folder.empty()) return false;
    const int made = SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    if (made != ERROR_SUCCESS && made != ERROR_ALREADY_EXISTS && made != ERROR_FILE_EXISTS)
        return false;

    const std::wstring copy = CopyPath(), temp = copy + L".new";
    if (!CopyFileW(self.c_str(), temp.c_str(), FALSE)) return false;
    SetFileAttributesW(temp.c_str(), FILE_ATTRIBUTE_NORMAL); // el original podía ser de solo lectura
    if (MoveFileExW(temp.c_str(), copy.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

inline bool LaunchCopy() {
    const std::wstring copy = CopyPath(), folder = Folder();
    std::wstring command = L"\"" + copy + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    // Carpeta de trabajo propia: heredarla impediría, p. ej., expulsar el USB de origen.
    if (!CreateProcessW(copy.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        folder.c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Cierra la instancia abierta y espera a que termine, para poder sustituir su archivo.
inline bool CloseRunning(const wchar_t* windowClass) {
    const HWND hwnd = FindWindowW(windowClass, nullptr);
    if (!hwnd) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process) return false;
    const bool closed = PostMessageW(hwnd, WM_CLOSE, 0, 0) &&
                        WaitForSingleObject(process, 5000) == WAIT_OBJECT_0;
    CloseHandle(process);
    return closed;
}

} // namespace Install
