#pragma once
#include "Win32.h"
#include <shlobj.h>
#include <cwctype>
#include <map>
#include <string>
#include <vector>

namespace Config {

// ---------------------------------------------------------------------------
// Rutas
// ---------------------------------------------------------------------------

inline std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    std::wstring base = L".";
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) base = raw;
    CoTaskMemFree(raw);
    return base;
}

// Nombre de las carpetas de datos antes de que la aplicación se llamara Rack.
// Solo se usa para conservar los datos de quien viene de una versión anterior.
constexpr wchar_t kLegacyDir[] = L"\\DeskPetal";

inline bool PathExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Carpeta de datos dentro de `id`. Mientras la antigua no se haya podido migrar
// (ver MigrateLegacyData) se sigue usando, para no perder de vista su contenido.
inline std::wstring DataRoot(REFKNOWNFOLDERID id) {
    const std::wstring base   = KnownFolder(id);
    const std::wstring root   = base + L"\\Rack";
    const std::wstring legacy = base + kLegacyDir;
    return !PathExists(root) && PathExists(legacy) ? legacy : root;
}

inline std::wstring IniPath() {
    const std::wstring root = DataRoot(FOLDERID_RoamingAppData);
    CreateDirectoryW(root.c_str(), nullptr);
    return root + L"\\config.ini";
}

// Windows solo guarda Unicode en un INI que ya empiece por la marca UTF-16; si no, cambia
// por "?" lo que no quepa en la página de códigos del equipo. Crea el archivo con la marca
// o convierte el de una versión anterior. Se llama al arrancar, antes de leer nada.
inline void EnsureUnicodeIni() {
    const std::wstring ini = IniPath();
    std::string bytes;
    HANDLE file = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        bytes.resize(GetFileSize(file, nullptr));
        DWORD read = 0;
        const bool ok = ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read,
                                 nullptr) && read == bytes.size();
        CloseHandle(file);
        if (!ok || (bytes.size() >= 2 && bytes[0] == '\xFF' && bytes[1] == '\xFE')) return;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        return;
    }

    std::wstring text(1, L'\xFEFF');
    if (!bytes.empty()) {
        const int size = static_cast<int>(bytes.size());
        const int len  = MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, nullptr, 0);
        if (len <= 0) return;
        text.resize(1 + static_cast<size_t>(len));
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, text.data() + 1, len);
    }
    // Se escribe aparte y se cambia al final, para no dejar la configuración a medias.
    const std::wstring temp = ini + L".new";
    file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    const DWORD total = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    DWORD written = 0;
    const bool ok = WriteFile(file, text.data(), total, &written, nullptr) && written == total;
    CloseHandle(file);
    if (!ok || !MoveFileExW(temp.c_str(), ini.c_str(), MOVEFILE_REPLACE_EXISTING))
        DeleteFileW(temp.c_str());
}

// Devuelve la carpeta física del sector N (creándola si create=true).
// Si name no está vacío, la carpeta se llama "RackN-name\".
inline std::wstring RackFolder(int sector,
                                 const wchar_t* name = nullptr,
                                 bool create = true) {
    std::wstring root = DataRoot(FOLDERID_Profile);
    if (create) CreateDirectoryW(root.c_str(), nullptr);

    wchar_t sub[64] = {};
    wsprintfW(sub, L"\\Rack%d", sector + 1);
    root += sub;
    if (name && name[0]) {
        root += L"-";
        root += name;
    }
    if (create) CreateDirectoryW(root.c_str(), nullptr);
    return root + L"\\";
}

// ---------------------------------------------------------------------------
// Ítems por sector (rutas de accesos directos)
// ---------------------------------------------------------------------------

