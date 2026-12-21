#include "dark_theme.h"
#include <stdlib.h>
#include <string.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#ifndef BS_TYPEMASK
#define BS_TYPEMASK 0x0000000FL
#endif

#ifndef WM_MOUSELEAVE
#define WM_MOUSELEAVE 0x02A3
#endif
#ifndef TME_LEAVE
#define TME_LEAVE 0x00000002
#endif
#ifndef ODS_HOTLIGHT
#define ODS_HOTLIGHT 0x0040
#endif

typedef HRESULT (WINAPI *PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
typedef HRESULT (WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);

static HBRUSH g_brBg = NULL;
static HBRUSH g_brSurface = NULL;
static HBRUSH g_brControl = NULL;
static HMODULE g_hDwmapi = NULL;
static HMODULE g_hUxtheme = NULL;
static PFN_DwmSetWindowAttribute g_pDwmSetAttr = NULL;
static PFN_SetWindowTheme g_pSetWindowTheme = NULL;

typedef struct MenuLabelNode {
    char *text;
    struct MenuLabelNode *next;
} MenuLabelNode;

static MenuLabelNode *g_menuLabels = NULL;

typedef struct DarkBtnState {
    WNDPROC origProc;
    bool hovered;
    bool pressed;
    bool focused;
} DarkBtnState;

static const char *alloc_menu_label(const char *s) {
    if (!s) return "";
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return "";
    memcpy(copy, s, len + 1);
    MenuLabelNode *node = (MenuLabelNode *)malloc(sizeof(MenuLabelNode));
    if (node) {
        node->text = copy;
        node->next = g_menuLabels;
        g_menuLabels = node;
    }
    return copy;
}

void bte_dark_init(void) {
    if (!g_brBg) g_brBg = CreateSolidBrush(BTE_DARK_BG);
    if (!g_brSurface) g_brSurface = CreateSolidBrush(BTE_DARK_SURFACE);
    if (!g_brControl) g_brControl = CreateSolidBrush(BTE_DARK_CONTROL_BG);

    if (!g_hDwmapi) {
        g_hDwmapi = LoadLibraryA("dwmapi.dll");
        if (g_hDwmapi) {
            g_pDwmSetAttr = (PFN_DwmSetWindowAttribute)GetProcAddress(g_hDwmapi, "DwmSetWindowAttribute");
        }
    }
    if (!g_hUxtheme) {
        g_hUxtheme = LoadLibraryA("uxtheme.dll");
        if (g_hUxtheme) {
            g_pSetWindowTheme = (PFN_SetWindowTheme)GetProcAddress(g_hUxtheme, "SetWindowTheme");
        }
    }
}

void bte_dark_cleanup(void) {
    bte_dark_free_menu_labels();
    if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
    if (g_brSurface) { DeleteObject(g_brSurface); g_brSurface = NULL; }
    if (g_brControl) { DeleteObject(g_brControl); g_brControl = NULL; }
    if (g_hUxtheme) { FreeLibrary(g_hUxtheme); g_hUxtheme = NULL; g_pSetWindowTheme = NULL; }
    if (g_hDwmapi) { FreeLibrary(g_hDwmapi); g_hDwmapi = NULL; g_pDwmSetAttr = NULL; }
}

void bte_dark_free_menu_labels(void) {
    MenuLabelNode *n = g_menuLabels;
    while (n) {
        MenuLabelNode *next = n->next;
        free(n->text);
        free(n);
        n = next;
    }
    g_menuLabels = NULL;
}

HBRUSH bte_dark_get_bg_brush(void) {
    if (!g_brBg) g_brBg = CreateSolidBrush(BTE_DARK_BG);
    return g_brBg;
}

HBRUSH bte_dark_get_surface_brush(void) {
    if (!g_brSurface) g_brSurface = CreateSolidBrush(BTE_DARK_SURFACE);
    return g_brSurface;
}

HBRUSH bte_dark_get_control_brush(void) {
    if (!g_brControl) g_brControl = CreateSolidBrush(BTE_DARK_CONTROL_BG);
    return g_brControl;
}

void bte_dark_apply_titlebar(HWND hwnd) {
    if (!hwnd || !g_pDwmSetAttr) return;
    BOOL useDark = TRUE;
    if (FAILED(g_pDwmSetAttr(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark)))) {
        g_pDwmSetAttr(hwnd, 19, &useDark, sizeof(useDark));
    }
}

void bte_dark_apply_window_theme(HWND hwnd) {
    if (!hwnd || !g_pSetWindowTheme) return;
    g_pSetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);
}

static void draw_dark_button(HWND hwnd, HDC hdc, const DarkBtnState *st) {
    RECT rc;
    GetClientRect(hwnd, &rc);

    LONG style = GetWindowLongA(hwnd, GWL_STYLE);
    bool isDefault = ((style & BS_TYPEMASK) == BS_DEFPUSHBUTTON);
    bool isDisabled = !IsWindowEnabled(hwnd);

    COLORREF bgCol = BTE_DARK_CONTROL_BG;
    if (isDisabled) {
        bgCol = BTE_DARK_SURFACE;
    } else if (st && st->pressed) {
        bgCol = RGB(40, 40, 44);
    } else if (st && st->hovered) {
        bgCol = BTE_DARK_HOVER;
    }

    COLORREF borderCol = (isDefault && !isDisabled) ? BTE_DARK_ACCENT : BTE_DARK_BORDER;
    if (!isDisabled && st && st->hovered && !isDefault) {
        borderCol = RGB(100, 100, 106);
    }

    HBRUSH br = CreateSolidBrush(bgCol);
    HPEN pen = CreatePen(PS_SOLID, 1, borderCol);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, br);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);

    if (st && st->focused && !isDisabled) {
        RECT rcFocus = rc;
        InflateRect(&rcFocus, -3, -3);
        HPEN fpen = CreatePen(PS_DOT, 1, BTE_DARK_BORDER);
        HBRUSH fbr = (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN oldFP = (HPEN)SelectObject(hdc, fpen);
        HBRUSH oldFB = (HBRUSH)SelectObject(hdc, fbr);
        Rectangle(hdc, rcFocus.left, rcFocus.top, rcFocus.right, rcFocus.bottom);
        SelectObject(hdc, oldFP);
        SelectObject(hdc, oldFB);
        DeleteObject(fpen);
    }

    char text[256] = "";
    GetWindowTextA(hwnd, text, sizeof(text));
    HFONT hFont = (HFONT)SendMessageA(hwnd, WM_GETFONT, 0, 0);
    if (!hFont) hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isDisabled ? BTE_DARK_TEXT_DIM : BTE_DARK_TEXT);
    DrawTextA(hdc, text, -1, &rc, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    SelectObject(hdc, oldFont);
}

