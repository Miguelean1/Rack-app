// Trash.h - Envío de archivos a la papelera de Windows.
// Rack nunca borra nada por su cuenta: de vaciar la papelera se encarga el usuario.
#pragma once
#include "Win32.h"
#include "Config.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <string>
#include <vector>

namespace Trash {

// Rutas de los archivos arrastrados.
inline std::vector<std::wstring> Paths(IDataObject* data) {
    std::vector<std::wstring> paths;
    FORMATETC fmt = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM stg{};
    if (FAILED(data->GetData(&fmt, &stg))) return paths;
    if (const HDROP drop = static_cast<HDROP>(GlobalLock(stg.hGlobal))) {
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            const UINT len = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(len + 1, L'\0');
            DragQueryFileW(drop, i, path.data(), len + 1);
            path.resize(len);
            if (!path.empty()) paths.push_back(std::move(path));
        }
        GlobalUnlock(stg.hGlobal);
    }
    ReleaseStgMedium(&stg);
    return paths;
}

inline std::wstring List(const std::vector<std::wstring>& paths) {
    constexpr size_t kMaxListed = 8;
    std::wstring text;
    for (size_t i = 0; i < paths.size() && i < kMaxListed; ++i)
        text += L"\n  •  " + paths[i].substr(paths[i].find_last_of(L"\\/") + 1);
    if (paths.size() > kMaxListed)
        text += L"\n  …y " + std::to_wstring(paths.size() - kMaxListed) + L" más";
    return text;
}

// `reference`: en el rack solo había una referencia, y lo que se tira es el original.
inline bool Confirm(HWND owner, const std::vector<std::wstring>& paths, bool reference) {
    const bool one = paths.size() == 1;
    std::wstring text = one ? L"¿Enviar este elemento a la papelera?\n"
                            : L"¿Enviar estos " + std::to_wstring(paths.size()) +
                              L" elementos a la papelera?\n";
    text += List(paths);
    if (reference)
        text += L"\n\nEl rack solo guardaba una referencia: se enviará el archivo original, "
                L"que está en:\n" + paths[0];
    text += one ? L"\n\nPodrás recuperarlo desde la papelera mientras no la vacíes."
                : L"\n\nPodrás recuperarlos desde la papelera mientras no la vacíes.";
    return MessageBoxW(owner, text.c_str(), L"Rack – Papelera",
                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_SETFOREGROUND |
                       MB_TOPMOST) == IDYES;
}

// Impide los borrados definitivos: Windows dice de cada elemento si va a ir a la papelera, y
// en las unidades que no tienen (de red, muchos USB) lo eliminaría sin avisar.
class RecycleOnly : public IFileOperationProgressSink {
public:
    bool refused = false; // Windows lo habría borrado definitivamente

    ULONG   STDMETHODCALLTYPE AddRef()  override { return 2; } // vive en la pila
    ULONG   STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        const bool known = riid == IID_IUnknown || riid == __uuidof(IFileOperationProgressSink);
        *ppv = known ? this : nullptr;
        return known ? S_OK : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem*) override {
        if (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) return S_OK;
        refused = true;
        return E_ABORT;
    }

    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem*, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};

enum class Result { Sent, Refused, Cancelled, Failed };

inline Result SendOne(HWND owner, const std::wstring& path) {
    IShellItem* item = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))))
        return Result::Failed;
    IFileOperation* op = nullptr;
    RecycleOnly guard;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&op));
    BOOL aborted = FALSE;
    if (SUCCEEDED(hr)) {
        // Si no cabe en la papelera, Windows pregunta antes de borrarlo (WANTNUKEWARNING).
        hr = op->SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING);
        if (SUCCEEDED(hr)) hr = op->SetOwnerWindow(owner);
        if (SUCCEEDED(hr)) hr = op->DeleteItem(item, &guard); // sin el filtro no se continúa
        if (SUCCEEDED(hr)) {
            hr = op->PerformOperations();
            op->GetAnyOperationsAborted(&aborted);
        }
        op->Release();
    }
    item->Release();
    if (guard.refused) return Result::Refused;
    if (!Config::PathExists(path)) return Result::Sent;
    return aborted || hr == HRESULT_FROM_WIN32(ERROR_CANCELLED) ? Result::Cancelled : Result::Failed;
}

inline void Send(HWND owner, const std::vector<std::wstring>& paths) {
    std::vector<std::wstring> refused, failed;
    for (const auto& path : paths) {
        const Result result = SendOne(owner, path);
        if (result == Result::Cancelled) break;
        if (result == Result::Refused) refused.push_back(path);
        if (result == Result::Failed)  failed.push_back(path);
    }
    if (refused.empty() && failed.empty()) return;

    std::wstring text;
    if (!refused.empty())
        text = L"La unidad de estos elementos no tiene papelera, y Rack no borra nada "
               L"definitivamente:\n" + List(refused);
    if (!failed.empty())
        text += (text.empty() ? L"" : L"\n\n") +
                std::wstring(L"No se ha podido enviar a la papelera:\n") + List(failed);
    text += L"\n\nSiguen en su ubicación original.";
    MessageBoxW(owner, text.c_str(), L"Rack – Papelera",
                MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
}

} // namespace Trash
