// ButtonWindow.h - El botón circular con N sectores (3-9).
#pragma once
#include "Win32.h"
#include "RackPanel.h"
#include "Config.h"
#include <vector>

class ButtonWindow : public IDropTarget {
public:
    static constexpr wchar_t kClassName[] = L"Rack.Button";
    static constexpr UINT kMsgActivate = WM_APP + 1; // traer al frente y dar el foco
    static constexpr int kMaxSectors = 9;
    static constexpr int kNoSector   = -1;
    static constexpr int kCenter     = kMaxSectors; // siempre > índice de sector válido

    ~ButtonWindow();
    bool Create(HINSTANCE instance, POINT positionDip);
    void Show();
    HWND Handle() const { return hwnd_; }
    // IUnknown. El objeto vive en main: las referencias no deciden su duración.
    ULONG   STDMETHODCALLTYPE AddRef()  override { return 2; }
    ULONG   STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;

    // IDropTarget: soltar en un sector mueve a su rack, o a la papelera si es el elegido.
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL, DWORD*) override;
    HRESULT STDMETHODCALLTYPE DragOver (DWORD, POINTL, DWORD*) override;
    HRESULT STDMETHODCALLTYPE DragLeave() override;
    HRESULT STDMETHODCALLTYPE Drop    (IDataObject*, DWORD, POINTL, DWORD*) override;

    HWND OptionsHandle() const { return optionsHwnd_; }

    void OnOptionsApply(const Config::RackSettings& s);

    // Cierra el programa y deja pedida la desinstalación, que hace main al terminar.
    void RequestUninstall();
    bool UninstallRequested() const { return uninstall_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    void UpdateMetrics();
    void Resize(int size);
    float ContentScale() const;
    void KeepOnScreen();
    void SavePosition() const;
    void Render();
    void DrawSector(Gdiplus::Graphics& g, int sector, float center);
    void DrawCenter(Gdiplus::Graphics& g, float center);
    int  HitTest(POINT clientPt) const;
    void SetHover(int sector);

    void OnMouseMove(POINT clientPt);
    void OnLButtonDown(POINT clientPt);
    void OnLButtonUp(POINT clientPt);
    void OnSectorClicked(int sector, bool keyboard = false);
    void OpenRack(int sector);
    std::wstring SectorLabel(int sector) const; // su nombre, "Rack N" o "Papelera"

    // Soltar sobre el botón
    DWORD DropEffectAt(int sector, DWORD allowed) const;
    void  SetDropHover(int sector, DWORD effect);
    void  EndDropHover();
    void  SendToTrash(); // pide confirmación y envía trashPaths_ a la papelera
    void  OpenTrash() const;

    // Teclado: el foco recorre los racks y el centro.
    void Activate();
    bool OnKeyDown(WPARAM key);
    void PasteIntoRack();
    void AnnounceFocus() const; // para lectores de pantalla
    POINT TargetPoint(int target) const; // punto de un sector o del centro, en cliente

    // Orden de ventanas: superpuesto, o fijado justo encima del escritorio.
    void SetRaised(bool raised);
    void ApplyZOrder();
    static bool BelowDesktop(HWND hwnd);
    void SyncWithDesktop();
    static void CALLBACK OnForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    void ShowContextMenu(POINT screenPt);
    Config::RackSettings CurrentSettings() const;
    bool RenameSector(int sector, std::wstring& name);
    void OpenOptions();

    // Colocación de paneles: nunca se solapan entre sí.
    RECT WorkArea() const;
    void PlacePanel(RackPanel& panel, bool isNew);
    void ArrangeAll(std::vector<RackPanel*> panels);
    void RearrangeOpenPanels();

    // Sector angle helpers (GDI+ convention: 0=right, 90=down, clockwise).
    // Sector 0 starts at top-right (270°) and sectors go counterclockwise.
    float SectorStartAngle(int i) const;
    float SectorMidAngle(int i) const;

    RackPanel panels_[kMaxSectors];
    std::vector<RackPanel*> openOrder_; // del más antiguo al más reciente

    HWND hwnd_ = nullptr;
    UINT dpi_  = 96;
    HWND optionsHwnd_ = nullptr;
    bool uninstall_ = false;

    int numSectors_ = 4;
    int buttonSize_ = 1; // 0 pequeño, 1 mediano, 2 grande
    COLORREF sectorColors_[kMaxSectors] = {};
    wchar_t  sectorNames_[kMaxSectors][64] = {};
    COLORREF SectorColor(int sector) const; // con el acabado elegido
    bool     matte_    = false;
    bool     numbered_ = false;
    int      trash_    = kNoSector; // rack que hace de papelera
    bool     onTop_    = false;
    bool     raised_   = false; // al frente de forma temporal, aunque esté fijado
    bool     overDesktop_ = false; // el escritorio se está mostrando sobre las ventanas
    bool     placing_  = false; // la propia clase está cambiando el orden
    bool     hotkey_   = false;
    HWND     marker_   = nullptr; // ventana invisible siempre al fondo (ver SyncWithDesktop)
    HWINEVENTHOOK foregroundHook_ = nullptr;
    inline static ButtonWindow* instance_ = nullptr;
    NameTip  tip_;

    // Geometría en píxeles físicos.
    int   sizePx_ = 0;
    float outerR_ = 0.f;
    float innerR_ = 0.f;
    float gap_    = 0.f;

    // Estado visual.
    int  hover_   = kNoSector;
    int  pressed_ = kNoSector;
    int  focus_   = kNoSector; // elegido con el teclado
    int  clicked_ = kNoSector; // último rack abierto con el ratón: recibe Ctrl+V
    bool trackingLeave_ = false;

    // Archivos que se están arrastrando sobre el botón.
    IDataObject* dropData_ = nullptr;
    bool dropHover_ = false;
    // Lo soltado en la papelera, a falta de confirmar, y el rack del que sale.
    std::vector<std::wstring> trashPaths_;
    RackPanel* trashFrom_ = nullptr;
    bool trashFromReference_ = false;
    bool confirmingTrash_ = false;

    // Arrastre.
    bool  mouseDown_ = false;
    bool  dragging_  = false;
    POINT downScreen_{};
    POINT downWindowPos_{};
};
