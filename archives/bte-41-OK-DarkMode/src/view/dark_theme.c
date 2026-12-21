#include "dark_theme.h"
#include <stdlib.h>
#include <string.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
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

static BOOL CALLBACK dark_enum_child_proc(HWND hwndChild, LPARAM lParam) {
    (void)lParam;
    bte_dark_apply_window_theme(hwndChild);
    return TRUE;
}

void bte_dark_apply_dialog(HWND hDlg) {
    if (!hDlg) return;
    bte_dark_apply_titlebar(hDlg);
    EnumChildWindows(hDlg, dark_enum_child_proc, 0);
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
