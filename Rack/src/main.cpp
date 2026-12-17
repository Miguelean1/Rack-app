// main.cpp - Punto de entrada de Rack.
#include "Win32.h"
#include "Autostart.h"
#include "ButtonWindow.h"
#include "Config.h"
#include "Install.h"
#include "Shortcut.h"
#include "Uninstall.h"

#ifdef _MSC_VER
#pragma comment(lib, "gdiplus.lib")
#endif

namespace {

constexpr wchar_t kMutexName[] = L"Local\\Rack.SingleInstance";

void ShowRunning() {
    const HWND hwnd = FindWindowW(ButtonWindow::kClassName, nullptr);
    if (!hwnd) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    AllowSetForegroundWindow(pid);
    PostMessageW(hwnd, ButtonWindow::kMsgActivate, 0, 0);
}

void WarnUpdateFailed() {
    MessageBoxW(nullptr, L"No se ha podido actualizar Rack.\n\n"
                         L"Ciérralo con clic derecho \u2192 Salir y vuelve a abrir la versión nueva.",
                L"Rack", MB_OK | MB_ICONWARNING);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!mutex) return 0;
    const bool running = GetLastError() == ERROR_ALREADY_EXISTS;

    // Si Rack ya está instalado y se abre otro ejecutable, este solo actualiza la
    // copia (si procede) y le cede el paso.
    if (!Install::IsCopy() && Install::HasCopy()) {
        const bool update = Install::ShouldReplaceCopy();
        if (running && !update) {
            ShowRunning();
            CloseHandle(mutex);
            return 0;
        }
        if (running && !Install::CloseRunning(ButtonWindow::kClassName)) {
            CloseHandle(mutex);
            WarnUpdateFailed();
            return 1;
        }
        if (update) {
            if (Install::EnsureCopy()) Shortcut::Create();
            else WarnUpdateFailed();
        }

        CloseHandle(mutex); // la copia necesita encontrarlo libre
        if (Install::LaunchCopy()) return 0;

        // No se ha podido abrir la copia: seguir con este ejecutable.
        mutex = CreateMutexW(nullptr, TRUE, kMutexName);
        if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
            if (mutex) CloseHandle(mutex);
            return 0;
        }
    } else if (running) {
        // Instancia única: si ya hay una abierta, solo se trae su botón al frente.
        ShowRunning();
        CloseHandle(mutex);
        return 0;
    }

    Config::MigrateLegacyData();
    Config::EnsureUnicodeIni();
    Autostart::MigrateOldEntry();

    OleInitialize(nullptr);

    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr) != Gdiplus::Ok) {
        CloseHandle(mutex);
        return 1;
    }

    int  exitCode  = 1;
    bool uninstall = false;
    {
        ButtonWindow button;
        if (button.Create(instance, POINT{120, 120})) {
            button.Show();

            // El programa pasa casi todo el tiempo dormido aquí, sin gastar CPU.
            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                // Tab, Intro y Esc en la ventana de opciones.
                const HWND options = button.OptionsHandle();
                if (options && IsWindow(options) && IsDialogMessageW(options, &msg)) continue;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            exitCode  = static_cast<int>(msg.wParam);
            uninstall = button.UninstallRequested();
        }
    }   // el botón se destruye antes de apagar GDI+

    Gdiplus::GdiplusShutdown(gdiplusToken);
    OleUninitialize();
    if (uninstall) Uninstall::Run();
    CloseHandle(mutex);
    return exitCode;
}