static LRESULT CALLBACK dark_btn_subclass_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DarkBtnState *st = (DarkBtnState *)GetPropA(hwnd, "BteDarkBtnState");
    WNDPROC orig = st ? st->origProc : DefWindowProcA;

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            draw_dark_button(hwnd, hdc, st);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (st && !st->hovered) {
                st->hovered = true;
                TRACKMOUSEEVENT tme;
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                tme.dwHoverTime = 0;
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            if (st) {
                st->hovered = false;
                st->pressed = false;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_LBUTTONDOWN:
            if (st) {
                st->pressed = true;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_LBUTTONUP:
            if (st) {
                st->pressed = false;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_SETFOCUS:
            if (st) {
                st->focused = true;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_KILLFOCUS:
            if (st) {
                st->focused = false;
                st->pressed = false;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_ENABLE:
        case WM_SETTEXT:
        case BM_SETSTATE:
        case BM_SETSTYLE: {
            LRESULT res = CallWindowProcA(orig, hwnd, msg, wParam, lParam);
            InvalidateRect(hwnd, NULL, FALSE);
            return res;
        }
        case WM_NCDESTROY: {
            LRESULT res = CallWindowProcA(orig, hwnd, msg, wParam, lParam);
            if (st) {
                SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)orig);
                RemovePropA(hwnd, "BteDarkBtnState");
                free(st);
            }
            return res;
        }
    }
    return CallWindowProcA(orig, hwnd, msg, wParam, lParam);
}

static void subclass_dark_pushbutton(HWND hwnd) {
    char cls[64] = "";
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (lstrcmpiA(cls, "Button") != 0) return;

    LONG type = GetWindowLongA(hwnd, GWL_STYLE) & BS_TYPEMASK;
    if (type != BS_PUSHBUTTON && type != BS_DEFPUSHBUTTON) return;
    if (GetPropA(hwnd, "BteDarkBtnState") != NULL) return;

    DarkBtnState *st = (DarkBtnState *)calloc(1, sizeof(DarkBtnState));
    if (!st) return;
    st->origProc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)dark_btn_subclass_proc);
    SetPropA(hwnd, "BteDarkBtnState", (HANDLE)st);
    InvalidateRect(hwnd, NULL, TRUE);
}

static BOOL CALLBACK dark_enum_child_proc(HWND hwndChild, LPARAM lParam) {
    (void)lParam;
    bte_dark_apply_window_theme(hwndChild);
    subclass_dark_pushbutton(hwndChild);
    return TRUE;
}

void bte_dark_apply_dialog(HWND hDlg) {
    if (!hDlg) return;
    bte_dark_apply_titlebar(hDlg);
    SetClassLongPtrA(hDlg, GCLP_HBRBACKGROUND, (LONG_PTR)bte_dark_get_surface_brush());
    EnumChildWindows(hDlg, dark_enum_child_proc, 0);
    InvalidateRect(hDlg, NULL, TRUE);
}

static void convert_menu_recursive(HMENU hMenu) {
    if (!hMenu) return;

    MENUINFO mi;
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
    mi.hbrBack = bte_dark_get_surface_brush();
    SetMenuInfo(hMenu, &mi);

    int count = GetMenuItemCount(hMenu);
    for (int i = 0; i < count; i++) {
        MENUITEMINFOA mii;
        char textBuf[256];
        memset(&mii, 0, sizeof(mii));
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_STRING | MIIM_DATA;
        mii.dwTypeData = textBuf;
        mii.cch = sizeof(textBuf);
        textBuf[0] = '\0';
        if (!GetMenuItemInfoA(hMenu, (UINT)i, TRUE, &mii)) continue;

        if (mii.fType & MFT_OWNERDRAW) {
            if (mii.hSubMenu) convert_menu_recursive(mii.hSubMenu);
            continue;
        }

        if (mii.fType & MFT_SEPARATOR) {
            mii.fMask = MIIM_FTYPE | MIIM_DATA;
            mii.fType |= MFT_OWNERDRAW;
            mii.dwItemData = (ULONG_PTR)1;
            SetMenuItemInfoA(hMenu, (UINT)i, TRUE, &mii);
        } else {
            const char *saved = alloc_menu_label(textBuf);
            mii.fMask = MIIM_FTYPE | MIIM_DATA;
            mii.fType |= MFT_OWNERDRAW;
            mii.dwItemData = (ULONG_PTR)saved;
            SetMenuItemInfoA(hMenu, (UINT)i, TRUE, &mii);
            if (mii.hSubMenu) convert_menu_recursive(mii.hSubMenu);
        }
    }
}

void bte_dark_owner_draw_menu(HMENU hMenu) {
    convert_menu_recursive(hMenu);
}
