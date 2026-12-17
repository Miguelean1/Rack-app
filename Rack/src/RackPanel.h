#pragma once
#include "Win32.h"
#include "NameTip.h"
#include "ShellMenu.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class RackPanel : public IDropTarget {
public:
    ~RackPanel();
    bool Create(HINSTANCE instance);

    // IUnknown
    ULONG   STDMETHODCALLTYPE AddRef()  override { return ++refCount_; }
    ULONG   STDMETHODCALLTYPE Release() override { return --refCount_; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;

    void PasteFiles(); // pega en la carpeta del rack los archivos del portapapeles

    static bool HasFiles(IDataObject* pDataObj);
    // Qué pasaría al soltar esto en el rack: mover, pasar la referencia o nada.
    DWORD EffectFor(IDataObject* pDataObj) const;
    // Rack del que sale el arrastre en curso, o nullptr si viene de fuera.
    static RackPanel* DragSource() { return dragSource_; }
    bool DragsReference() const { return !dragStored_; }
    // Quita el elemento de la lista en cuanto su archivo deje de existir.
    void WatchMove(const std::wstring& path);

    // IDropTarget
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL, DWORD*) override;
    HRESULT STDMETHODCALLTYPE DragOver (DWORD, POINTL, DWORD*) override;
    HRESULT STDMETHODCALLTYPE DragLeave() override;
    HRESULT STDMETHODCALLTYPE Drop    (IDataObject*, DWORD, POINTL, DWORD*) override;

    // Carga los datos del sector. No muestra nada: quien llama decide la posición
    // (ver ButtonWindow::PlacePanel) y después invoca Show().
    // midAngleDeg: ángulo GDI+ del punto medio del sector (0=derecha, 90=abajo).
    void Open(int sector, UINT dpi, COLORREF accentColor, float midAngleDeg,
              const wchar_t* sectorName);
    void Show();
    void Hide();
    bool IsVisible() const;
    // Nuevo escalado con el panel abierto. Después hay que volver a colocarlo (Place).
    void SetDpi(UINT dpi);

    // Geometría. Los tamaños incluyen el margen de la sombra, de modo que dos
    // ventanas que no se solapan tampoco mezclan sus sombras.
    static constexpr int kMaxRows = 4;
    int   WantedRows() const;                // filas visibles deseadas (<= kMaxRows)
    SIZE  SizeForRows(int rows) const;
    POINT NaturalPosition(SIZE size, const RECT& button) const;
    POINT ResizedPosition(SIZE size) const;  // conserva el borde anclado al crecer
    void  Place(POINT pos, int rows);
    RECT  Bounds() const;

    // Se invoca cuando cambia el número de ítems y hay que recolocar el panel.
    std::function<void(RackPanel&)> onLayoutNeeded;

    // Cambio de nombre desde la cabecera. Recibe el texto escrito, lo sustituye por el
    // nombre definitivo y devuelve false si no se pudo cambiar.
    std::function<bool(RackPanel&, std::wstring&)> onRename;
    void BeginRename();

    // Teclado: da el foco al panel y elige el primer elemento. onKeyboardClose se invoca
    // al cerrarlo con Esc, para devolver el foco al botón.
    void FocusKeyboard();
    std::function<void()> onKeyboardClose;

