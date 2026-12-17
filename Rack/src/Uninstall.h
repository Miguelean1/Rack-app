// Uninstall.h - Desinstalación: quita el programa y su configuración, nunca los archivos
// del usuario. Las carpetas solo se borran con RemoveDirectoryW (o rmdir sin /s), que
// falla si contienen algo: no hay ningún borrado recursivo.
#pragma once
#include "Win32.h"
#include "Autostart.h"
#include "Config.h"
#include "Install.h"
#include "Shortcut.h"
#include <string>

namespace Uninstall {

// Carpeta con los archivos que se han movido a los racks.
inline std::wstring UserFolder() { return Config::DataRoot(FOLDERID_Profile); }

// Tres confirmaciones seguidas; en todas, la respuesta por defecto es "No".
inline bool Confirm(HWND owner) {
    const std::wstring steps[3] = {
        L"Se va a desinstalar Rack de este equipo.\n\n"
        L"Se borrará:\n"
        L"  •  El programa: " + Install::SelfPath() + L"\n"
        L"  •  El inicio con Windows y el acceso directo del menú Inicio\n"
        L"  •  La configuración: colores, nombres y lista de elementos de cada rack\n\n"
        L"¿Quieres continuar?",

        L"Tus archivos no se borrarán.\n\n"
        L"Los que moviste a los racks seguirán en:\n" + UserFolder() + L"\n\n"
        L"Los que añadiste como referencia seguirán en su sitio, pero Rack dejará de "
        L"recordar cuáles eran.\n\n"
        L"¿Quieres continuar?",

        L"Última confirmación: esta acción no se puede deshacer.\n\n"
        L"¿Desinstalar Rack ahora?",
    };
    for (int i = 0; i < 3; ++i) {
        const std::wstring title = L"Desinstalar Rack (" + std::to_wstring(i + 1) + L" de 3)";
        if (MessageBoxW(owner, steps[i].c_str(), title.c_str(),
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
            return false;
    }
    return true;
}

// Un proceso no puede borrar su propio ejecutable: lo hace cmd en cuanto este termina.
// Las rutas viajan en variables de entorno para no tener que escaparlas.
inline bool DeleteSelfOnExit() {
    const std::wstring self = Install::SelfPath();
    wchar_t system[MAX_PATH] = {};
    if (self.empty() || !GetSystemDirectoryW(system, _countof(system))) return false;
    SetEnvironmentVariableW(L"RACK_EXE", self.c_str());
    std::wstring command = L"cmd.exe /d /c \"(for /l %i in (1,1,30) do @if exist \"%RACK_EXE%\" "
                           L"(del /f /q \"%RACK_EXE%\" & ping -n 2 127.0.0.1))";
    if (Install::IsCopy()) { // solo la carpeta propia, nunca la del ejecutable original
        SetEnvironmentVariableW(L"RACK_DIR", Install::Folder().c_str());
        command += L" & rmdir \"%RACK_DIR%\"";
    }
    command += L"\"";

    const std::wstring cmd = std::wstring(system) + L"\\cmd.exe";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(cmd.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, system, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Se llama al final del programa, cuando ya nada puede volver a guardar la configuración.
inline void Run() {
    bool ok = Autostart::Remove();
    ok = Shortcut::Remove() && ok;

    // Carpetas de los racks: solo las vacías, y la que las contiene si también lo queda.
    const Config::RackSettings settings = Config::LoadSettings();
    for (int i = 0; i < 9; ++i) {
        std::wstring folder = Config::RackFolder(i, settings.names[i], false);
        folder.pop_back(); // sin la barra final
        const DWORD attrs = GetFileAttributesW(folder.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT))
            RemoveDirectoryW(folder.c_str());
    }
    const std::wstring user = UserFolder();
    RemoveDirectoryW(user.c_str());

    const std::wstring data = Config::DataRoot(FOLDERID_RoamingAppData);
    const std::wstring ini  = data + L"\\config.ini";
    DeleteFileW(ini.c_str());
    ok = !Config::PathExists(ini) && ok;
    RemoveDirectoryW(data.c_str());

    if (!Install::IsCopy() && Install::HasCopy()) {
        ok = DeleteFileW(Install::CopyPath().c_str()) && ok;
        RemoveDirectoryW(Install::Folder().c_str());
    }

    std::wstring text = ok ? L"Rack se ha desinstalado."
                           : L"Rack se ha desinstalado, pero no se ha podido borrar alguno de "
                             L"sus datos.";
    if (Config::PathExists(user)) text += L"\n\nTus archivos siguen en:\n" + user;
    MessageBoxW(nullptr, text.c_str(), L"Rack",
                MB_OK | MB_SETFOREGROUND | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));

    if (!DeleteSelfOnExit())
        MessageBoxW(nullptr, (L"Borra a mano el programa:\n" + Install::SelfPath()).c_str(),
                    L"Rack", MB_OK | MB_ICONWARNING);
}

} // namespace Uninstall