// Lee la sección entera de una vez. Solo devuelve las claves que existen de verdad: un Count
// dañado no puede reservar memoria ni alargar la lectura. Si es negativo no dice nada útil, y
// se recupera todo lo que haya.
inline std::vector<std::wstring> LoadSector(int sector) {
    const std::wstring ini = IniPath();
    const std::wstring sec = L"Sector" + std::to_wstring(sector);

    std::vector<wchar_t> data(32768);
    for (;;) {
        const DWORD size = static_cast<DWORD>(data.size());
        // Si no cabe, devuelve el tamaño menos 2.
        if (GetPrivateProfileSectionW(sec.c_str(), data.data(), size, ini.c_str()) < size - 2) break;
        data.resize(data.size() * 2);
    }

    int count = 0;
    std::map<int, std::wstring> items; // por número, sea cual sea su orden en el archivo
    for (const wchar_t* line = data.data(); *line; line += wcslen(line) + 1) {
        const wchar_t* eq = wcschr(line, L'=');
        if (!eq) continue;
        if (_wcsnicmp(line, L"Count", 5) == 0) {
            count = _wtoi(eq + 1);
        } else if (_wcsnicmp(line, L"Item", 4) == 0 && iswdigit(line[4]) && eq[1]) {
            items.emplace(_wtoi(line + 4), eq + 1);
        }
    }

    std::vector<std::wstring> out;
    for (auto& [index, path] : items)
        if (count < 0 || index < count) out.push_back(std::move(path));
    return out;
}

// Sustituye la sección entera: se escribe una sola vez y no quedan en el archivo las rutas de
// lo que se ha quitado.
inline void SaveSector(int sector, const std::vector<std::wstring>& paths) {
    std::wstring data = L"Count=" + std::to_wstring(paths.size());
    data += L'\0';
    for (size_t i = 0; i < paths.size(); ++i) {
        data += L"Item" + std::to_wstring(i) + L"=" + paths[i];
        data += L'\0';
    }
    data += L'\0';
    WritePrivateProfileSectionW((L"Sector" + std::to_wstring(sector)).c_str(), data.c_str(),
                                IniPath().c_str());
}

// ---------------------------------------------------------------------------
// Configuración global (recuento, colores, nombres de racks)
// ---------------------------------------------------------------------------

// Colores iniciales de los racks, y paleta "Original" de las opciones: lomos de libro.
inline constexpr COLORREF kDefaultColors[9] = {
    RGB(184,  78,  54), RGB(214, 164,  60), RGB( 52, 112,  84), // teja, mostaza, verde botella
    RGB( 58,  88, 132), RGB(124,  72, 100), RGB(206, 190, 156), // azul tinta, ciruela, crudo
    RGB( 42, 114, 122), RGB(146,  98,  60), RGB(100, 110, 118), // petróleo, cuero, pizarra
};

struct RackSettings {
    int      count = 4;
    int      size  = 1;        // tamaño del botón: 0 pequeño, 1 mediano, 2 grande
    bool     onTop    = false; // superpuesto a las demás ventanas; si no, fijado al escritorio
    bool     numbered = false; // muestra el número sobre cada rack
    bool     matte    = false; // colores opacos y menos saturados
    int      trash = -1;       // rack que envía a la papelera lo que se suelte en él; -1 = ninguno
    COLORREF colors[9];
    wchar_t  names[9][64];

    RackSettings() {
        for (int i = 0; i < 9; ++i) colors[i] = kDefaultColors[i];
        for (int i = 0; i < 9; ++i) names[i][0] = L'\0';
    }
};

// El nombre forma parte del de la carpeta: quita los caracteres que Windows no admite
// y los espacios o puntos sobrantes.
inline std::wstring SanitizeName(const std::wstring& name) {
    std::wstring out;
    for (wchar_t ch : name)
        if (ch >= 32 && !wcschr(L"\\/:*?\"<>|", ch)) out += ch;
    const size_t first = out.find_first_not_of(L' ');
    if (first == std::wstring::npos) return L"";
    const size_t last = out.find_last_not_of(L" .");
    return last == std::wstring::npos || last < first ? L"" : out.substr(first, last - first + 1);
}