private:
    static constexpr int kCols      = 4;
    static constexpr int kCellWDip  = 80;
    static constexpr int kCellHDip  = 92;
    static constexpr int kIconDip   = 40;
    static constexpr int kPadDip    = 10;
    static constexpr int kHeadDip   = 46;
    static constexpr int kShadowDip = 10;

    static constexpr int kHitNone  = -1;
    static constexpr int kHitClose = -2;
    static constexpr int kHitTitle = -3;
    static constexpr int kHitUndo  = -4;

    struct Item {
        std::wstring path;
        std::wstring name;
        std::unique_ptr<Gdiplus::Bitmap> icon;
        bool missing = false; // el archivo ya no está en su sitio
        bool cut     = false; // el nombre no cabe entero en su celda
        bool loading = false; // faltan el icono y el nombre (ver StartLoading)
    };

    // Consultar un archivo puede tardar segundos (p. ej., en una unidad de red
    // desconectada): al abrir el rack lo hace otro hilo, que deja aquí los resultados.
    struct Details;
    struct LoadJob;
    static std::unique_ptr<Details> FetchDetails(const std::wstring& path);
    static unsigned __stdcall LoadThread(void* param);
    static void ApplyDetails(Item& item, const Details& details);
    static Item PendingItem(const std::wstring& path);
    void StartLoading();   // consulta los elementos que estén en `loading`
    void CancelLoading();
    void CollectLoaded();

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT HandleMessage(UINT, WPARAM, LPARAM);

    void Render();
    void Paint(Gdiplus::Graphics& g);
    void DrawCell(Gdiplus::Graphics& g, int index);

    void OnLButtonDown(POINT pt);
    void OnLButtonDblClk(POINT pt);
    void OnRButtonUp(POINT pt);
    void OnMouseMove(POINT pt);
    void OnMouseWheel(int delta);
    bool OnKeyDown(WPARAM key);
    void FocusItem(int index);
    void AnnounceFocus() const;
    void ShowItemTip(int index);
    void ShowAddMenu(POINT pt);

    int  HitTest(POINT pt) const;
    int  TotalRows() const;
    int  MaxScroll() const;
    RECT CellRect(int index) const;   // con el desplazamiento aplicado
    RECT GridRect() const;
    RECT CloseRect() const;
    RECT UndoRect() const;
    RECT TitleRect() const;           // zona pulsable del nombre
    RECT EditFieldRect() const;       // recuadro mientras se edita
    std::wstring DisplayName() const;

    static LRESULT CALLBACK EditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    void StartEdit(const std::wstring& text, int limit);
    void BeginItemRename(const std::wstring& path);
    void RenameItem(const std::wstring& path, const std::wstring& name);
    void PositionEdit();
    void UpdateEditFont();
    void EndRename(bool commit);
    void SetHover(int hit);
    int  S(int dip) const { return MulDiv(dip, static_cast<int>(dpi_), 96); }

    bool PickPath(bool folder, std::wstring& out);
    void AddPath(const std::wstring& path);
    void RemoveAt(int index);
    void RemoveWithUndo(int index);
    void Undo();
    void Launch(int index);

    // Arrastrar hacia fuera. Los archivos guardados en la carpeta del rack se
    // mueven; los añadidos por referencia solo crean un acceso directo.
    bool IsStored(const std::wstring& path) const;
    static IDataObject* CreateDragData(const std::wstring& path, DWORD preferredEffect);
    void StartDrag(int index);
    void FinishDrag(const std::wstring& path, HRESULT result, DWORD effect);
    void CheckPending();

    // Archivos que una opción del menú (Pegar, Nuevo...) deja en la carpeta del rack.
    std::vector<std::wstring> FolderFiles() const;
    void WatchNewFiles();
    int  FindItem(const std::wstring& path) const;

    void LoadItems();
    void SaveItems() const;
    static Item MakeItem(const std::wstring& path);
    void NotifyLayout();

    HWND      hwnd_        = nullptr;
    HINSTANCE instance_    = nullptr;
    int       sector_      = -1;
    UINT      dpi_         = 96;
    COLORREF  accentColor_ = RGB(100, 100, 100);
    float     midAngleDeg_ = 315.f;
    std::wstring sectorName_;
    bool      addingItem_  = false;
    bool      tracking_    = false;
    bool      dropActive_  = false;
    int       hover_       = kHitNone;
    int       focusItem_   = kHitNone; // elegido con el teclado
    ULONG     refCount_    = 1;

    // Archivos soltados que no se han podido mover. Se avisa después de terminar el
    // arrastre, para no dejar bloqueada la ventana de la que proceden.
    std::vector<std::wstring> notMoved_;
    bool notMovedFromRack_ = false;
    void ReportNotMoved();

    // Arrastre en curso que sale de un rack (solo puede haber uno).
    inline static RackPanel* dragSource_ = nullptr;
    bool  dragStored_      = false; // el ítem arrastrado vive en la carpeta del rack
    bool  dragTransferred_ = false; // otro rack se ha quedado con la referencia
    int   pressedItem_     = kHitNone;
    POINT pressPt_         = {};
    DWORD dropEffect_      = DROPEFFECT_NONE;

    // Archivos soltados fuera cuyo traslado puede seguir en segundo plano.
    std::vector<std::wstring> pendingMoves_;
    int pendingChecks_ = 0;
    std::vector<std::wstring> knownFiles_; // nombres ya vistos en la carpeta del rack
    int newFileChecks_ = 0;                // comprobaciones que faltan; 0 = no se vigila

    const ShellMenu* shellMenu_ = nullptr; // menú del Explorador abierto

    // Edición del nombre. Una ventana por capas no puede tener controles hijos, así
    // que el EDIT es una ventana propia colocada sobre la cabecera.
    HWND    edit_     = nullptr;
    std::wstring editPath_;    // elemento que se renombra; vacío = el propio rack
    HFONT   editFont_ = nullptr;
    HBRUSH  editBr_   = nullptr;
    int     editTextH_ = 0;
    bool    titleCut_ = false; // el nombre no cabe entero en la cabecera
    NameTip tip_;

    std::vector<Item> items_;
    std::shared_ptr<LoadJob> loadJob_;

    // Lo quitado hace poco, para poder deshacerlo.
    struct Removed { std::wstring path; int index; };
    std::vector<Removed> undo_;

    POINT pos_      = {};  // esquina de la ventana, en pantalla
    SIZE  size_     = {};
    int   rows_     = 1;   // filas visibles
    int   scrollY_  = 0;
    int   wheelAcc_ = 0;
};
