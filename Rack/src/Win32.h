// Win32.h - Cabecera común: Windows + GDI+ con las definiciones correctas.
// Inclúyela siempre en lugar de <windows.h>.
#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00   // Windows 10 o superior
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>   // GET_X_LPARAM / GET_Y_LPARAM
#include <objidl.h>     // GDI+ necesita IStream (WIN32_LEAN_AND_MEAN lo excluye)
#include <ole2.h>       // IDropTarget, RegisterDragDrop, OleInitialize

// GDI+ usa min/max sin calificar; con NOMINMAX hay que dárselos.
#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