inline RackSettings LoadSettings() {
    const std::wstring ini = IniPath();
    RackSettings s;

    wchar_t buf[16] = {};
    GetPrivateProfileStringW(L"Settings", L"Count", L"4", buf, _countof(buf), ini.c_str());
    const int cnt = _wtoi(buf);
    if (cnt >= 3 && cnt <= 9) s.count = cnt;
    const int size = static_cast<int>(GetPrivateProfileIntW(L"Settings", L"Size", s.size, ini.c_str()));
    if (size >= 0 && size <= 2) s.size = size;
    s.onTop = GetPrivateProfileIntW(L"Settings", L"OnTop", 0, ini.c_str()) != 0;
    s.numbered = GetPrivateProfileIntW(L"Settings", L"Numbered", 0, ini.c_str()) != 0;
    s.matte = GetPrivateProfileIntW(L"Settings", L"Matte", 0, ini.c_str()) != 0;
    const int trash = static_cast<int>(GetPrivateProfileIntW(L"Settings", L"Trash", 0, ini.c_str())) - 1; // se guarda desde 1; 0 = ninguno
    if (trash >= 0 && trash < s.count) s.trash = trash;

    for (int i = 0; i < 9; ++i) {
        wchar_t key[16];

        wsprintfW(key, L"Color%d", i);
        wchar_t cbuf[16] = {};
        GetPrivateProfileStringW(L"Settings", key, L"", cbuf, _countof(cbuf), ini.c_str());
        if (cbuf[0]) s.colors[i] = static_cast<COLORREF>(_wtol(cbuf));

        wsprintfW(key, L"Name%d", i);
        GetPrivateProfileStringW(L"Settings", key, L"", s.names[i], 64, ini.c_str());
        // Forma parte de una ruta: un INI manipulado no debe sacarla de la carpeta de Rack.
        wcscpy_s(s.names[i], SanitizeName(s.names[i]).c_str());
    }
    return s;
}

inline void SaveSettings(const RackSettings& s) {
    const std::wstring ini = IniPath();
    wchar_t buf[32];

    wsprintfW(buf, L"%d", s.count);
    WritePrivateProfileStringW(L"Settings", L"Count", buf, ini.c_str());
    wsprintfW(buf, L"%d", s.size);
    WritePrivateProfileStringW(L"Settings", L"Size", buf, ini.c_str());
    WritePrivateProfileStringW(L"Settings", L"OnTop", s.onTop ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"Settings", L"Numbered", s.numbered ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"Settings", L"Matte", s.matte ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"Settings", L"Trash", std::to_wstring(s.trash + 1).c_str(), ini.c_str());

    for (int i = 0; i < 9; ++i) {
        wchar_t key[16];

        wsprintfW(key, L"Color%d", i);
        wsprintfW(buf, L"%ld", static_cast<long>(s.colors[i]));
        WritePrivateProfileStringW(L"Settings", key, buf, ini.c_str());

        wsprintfW(key, L"Name%d", i);
        WritePrivateProfileStringW(L"Settings", key, s.names[i], ini.c_str());
    }
}

// Paleta "Personalizada" de las opciones. Va aparte de los colores de los racks, para
// conservarla mientras se usa otra. Devuelve false si el usuario aún no tiene ninguna.
inline bool LoadCustomPalette(COLORREF (&colors)[9]) {
    const std::wstring ini = IniPath();
    COLORREF loaded[9];
    for (int i = 0; i < 9; ++i) {
        wchar_t buf[16] = {};
        GetPrivateProfileStringW(L"CustomPalette", (L"Color" + std::to_wstring(i)).c_str(), L"",
                                 buf, _countof(buf), ini.c_str());
        if (!buf[0]) return false;
        loaded[i] = static_cast<COLORREF>(_wtol(buf)) & 0xFFFFFF;
    }
    std::copy(loaded, loaded + 9, colors);
    return true;
}

