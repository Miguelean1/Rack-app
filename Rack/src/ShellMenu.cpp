#include "ShellMenu.h"
#include <shellapi.h>
#include <shlwapi.h>

namespace {

// Carpeta que contiene `path` y su identificador dentro de ella.
struct ShellRef {
    PIDLIST_ABSOLUTE full   = nullptr;
    IShellFolder*    parent = nullptr;
    PCUITEMID_CHILD  child  = nullptr; // apunta dentro de `full`

    explicit ShellRef(const std::wstring& path) {
        if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &full, 0, nullptr)))
            SHBindToParent(full, IID_PPV_ARGS(&parent), &child);
    }
    ~ShellRef() {
        if (parent) parent->Release();
        CoTaskMemFree(full);
    }
    ShellRef(const ShellRef&) = delete;
    ShellRef& operator=(const ShellRef&) = delete;
    explicit operator bool() const { return parent != nullptr; }

    std::wstring Name(PCUITEMID_CHILD id, SHGDNF flags) const {
        STRRET ret{};
        PWSTR  raw = nullptr;
        std::wstring name;
        if (SUCCEEDED(parent->GetDisplayNameOf(id, flags, &ret)) &&
            SUCCEEDED(StrRetToStrW(&ret, id, &raw)))
            name = raw;
        CoTaskMemFree(raw);
        return name;
    }
};

} // namespace

ShellMenu::~ShellMenu() {
    if (menu3_) menu3_->Release();
    if (menu2_) menu2_->Release();
    if (menu_)  menu_->Release();
}

bool ShellMenu::SetMenu(IContextMenu* menu) {
    menu_ = menu;
    menu_->QueryInterface(IID_PPV_ARGS(&menu2_));
    menu_->QueryInterface(IID_PPV_ARGS(&menu3_));
    return true;
}

bool ShellMenu::LoadItem(HWND owner, const std::wstring& path) {
    const ShellRef ref(path);
    if (!ref) return false;
    IContextMenu* menu = nullptr;
    PCUITEMID_CHILD child = ref.child;
    if (FAILED(ref.parent->GetUIObjectOf(owner, 1, &child, IID_IContextMenu, nullptr,
                                         reinterpret_cast<void**>(&menu))) || !menu)
        return false;
    item_ = true;
    return SetMenu(menu);
}

bool ShellMenu::LoadBackground(HWND owner, const std::wstring& folder) {
    const ShellRef ref(folder);
    if (!ref) return false;
    IShellFolder* self = nullptr;
    if (FAILED(ref.parent->BindToObject(ref.child, nullptr, IID_PPV_ARGS(&self)))) return false;
    IContextMenu* menu = nullptr;
    const HRESULT hr = self->CreateViewObject(owner, IID_PPV_ARGS(&menu));
    self->Release();
    return SUCCEEDED(hr) && menu && SetMenu(menu);
}

bool ShellMenu::AppendTo(HMENU menu) {
    UINT flags = CMF_NORMAL;
    if (item_) flags |= CMF_CANRENAME | CMF_ITEMMENU;
    if (GetKeyState(VK_SHIFT) < 0) flags |= CMF_EXTENDEDVERBS;
    return SUCCEEDED(menu_->QueryContextMenu(menu, static_cast<UINT>(GetMenuItemCount(menu)),
                                             kFirst, kLast, flags));
}

std::wstring ShellMenu::Verb(UINT cmd) const {
    wchar_t verb[128] = {};
    if (FAILED(menu_->GetCommandString(cmd - kFirst, GCS_VERBW, nullptr,
                                       reinterpret_cast<LPSTR>(verb), _countof(verb))))
        return L"";
    verb[_countof(verb) - 1] = L'\0';
    CharLowerW(verb);
    return verb;
}

void ShellMenu::Invoke(HWND owner, UINT cmd, POINT screen) const {
    CMINVOKECOMMANDINFOEX info{};
    info.cbSize   = sizeof(info);
    info.fMask    = CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE;
    if (GetKeyState(VK_SHIFT) < 0)   info.fMask |= CMIC_MASK_SHIFT_DOWN;
    if (GetKeyState(VK_CONTROL) < 0) info.fMask |= CMIC_MASK_CONTROL_DOWN;
    info.hwnd     = owner;
    info.lpVerb   = MAKEINTRESOURCEA(cmd - kFirst);
    info.lpVerbW  = MAKEINTRESOURCEW(cmd - kFirst);
    info.nShow    = SW_SHOWNORMAL;
    info.ptInvoke = screen;
    menu_->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&info));
}

void ShellMenu::Paste(HWND owner, const std::wstring& folder) {
    // El menú de una carpeta vista como elemento sí incluye "paste"; el de su fondo, no.
    ShellMenu shell;
    HMENU menu = CreatePopupMenu();
    if (menu && shell.LoadItem(owner, folder) && shell.AppendTo(menu)) {
        CMINVOKECOMMANDINFO info{};
        info.cbSize = sizeof(info);
        info.hwnd   = owner;
        info.lpVerb = "paste";
        info.nShow  = SW_SHOWNORMAL;
        shell.menu_->InvokeCommand(&info);
    }
    if (menu) DestroyMenu(menu);
}

bool ShellMenu::HandleMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) const {
    switch (msg) {
    case WM_INITMENUPOPUP:
    case WM_DRAWITEM:
    case WM_MEASUREITEM:
        result = msg == WM_INITMENUPOPUP ? 0 : TRUE;
        if (menu3_) return SUCCEEDED(menu3_->HandleMenuMsg2(msg, wp, lp, &result));
        return menu2_ && SUCCEEDED(menu2_->HandleMenuMsg(msg, wp, lp));
    case WM_MENUCHAR:
        return menu3_ && SUCCEEDED(menu3_->HandleMenuMsg2(msg, wp, lp, &result));
    }
    return false;
}

std::wstring ShellMenu::EditableName(const std::wstring& path) {
    const ShellRef ref(path);
    return ref ? ref.Name(ref.child, SHGDN_INFOLDER | SHGDN_FOREDITING) : L"";
}

bool ShellMenu::Rename(HWND owner, const std::wstring& path, const std::wstring& name,
                       std::wstring& newPath) {
    const ShellRef ref(path);
    if (!ref) return false;
    PITEMID_CHILD renamed = nullptr;
    // Si falla, el propio Windows explica el motivo al usuario.
    if (ref.parent->SetNameOf(owner, ref.child, name.c_str(),
                              SHGDN_INFOLDER | SHGDN_FOREDITING, &renamed) != S_OK || !renamed)
        return false;
    newPath = ref.Name(renamed, SHGDN_FORPARSING);
    CoTaskMemFree(renamed);
    return !newPath.empty();
}
