#pragma once
#include "Win32.h"
#include "Config.h"

class ButtonWindow; // forward declaration

class OptionsWindow {
public:
    // Crea y muestra la ventana de opciones. Devuelve su HWND (o nullptr si falla).
    // La ventana se autoelimina al cerrarse.
    static HWND Open(HINSTANCE instance,
                     ButtonWindow* owner,
                     const Config::RackSettings& current);

    // Refleja en la ventana abierta un nombre cambiado desde el propio rack.
    static void SyncName(HWND options, int sector, const wchar_t* name) {
        SetDlgItemTextW(options, IDC_NAME_BASE + sector, name);
    }

private:
    // Totalmente privado: solo se instancia con new desde Open().
    OptionsWindow() = default;
    ~OptionsWindow();

    bool Create(HINSTANCE instance, ButtonWindow* owner,
                const Config::RackSettings& current);
    void CreateControls();
    void CreateFonts();
    HWND AddButton(int id, const wchar_t* text, DWORD type = BS_OWNERDRAW, bool group = true);
    std::wstring Label(int id) const;  // texto visible; el de la ventana es más descriptivo
    void SyncStates();                 // marca los controles según los ajustes
    void PaintWindow(HDC hdc);
    void DrawButton(const DRAWITEMSTRUCT& dis);
    RECT FieldRect(int sector) const;  // recuadro del campo de nombre
    int  RowsHeight() const;
    void UpdateForCount(int count);
    void InvalidateColorBtn(int sector);
    void ToggleTrash(int sector);
    void OnColorButton(int sector);
    void ApplyPalette(int index);
    const COLORREF* PaletteColors(int index) const; // nullptr: la personalizada, sin crear
    int  SelectedPalette() const;                   // la que coincide con los colores, o -1
    bool ConfirmReplaceCustom();
    void OnApply();
    void OnUninstall();
    bool ConfirmHiddenRacks();
    std::wstring RackName(int sector) const; // el escrito en su campo, o "Rack N"
    bool CheckTrash(int sector);             // avisa y devuelve false si no puede ser papelera

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK ButtonProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT HandleMessage(UINT, WPARAM, LPARAM);

    // Escala un valor DIP al DPI actual de la ventana.
    int S(int dip) const { return MulDiv(dip, static_cast<int>(dpi_), 96); }

    // IDs de controles
    static constexpr int IDC_COUNT_BASE   = 300; // 300..306 → recuentos 3..9
    static constexpr int IDC_COLOR_BASE   = 310; // 310..318 → sectores 0..8
    static constexpr int IDC_NAME_BASE    = 320; // 320..328 → sectores 0..8
    static constexpr int IDC_PAL_BASE     = 340; // 340..344 → paletas; la última, la personalizada
    static constexpr int IDC_NUMBERED     = 350; // casilla "Numerar racks"
    static constexpr int IDC_AUTOSTART    = 351; // casilla "Iniciar con Windows"
    static constexpr int IDC_MATTE        = 352; // casilla "Mate"
    static constexpr int IDC_SIZE_BASE    = 360; // 360..362 → pequeño, mediano, grande
    static constexpr int IDC_MODE_BASE    = 370; // 370 fijado al escritorio, 371 superpuesto
    static constexpr int IDC_TRASH_BASE   = 380; // 380..388 → usar el rack como papelera
    static constexpr int IDC_APPLY        = 400;
    static constexpr int IDC_CANCEL       = 401;
    static constexpr int IDC_UNINSTALL    = 402;

    HWND hwnd_       = nullptr;
    HWND countBtns_[7]   = {};   // para recuentos 3..9
    HWND sizeBtns_[3]    = {};
    HWND modeBtns_[2]    = {};
    HWND colorBtns_[9]   = {};
    HWND nameEdits_[9]   = {};
    HWND trashBtns_[9]   = {};
    HWND palBtns_[5]     = {};
    HWND numberedBtn_ = nullptr;
    HWND matteBtn_ = nullptr;
    HWND autostartBtn_ = nullptr;
    HWND applyBtn_   = nullptr;
    HWND cancelBtn_  = nullptr;
    HWND uninstallBtn_ = nullptr;

    HWND   hoverBtn_ = nullptr;
    HWND   lastFocus_ = nullptr; // para recuperar el foco al volver a la ventana
    bool   restoringFocus_ = false;
    HFONT  font_     = nullptr;
    HFONT  fontBold_ = nullptr;
    HBRUSH fieldBr_  = nullptr;

    HINSTANCE     instance_ = nullptr;
    ButtonWindow* owner_    = nullptr;
    UINT          dpi_      = 96;
    int           selCount_ = 4;
    Config::RackSettings settings_;
    bool          autostart_ = false;

    // Paleta personalizada: se forma al cambiar el color de un rack y se guarda al aplicar.
    COLORREF      custom_[9] = {};
    bool          hasCustom_ = false;
    bool          keepCustom_ = false; // el usuario no quiere sustituirla por estos colores

    // Buffer de colores personalizados para ChooseColorW
    COLORREF customColors_[16] = {};
};