inline void SaveCustomPalette(const COLORREF (&colors)[9]) {
    const std::wstring ini = IniPath();
    for (int i = 0; i < 9; ++i)
        WritePrivateProfileStringW(L"CustomPalette", (L"Color" + std::to_wstring(i)).c_str(),
                                   std::to_wstring(colors[i]).c_str(), ini.c_str());
}

// Última posición del botón, en píxeles de pantalla. Devuelve false si no hay ninguna.
inline bool LoadPosition(POINT& pos) {
    const std::wstring ini = IniPath();
    wchar_t x[16] = {}, y[16] = {};
    GetPrivateProfileStringW(L"Settings", L"PosX", L"", x, _countof(x), ini.c_str());
    GetPrivateProfileStringW(L"Settings", L"PosY", L"", y, _countof(y), ini.c_str());
    if (!x[0] || !y[0]) return false;
    pos = {_wtoi(x), _wtoi(y)};
    return true;
}

inline void SavePosition(POINT pos) {
    const std::wstring ini = IniPath();
    WritePrivateProfileStringW(L"Settings", L"PosX", std::to_wstring(pos.x).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Settings", L"PosY", std::to_wstring(pos.y).c_str(), ini.c_str());
}

// Actualiza las rutas guardadas de un sector que empiezan por `oldPrefix`.
inline void ReplacePathPrefix(int sector, const std::wstring& oldPrefix,
                              const std::wstring& newPrefix) {
    auto paths = LoadSector(sector);
    bool changed = false;
    for (auto& p : paths) {
        if (p.compare(0, oldPrefix.size(), oldPrefix) == 0) {
            p = newPrefix + p.substr(oldPrefix.size());
            changed = true;
        }
    }
    if (changed) SaveSector(sector, paths);
}

// Renombra la carpeta física de un sector y actualiza las rutas en el INI.
// Si la carpeta no se puede renombrar devuelve false y no cambia nada.
inline bool RenameRackFolder(int sector,
                              const wchar_t* oldName,
                              const wchar_t* newName) {
    if (wcscmp(oldName, newName) == 0) return true;

    std::wstring oldF = RackFolder(sector, oldName, false);
    std::wstring newF = RackFolder(sector, newName, false);

    // Quita la barra final para MoveFileExW
    if (!oldF.empty() && oldF.back() == L'\\') oldF.pop_back();
    if (!newF.empty() && newF.back() == L'\\') newF.pop_back();

    if (oldF == newF) return true;

    if (GetFileAttributesW(oldF.c_str()) != INVALID_FILE_ATTRIBUTES &&
        !MoveFileExW(oldF.c_str(), newF.c_str(), 0)) {
        return false;
    }

    ReplacePathPrefix(sector, oldF + L"\\", newF + L"\\");
    return true;
}

// Pasa a las carpetas "Rack" los datos guardados con el nombre anterior. Se llama al
// arrancar, antes de leer la configuración. Si una carpeta no se puede mover (p. ej.,
// por un archivo abierto), DataRoot la sigue usando y se reintenta en el próximo inicio.
inline void MigrateLegacyData() {
    for (const KNOWNFOLDERID& id : {FOLDERID_RoamingAppData, FOLDERID_Profile}) {
        const std::wstring base   = KnownFolder(id);
        const std::wstring root   = base + L"\\Rack";
        const std::wstring legacy = base + kLegacyDir;
        if (!PathExists(root) && PathExists(legacy))
            MoveFileExW(legacy.c_str(), root.c_str(), 0);
    }

    // Se comprueba en cada inicio por si uno anterior se interrumpió a medias.
    const std::wstring base   = KnownFolder(FOLDERID_Profile);
    const std::wstring legacy = base + kLegacyDir;
    if (!PathExists(legacy)) {
        for (int i = 0; i < 9; ++i)
            ReplacePathPrefix(i, legacy + L"\\", base + L"\\Rack\\");
    }
}

} // namespace Config
