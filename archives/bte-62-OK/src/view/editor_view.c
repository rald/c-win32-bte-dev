#include "editor_view.h"
#include "syntax_highlighter.h"
#include "../resource.h"
#include <richedit.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>

extern LRESULT CALLBACK Bte_MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

#ifndef SBT_OWNERDRAW
#define SBT_OWNERDRAW 0x1000
#endif

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1
#define DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 19
#endif

typedef HRESULT (WINAPI *PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);

static void apply_dark_title_bar(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HMODULE hDwmapi = GetModuleHandleA("dwmapi.dll");
    if (!hDwmapi) hDwmapi = LoadLibraryA("dwmapi.dll");
    if (!hDwmapi) return;
    PFN_DwmSetWindowAttribute pfnDwmSetWindowAttribute =
        (PFN_DwmSetWindowAttribute)GetProcAddress(hDwmapi, "DwmSetWindowAttribute");
    if (!pfnDwmSetWindowAttribute) return;
    BOOL useDark = TRUE;
    if (FAILED(pfnDwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark)))) {
        pfnDwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1, &useDark, sizeof(useDark));
    }
}

static const COLORREF BTE_DARK_BG      = RGB(30, 30, 30);    /* #1E1E1E */
static const COLORREF BTE_DARK_FG      = RGB(212, 212, 212); /* #D4D4D4 */
static const COLORREF BTE_STATUS_BG    = RGB(37, 37, 38);    /* #252526 */
static const COLORREF BTE_STATUS_FG    = RGB(230, 230, 230); /* #E6E6E6 */
static const COLORREF BTE_STATUS_EDGE  = RGB(63, 63, 70);    /* #3F3F46 */

#ifndef SB_HORZ
#define SB_HORZ 0
#endif
#ifndef SB_VERT
#define SB_VERT 1
#endif
#ifndef SB_BOTH
#define SB_BOTH 3
#endif

typedef HRESULT (WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);

static void apply_dark_scrollbar_theme(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HMODULE hUx = GetModuleHandleA("uxtheme.dll");
    if (!hUx) hUx = LoadLibraryA("uxtheme.dll");
    if (!hUx) return;
    PFN_SetWindowTheme pfnSetWindowTheme =
        (PFN_SetWindowTheme)GetProcAddress(hUx, "SetWindowTheme");
    if (pfnSetWindowTheme) {
        pfnSetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);
    }
}

static void draw_dark_scrollbar_rect(HDC hdc, const RECT *rc, const SCROLLINFO *si, BOOL vertical) {
    if (!hdc || !rc || rc->right <= rc->left || rc->bottom <= rc->top) return;

    COLORREF trackCol = RGB(37, 37, 38);
    COLORREF thumbCol = RGB(82, 82, 86);
    COLORREF borderCol = RGB(45, 45, 48);

    HBRUSH hTrack = CreateSolidBrush(trackCol);
    FillRect(hdc, rc, hTrack);
    DeleteObject(hTrack);

    int trackLen = vertical ? (rc->bottom - rc->top) : (rc->right - rc->left);
    int btnLen = trackLen >= 36 ? 16 : 0;
    int usable = trackLen - 2 * btnLen;
    if (usable <= 0) return;

    int range = si->nMax - si->nMin + 1;
    int page = (int)si->nPage;
    if (range <= 0 || page >= range) {
        int thumbStart = btnLen;
        int thumbSize = usable;
        RECT tr = *rc;
        if (vertical) {
            tr.top = rc->top + thumbStart;
            tr.bottom = tr.top + thumbSize;
            tr.left += 2; tr.right -= 2;
        } else {
            tr.left = rc->left + thumbStart;
            tr.right = tr.left + thumbSize;
            tr.top += 2; tr.bottom -= 2;
        }
        HBRUSH hThumb = CreateSolidBrush(thumbCol);
        FillRect(hdc, &tr, hThumb);
        DeleteObject(hThumb);
        return;
    }

    int thumbSize = (int)((double)usable * (double)page / (double)range);
    if (thumbSize < 18) thumbSize = 18;
    if (thumbSize > usable) thumbSize = usable;

    int maxPos = range - page;
    int pos = si->nPos;
    if (pos < si->nMin) pos = si->nMin;
    if (pos > si->nMin + maxPos) pos = si->nMin + maxPos;

    int thumbStart = btnLen + (int)((double)(usable - thumbSize) * (double)(pos - si->nMin) / (double)(maxPos > 0 ? maxPos : 1));

    RECT tr = *rc;
    if (vertical) {
        tr.top = rc->top + thumbStart;
        tr.bottom = tr.top + thumbSize;
        tr.left += 2;
        tr.right -= 2;
    } else {
        tr.left = rc->left + thumbStart;
        tr.right = tr.left + thumbSize;
        tr.top += 2;
        tr.bottom -= 2;
    }

    HBRUSH hThumb = CreateSolidBrush(thumbCol);
    FillRect(hdc, &tr, hThumb);
    DeleteObject(hThumb);

    (void)borderCol;
}

static void paint_dark_edit_scrollbars(HWND hwnd) {
    DWORD style = (DWORD)GetWindowLongA(hwnd, GWL_STYLE);
    BOOL hasV = (style & WS_VSCROLL) != 0;
    BOOL hasH = (style & WS_HSCROLL) != 0;
    if (!hasV && !hasH) return;

    RECT wr, cr;
    GetWindowRect(hwnd, &wr);
    GetClientRect(hwnd, &cr);
    POINT ptTopLeft = { cr.left, cr.top };
    POINT ptBotRight = { cr.right, cr.bottom };
    ClientToScreen(hwnd, &ptTopLeft);
    ClientToScreen(hwnd, &ptBotRight);

    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    int cx = GetSystemMetrics(SM_CXVSCROLL);
    int cy = GetSystemMetrics(SM_CYHSCROLL);

    HDC hdc = GetWindowDC(hwnd);
    if (!hdc) return;

    if (hasV) {
        SCROLLINFO si;
        memset(&si, 0, sizeof(si));
        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &si);
        RECT rv = { w - cx, 0, w, h - (hasH ? cy : 0) };
        draw_dark_scrollbar_rect(hdc, &rv, &si, TRUE);
    }

    if (hasH) {
        SCROLLINFO si;
        memset(&si, 0, sizeof(si));
        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_HORZ, &si);
        RECT rh = { 0, h - cy, w - (hasV ? cx : 0), h };
        draw_dark_scrollbar_rect(hdc, &rh, &si, FALSE);
    }

    if (hasV && hasH) {
        RECT rCorner = { w - cx, h - cy, w, h };
        HBRUSH hCorner = CreateSolidBrush(RGB(30, 30, 30));
        FillRect(hdc, &rCorner, hCorner);
        DeleteObject(hCorner);
    }

    ReleaseDC(hwnd, hdc);
}

static LRESULT CALLBACK bte_status_subclass_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    BteEditorView *self = (BteEditorView *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH hBr = CreateSolidBrush(BTE_STATUS_BG);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);
            HPEN hPen = CreatePen(PS_SOLID, 1, BTE_STATUS_EDGE);
            HPEN hOld = (HPEN)SelectObject(hdc, hPen);
            MoveToEx(hdc, rc.left, rc.top, NULL);
            LineTo(hdc, rc.right, rc.top);
            SelectObject(hdc, hOld);
            DeleteObject(hPen);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH hBr = CreateSolidBrush(BTE_STATUS_BG);
            FillRect(hdc, &ps.rcPaint, hBr);
            DeleteObject(hBr);

            HPEN hPen = CreatePen(PS_SOLID, 1, BTE_STATUS_EDGE);
            HPEN hOld = (HPEN)SelectObject(hdc, hPen);
            MoveToEx(hdc, rc.left, rc.top, NULL);
            LineTo(hdc, rc.right, rc.top);
            SelectObject(hdc, hOld);
            DeleteObject(hPen);

            char text[256] = "";
            GetWindowTextA(hwnd, text, sizeof(text));
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, BTE_STATUS_FG);
            HFONT hFont = (self && self->hFont) ? self->hFont : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
            RECT tr = rc;
            tr.left += 8;
            tr.right -= 18;
            tr.top += 1;
            DrawTextA(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, hOldFont);

            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    if (self && self->origStatusProc) {
        return CallWindowProcA(self->origStatusProc, hwnd, msg, wParam, lParam);
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

typedef struct StreamCtx {
    HANDLE hFile;
    BOOL ok;
} StreamCtx;

static DWORD CALLBACK edit_stream_in(DWORD_PTR dwCookie, LPBYTE pbBuff, LONG cb, LONG *pcb) {
    StreamCtx *ctx = (StreamCtx *)dwCookie;
    DWORD readBytes = 0;
    if (!ReadFile(ctx->hFile, pbBuff, (DWORD)cb, &readBytes, NULL)) {
        ctx->ok = FALSE;
        *pcb = 0;
        return 1;
    }
    *pcb = (LONG)readBytes;
    return 0;
}

static DWORD CALLBACK edit_stream_out(DWORD_PTR dwCookie, LPBYTE pbBuff, LONG cb, LONG *pcb) {
    StreamCtx *ctx = (StreamCtx *)dwCookie;
    DWORD written = 0;
    if (!WriteFile(ctx->hFile, pbBuff, (DWORD)cb, &written, NULL)) {
        ctx->ok = FALSE;
        *pcb = 0;
        return 1;
    }
    *pcb = (LONG)written;
    return 0;
}

static void apply_tab_stops(HWND hwndEdit, int tabSize) {
    if (tabSize < 1) tabSize = 4;
    int stops = tabSize * 4;
    SendMessage(hwndEdit, EM_SETTABSTOPS, 1, (LPARAM)&stops);
    InvalidateRect(hwndEdit, NULL, TRUE);
}

static LRESULT CALLBACK bte_edit_subclass_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    BteEditorView *self = (BteEditorView *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    if (msg == WM_GETDLGCODE) {
        LRESULT code = self && self->origEditProc
            ? CallWindowProcA(self->origEditProc, hwnd, msg, wParam, lParam)
            : DefWindowProcA(hwnd, msg, wParam, lParam);
        return code | DLGC_WANTALLKEYS | DLGC_WANTTAB;
    }
    if (msg == WM_KEYDOWN && wParam == VK_INSERT && self) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (!ctrl && !shift) {
            self->overwriteMode = !self->overwriteMode;
            if (self->vptr && self->vptr->updateStatus) {
                self->vptr->updateStatus(self);
            }
            return 0;
        }
    }
    if (msg == WM_KEYDOWN && wParam == VK_TAB && self && self->hwndMain) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (!ctrl && !alt) {
            BOOL shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            CHARRANGE cr;
            SendMessage(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
            if (shift || cr.cpMax > cr.cpMin) {
                SendMessage(self->hwndMain, WM_COMMAND, shift ? IDM_EDIT_UNINDENT : IDM_EDIT_INDENT, 0);
                return 0;
            }
            BteSettings *st = NULL;
            if (self->controller) {
                struct {
                    BteObject base;
                    const void *vptr;
                    HINSTANCE hInstance;
                    HACCEL hAccel;
                    BteDocumentModel *model;
                } *ctrlHdr = (void *)self->controller;
                if (ctrlHdr->model && ctrlHdr->model->vptr) {
                    st = ctrlHdr->model->vptr->getSettings(ctrlHdr->model);
                }
            }
            if (st && st->insertTabsAsSpaces) {
                int n = (st->tabSize > 0 && st->tabSize <= 16) ? st->tabSize : 4;
                long line = (long)SendMessage(hwnd, EM_EXLINEFROMCHAR, 0, cr.cpMin);
                long lineStart = (long)SendMessage(hwnd, EM_LINEINDEX, line, 0);
                long col = (lineStart >= 0 && cr.cpMin >= lineStart) ? (cr.cpMin - lineStart) : 0;
                int spaces = n - (int)(col % n);
                if (spaces <= 0) spaces = n;
                char pad[20];
                memset(pad, ' ', (size_t)spaces);
                pad[spaces] = '\0';
                SendMessageA(hwnd, EM_REPLACESEL, TRUE, (LPARAM)pad);
            } else {
                SendMessageA(hwnd, EM_REPLACESEL, TRUE, (LPARAM)"\t");
            }
            SendMessage(hwnd, EM_SCROLLCARET, 0, 0);
            return 0;
        }
    }
    if (msg == WM_KEYUP && wParam == VK_TAB && self) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (!ctrl && !alt) {
            return 0;
        }
    }
    if (msg == WM_CHAR && wParam == '\t' && self) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (!ctrl && !alt) {
            return 0;
        }
    }
    if (msg == WM_CHAR && self && self->overwriteMode && (unsigned char)wParam >= 32 && wParam != 127) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (!ctrl && !alt) {
            CHARRANGE cr;
            SendMessage(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
            if (cr.cpMin == cr.cpMax) {
                long line = (long)SendMessage(hwnd, EM_EXLINEFROMCHAR, 0, cr.cpMin);
                long lineStart = (long)SendMessage(hwnd, EM_LINEINDEX, line, 0);
                long lineLen = (long)SendMessage(hwnd, EM_LINELENGTH, line, 0);
                long lineEnd = (lineStart >= 0 && lineLen >= 0) ? (lineStart + lineLen) : cr.cpMin;
                if (cr.cpMin < lineEnd) {
                    CHARRANGE rep = { cr.cpMin, cr.cpMin + 1 };
                    SendMessage(hwnd, EM_EXSETSEL, 0, (LPARAM)&rep);
                }
            }
        }
    }

    if ((msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) && self) {
        if (GetFocus() != hwnd) {
            SetFocus(hwnd);
        }
    }
    if (msg == WM_KEYDOWN && wParam == VK_RETURN && self && self->controller) {
        BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (!ctrl && !alt) {
            struct {
                BteObject base;
                const void *vptr;
                HINSTANCE hInstance;
                HACCEL hAccel;
                BteDocumentModel *model;
            } *ctrlHdr = (void *)self->controller;
            BteSettings *st = (ctrlHdr->model && ctrlHdr->model->vptr)
                ? ctrlHdr->model->vptr->getSettings(ctrlHdr->model)
                : NULL;
            if (st && st->autoIndent) {
                CHARRANGE cr = { 0, 0 };
                SendMessage(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
                long line = (long)SendMessage(hwnd, EM_EXLINEFROMCHAR, 0, cr.cpMin);
                long lineStart = (long)SendMessage(hwnd, EM_LINEINDEX, line, 0);
                if (lineStart < 0) lineStart = 0;
                char lineBuf[256];
                WORD maxLen = (WORD)(sizeof(lineBuf) - 1);
                memcpy(lineBuf, &maxLen, sizeof(maxLen));
                LRESULT lineLen = SendMessageA(hwnd, EM_GETLINE, (WPARAM)line, (LPARAM)lineBuf);
                long cursorCol = cr.cpMin - lineStart;
                char insertBuf[260];
                insertBuf[0] = '\r';
                insertBuf[1] = '\n';
                int insLen = 2;
                if (lineLen > 0) {
                    long limit = (cursorCol >= 0 && cursorCol < lineLen) ? cursorCol : lineLen;
                    for (long i = 0; i < limit && insLen + 1 < (int)sizeof(insertBuf); i++) {
                        if (lineBuf[i] == ' ' || lineBuf[i] == '\t') {
                            insertBuf[insLen++] = lineBuf[i];
                        } else {
                            break;
                        }
                    }
                }
                insertBuf[insLen] = '\0';
                SendMessageA(hwnd, EM_REPLACESEL, TRUE, (LPARAM)insertBuf);
                SendMessage(hwnd, EM_SCROLLCARET, 0, 0);
                return 0;
            }
        }
    }
    if (msg == WM_PASTE && self && self->hwndMain) {
        LRESULT res = self->origEditProc
            ? CallWindowProcA(self->origEditProc, hwnd, msg, wParam, lParam)
            : DefWindowProcA(hwnd, msg, wParam, lParam);
        SetTimer(self->hwndMain, 1, 30, NULL);
        return res;
    }

    if (msg == WM_NCPAINT) {
        LRESULT res = self && self->origEditProc
            ? CallWindowProcA(self->origEditProc, hwnd, msg, wParam, lParam)
            : DefWindowProcA(hwnd, msg, wParam, lParam);
        paint_dark_edit_scrollbars(hwnd);
        return res;
    }
    if (msg == WM_VSCROLL || msg == WM_HSCROLL || msg == WM_MOUSEWHEEL) {
        LRESULT res = self && self->origEditProc
            ? CallWindowProcA(self->origEditProc, hwnd, msg, wParam, lParam)
            : DefWindowProcA(hwnd, msg, wParam, lParam);
        paint_dark_edit_scrollbars(hwnd);
        return res;
    }
    if (self && self->origEditProc) {
        return CallWindowProcA(self->origEditProc, hwnd, msg, wParam, lParam);
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static HWND recreate_richedit(BteEditorView *self, bool wordWrap) {
    HWND oldEdit = self->hwndEdit;
    DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_WANTRETURN | ES_NOHIDESEL;
    if (!wordWrap) {
        style |= WS_HSCROLL | ES_AUTOHSCROLL;
    }

    const char *cls = self->hRichEditDll ? "RichEdit20A" : "EDIT";
    HWND newEdit = CreateWindowExA(
        0,
        cls,
        "",
        style,
        0, 0, 100, 100,
        self->hwndMain,
        (HMENU)1,
        self->hInstance,
        NULL
    );

    if (newEdit) {
        apply_dark_scrollbar_theme(newEdit);
        SendMessageA(newEdit, EM_SETBKGNDCOLOR, 0, (LPARAM)BTE_DARK_BG);
        CHARFORMATA cf;
        memset(&cf, 0, sizeof(cf));
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_COLOR;
        cf.crTextColor = BTE_DARK_FG;
        if (self->hFont) {
            LOGFONTA lf;
            if (GetObjectA(self->hFont, sizeof(lf), &lf) == sizeof(lf)) {
                cf.dwMask |= CFM_FACE | CFM_SIZE;
                strncpy(cf.szFaceName, lf.lfFaceName, LF_FACESIZE - 1);
                cf.szFaceName[LF_FACESIZE - 1] = '\0';
                HDC hdc = GetDC(newEdit);
                int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
                if (hdc) ReleaseDC(newEdit, hdc);
                int pt = (abs(lf.lfHeight) * 72) / (dpiY > 0 ? dpiY : 96);
                if (pt < 6) pt = 9;
                cf.yHeight = pt * 20;
            }
            SendMessage(newEdit, WM_SETFONT, (WPARAM)self->hFont, TRUE);
        }
        SendMessageA(newEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        if (oldEdit) {
            int len = GetWindowTextLengthA(oldEdit);
            char *buf = (char *)malloc((size_t)len + 1);
            if (buf) {
                GetWindowTextA(oldEdit, buf, len + 1);
                SetWindowTextA(newEdit, buf);
                free(buf);
            }
            DestroyWindow(oldEdit);
        }
        SetWindowLongPtrA(newEdit, GWLP_USERDATA, (LONG_PTR)self);
        self->origEditProc = (WNDPROC)SetWindowLongPtrA(newEdit, GWLP_WNDPROC, (LONG_PTR)bte_edit_subclass_proc);
        SendMessage(newEdit, EM_SETUNDOLIMIT, 100, 0);
        SendMessage(newEdit, EM_EMPTYUNDOBUFFER, 0, 0);
        SendMessage(newEdit, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
        SendMessage(newEdit, EM_SETMODIFY, FALSE, 0);
    }
    self->hwndEdit = newEdit;
    return newEdit;
}

static bool view_create(BteEditorView *self, HINSTANCE hInstance, void *controller) {
    self->hInstance = hInstance;
    self->controller = controller;
    self->hRichEditDll = LoadLibraryA("RICHED20.DLL");

    InitCommonControls();

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Bte_MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(BTE_DARK_BG);
    wc.lpszClassName = "BteEditorWndClass";
    wc.lpszMenuName = MAKEINTRESOURCEA(IDR_MAINMENU);
    RegisterClassExA(&wc);

    self->hwndMain = CreateWindowExA(
        0,
        "BteEditorWndClass",
        "BTE Text Editor",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 900, 620,
        NULL, NULL, hInstance, controller
    );
    if (!self->hwndMain) return false;
    apply_dark_title_bar(self->hwndMain);

    HMENU hMenu = GetMenu(self->hwndMain);
    if (hMenu) {
        DrawMenuBar(self->hwndMain);
    }

    self->hFont = CreateFontA(
        -15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas"
    );
    if (!self->hFont) {
        self->hFont = (HFONT)GetStockObject(ANSI_FIXED_FONT);
    }

    self->hwndStatus = CreateWindowExA(
        0, STATUSCLASSNAMEA, NULL,
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, self->hwndMain, (HMENU)2, hInstance, NULL
    );
    if (self->hwndStatus) {
        SetWindowLongPtrA(self->hwndStatus, GWLP_USERDATA, (LONG_PTR)self);
        self->origStatusProc = (WNDPROC)SetWindowLongPtrA(
            self->hwndStatus, GWLP_WNDPROC, (LONG_PTR)bte_status_subclass_proc
        );
        if (self->hFont) {
            SendMessage(self->hwndStatus, WM_SETFONT, (WPARAM)self->hFont, TRUE);
        }
    }

    recreate_richedit(self, true);
    apply_tab_stops(self->hwndEdit, 4);

    ShowWindow(self->hwndMain, SW_SHOW);
    UpdateWindow(self->hwndMain);
    self->vptr->layout(self);
    return true;
}

static void view_layout(BteEditorView *self) {
    if (!self->hwndMain) return;
    RECT rc;
    GetClientRect(self->hwndMain, &rc);
    int statusH = 0;
    if (self->hwndStatus && IsWindowVisible(self->hwndStatus)) {
        SendMessage(self->hwndStatus, WM_SIZE, 0, 0);
        RECT sr;
        GetWindowRect(self->hwndStatus, &sr);
        statusH = sr.bottom - sr.top;
    }
    if (self->hwndEdit) {
        int h = rc.bottom - statusH;
        if (h < 0) h = 0;
        int w = rc.right;
        MoveWindow(self->hwndEdit, 0, 0, w, h, TRUE);
        if (self->hwndStatus && IsWindowVisible(self->hwndStatus)) {
            InvalidateRect(self->hwndStatus, NULL, TRUE);
        }
    }
}

static void view_update_title(BteEditorView *self, const char *filePath, bool dirty) {
    const char *name = "Untitled";
    if (filePath && filePath[0] != '\0') {
        const char *p = strrchr(filePath, '\\');
        const char *s = strrchr(filePath, '/');
        if (s && (!p || s > p)) p = s;
        name = p ? p + 1 : filePath;
    }
    char title[512];
    snprintf(title, sizeof(title), "%s%s - BTE Text Editor", dirty ? "*" : "", name);
    apply_dark_title_bar(self->hwndMain);
    SetWindowTextA(self->hwndMain, title);
}

static void view_update_status(BteEditorView *self) {
    if (!self->hwndStatus || !self->hwndEdit) return;
    CHARRANGE cr;
    cr.cpMin = 0;
    cr.cpMax = 0;
    SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    long line = (long)SendMessage(self->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    long lineStart = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, line, 0);
    long col = cr.cpMax - lineStart;
    char buf[128];
    const char *mode = self->overwriteMode ? "OVR" : "INS";
    snprintf(buf, sizeof(buf), "  Ln %ld, Col %ld    %s", line + 1, col + 1, mode);
    SetWindowTextA(self->hwndStatus, buf);
    InvalidateRect(self->hwndStatus, NULL, TRUE);
}

static void view_apply_settings(BteEditorView *self, const BteSettings *settings) {
    if (!settings) return;
    if (self->hwndStatus) {
        ShowWindow(self->hwndStatus, settings->statusBar ? SW_SHOW : SW_HIDE);
    }
    DWORD curStyle = (DWORD)GetWindowLongA(self->hwndEdit, GWL_STYLE);
    bool curWrap = ((curStyle & WS_HSCROLL) == 0);
    bool recreated = false;
    CHARRANGE savedSel = { 0, 0 };
    POINT savedScroll = { 0, 0 };
    long savedTopLine = 0;
    if (curWrap != settings->wordWrap) {
        if (self->hwndEdit) {
            SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&savedSel);
            SendMessage(self->hwndEdit, EM_GETSCROLLPOS, 0, (LPARAM)&savedScroll);
            savedTopLine = (long)SendMessage(self->hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
        }
        recreate_richedit(self, settings->wordWrap);
        recreated = true;
        if (self->hwndEdit) {
            SendMessage(self->hwndEdit, WM_SETREDRAW, FALSE, 0);
            SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&savedSel);
        }
    }
    apply_tab_stops(self->hwndEdit, settings->tabSize);
    view_layout(self);
    self->vptr->syncMenuChecks(self, settings);
    if (recreated && self->controller) {
        struct {
            BteObject base;
            const void *vptr;
            HINSTANCE hInstance;
            HACCEL hAccel;
            BteDocumentModel *model;
        } *ctrlHdr = (void *)self->controller;
        if (ctrlHdr->model && ctrlHdr->model->vptr) {
            const char *curPath = ctrlHdr->model->vptr->getPath(ctrlHdr->model);
            BteSettings *mutSettings = ctrlHdr->model->vptr->getSettings(ctrlHdr->model);
            if (mutSettings && bte_syntax_is_c_like(curPath)) {
                mutSettings->syntaxHighlighting = true;
            }
            const BteSettings *effSettings = mutSettings ? mutSettings : settings;
            self->vptr->syncMenuChecksForFile(self, effSettings, curPath);
            self->vptr->highlightSyntax(self, curPath, effSettings);
        }
    }
    if (recreated && self->hwndEdit) {
        long curTopLine = (long)SendMessage(self->hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (savedTopLine > 0 && curTopLine != savedTopLine) {
            SendMessage(self->hwndEdit, EM_LINESCROLL, 0, (LPARAM)(savedTopLine - curTopLine));
        }
        savedScroll.x = 0;
        SendMessage(self->hwndEdit, EM_SETSCROLLPOS, 0, (LPARAM)&savedScroll);
        SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&savedSel);
        SendMessage(self->hwndEdit, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(self->hwndEdit, NULL, TRUE);
    }
}

static void view_sync_menu_checks_for_file(BteEditorView *self, const BteSettings *settings, const char *filePath) {
    HMENU hMenu = GetMenu(self->hwndMain);
    if (!hMenu || !settings) return;
    CheckMenuItem(hMenu, IDM_SETTINGS_STATUSBAR, MF_BYCOMMAND | (settings->statusBar ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hMenu, IDM_SETTINGS_WORDWRAP, MF_BYCOMMAND | (settings->wordWrap ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hMenu, IDM_SETTINGS_TABSTOSPACES, MF_BYCOMMAND | (settings->insertTabsAsSpaces ? MF_CHECKED : MF_UNCHECKED));
    if (GetMenuState(hMenu, IDM_SETTINGS_AUTOINDENT, MF_BYCOMMAND) == (UINT)-1) {
        HMENU hSettings = GetSubMenu(hMenu, 2);
        if (hSettings) {
            AppendMenuA(hSettings, MF_STRING, IDM_SETTINGS_AUTOINDENT, "&Auto-Indent");
        }
    }
    CheckMenuItem(hMenu, IDM_SETTINGS_AUTOINDENT, MF_BYCOMMAND | (settings->autoIndent ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hMenu, IDM_SETTINGS_TABSIZE_2, MF_BYCOMMAND | (settings->tabSize == 2 ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hMenu, IDM_SETTINGS_TABSIZE_4, MF_BYCOMMAND | (settings->tabSize == 4 ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hMenu, IDM_SETTINGS_TABSIZE_8, MF_BYCOMMAND | (settings->tabSize == 8 ? MF_CHECKED : MF_UNCHECKED));
    bool isCH = bte_syntax_is_c_like(filePath);
    UINT syntaxCheck = (isCH && settings->syntaxHighlighting) ? MF_CHECKED : MF_UNCHECKED;
    CheckMenuItem(hMenu, IDM_SETTINGS_SYNTAX, MF_BYCOMMAND | syntaxCheck);
    EnableMenuItem(hMenu, IDM_SETTINGS_SYNTAX, MF_BYCOMMAND | (isCH ? MF_ENABLED : MF_GRAYED));
}

static void view_sync_menu_checks(BteEditorView *self, const BteSettings *settings) {
    const char *curPath = NULL;
    if (self && self->controller) {
        struct {
            BteObject base;
            const void *vptr;
            HINSTANCE hInstance;
            HACCEL hAccel;
            BteDocumentModel *model;
        } *ctrlHdr = (void *)self->controller;
        if (ctrlHdr->model && ctrlHdr->model->vptr) {
            curPath = ctrlHdr->model->vptr->getPath(ctrlHdr->model);
        }
    }
    view_sync_menu_checks_for_file(self, settings, curPath);
}

static bool view_load_file(BteEditorView *self, const char *path) {
    HANDLE hFile = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    StreamCtx ctx = { hFile, TRUE };
    EDITSTREAM es;
    memset(&es, 0, sizeof(es));
    es.dwCookie = (DWORD_PTR)&ctx;
    es.pfnCallback = edit_stream_in;
    SendMessage(self->hwndEdit, EM_STREAMIN, SF_TEXT, (LPARAM)&es);
    CloseHandle(hFile);
    SendMessage(self->hwndEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessage(self->hwndEdit, EM_SETMODIFY, FALSE, 0);
    if (ctx.ok && self->hwndEdit) {
        SetFocus(self->hwndEdit);
        SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
    }
    return ctx.ok != FALSE;
}

static bool view_save_file(BteEditorView *self, const char *path) {
    HANDLE hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    StreamCtx ctx = { hFile, TRUE };
    EDITSTREAM es;
    memset(&es, 0, sizeof(es));
    es.dwCookie = (DWORD_PTR)&ctx;
    es.pfnCallback = edit_stream_out;
    SendMessage(self->hwndEdit, EM_STREAMOUT, SF_TEXT, (LPARAM)&es);
    CloseHandle(hFile);
    if (ctx.ok) {
        SendMessage(self->hwndEdit, EM_SETMODIFY, FALSE, 0);
    }
    return ctx.ok != FALSE;
}

static void view_set_text(BteEditorView *self, const char *text) {
    SetWindowTextA(self->hwndEdit, text ? text : "");
    SendMessage(self->hwndEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessage(self->hwndEdit, EM_SETMODIFY, FALSE, 0);
}

static bool view_is_modified(const BteEditorView *self) {
    return SendMessage(self->hwndEdit, EM_GETMODIFY, 0, 0) != 0;
}

static void view_set_modified(BteEditorView *self, bool mod) {
    SendMessage(self->hwndEdit, EM_SETMODIFY, mod ? TRUE : FALSE, 0);
}

static void view_indent_selection(BteEditorView *self, const BteSettings *settings) {
    CHARRANGE cr;
    SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    long startLine = (long)SendMessage(self->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    long endLine = (long)SendMessage(self->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    bool hasSelection = (cr.cpMax > cr.cpMin);
    if (hasSelection && endLine > startLine) {
        long endLineStart = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, endLine, 0);
        if (cr.cpMax == endLineStart) endLine--;
    }

    char indent[32];
    int indentLen = 1;
    if (settings && settings->insertTabsAsSpaces) {
        int n = settings->tabSize > 0 && settings->tabSize <= 16 ? settings->tabSize : 4;
        memset(indent, ' ', (size_t)n);
        indent[n] = '\0';
        indentLen = n;
    } else {
        strcpy(indent, "\t");
        indentLen = 1;
    }

    long totalDelta = 0;
    long firstLineDelta = 0;
    for (long l = startLine; l <= endLine; l++) {
        long idx = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, l, 0);
        if (idx < 0) continue;
        SendMessage(self->hwndEdit, EM_SETSEL, (WPARAM)idx, (LPARAM)idx);
        SendMessageA(self->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)indent);
        if (l == startLine) firstLineDelta = indentLen;
        totalDelta += indentLen;
    }

    CHARRANGE sel = hasSelection
        ? (CHARRANGE){ cr.cpMin + firstLineDelta, cr.cpMax + totalDelta }
        : (CHARRANGE){ cr.cpMin + firstLineDelta, cr.cpMax + firstLineDelta };
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&sel);
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
}

static void view_unindent_selection(BteEditorView *self, const BteSettings *settings) {
    int tabSize = (settings && settings->tabSize > 0) ? settings->tabSize : 4;
    CHARRANGE cr;
    SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    long startLine = (long)SendMessage(self->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    long endLine = (long)SendMessage(self->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    bool hasSelection = (cr.cpMax > cr.cpMin);
    if (hasSelection && endLine > startLine) {
        long endLineStart = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, endLine, 0);
        if (cr.cpMax == endLineStart) endLine--;
    }

    long totalRemoved = 0;
    long firstLineRemoved = 0;
    for (long l = startLine; l <= endLine; l++) {
        long idx = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, l, 0);
        if (idx < 0) continue;
        char lineBuf[32];
        WORD maxLen = sizeof(lineBuf) - 1;
        memcpy(lineBuf, &maxLen, sizeof(maxLen));
        LRESULT len = SendMessageA(self->hwndEdit, EM_GETLINE, (WPARAM)l, (LPARAM)lineBuf);
        if (len <= 0) continue;

        long removeLen = 0;
        if (lineBuf[0] == '\t') {
            removeLen = 1;
        } else {
            while (removeLen < len && removeLen < tabSize && lineBuf[removeLen] == ' ') {
                removeLen++;
            }
        }
        if (removeLen > 0) {
            SendMessage(self->hwndEdit, EM_SETSEL, (WPARAM)idx, (LPARAM)(idx + removeLen));
            SendMessageA(self->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)"");
            if (l == startLine) firstLineRemoved = removeLen;
            totalRemoved += removeLen;
        }
    }

    long startLineIdx = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, startLine, 0);
    if (startLineIdx < 0) startLineIdx = 0;
    long newMin = cr.cpMin - firstLineRemoved;
    long newMax = cr.cpMax - totalRemoved;
    if (newMin < startLineIdx) newMin = startLineIdx;
    if (newMin < 0) newMin = 0;
    if (newMax < newMin) newMax = newMin;
    CHARRANGE sel = hasSelection ? (CHARRANGE){ newMin, newMax } : (CHARRANGE){ newMin, newMin };
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&sel);
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
}

static void get_target_text_range(HWND hwndEdit, CHARRANGE *outRange, bool *outHadSelection) {
    CHARRANGE cr = { 0, 0 };
    SendMessage(hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax > cr.cpMin) {
        *outRange = cr;
        *outHadSelection = true;
    } else {
        int len = GetWindowTextLengthA(hwndEdit);
        outRange->cpMin = 0;
        outRange->cpMax = len;
        *outHadSelection = false;
    }
}

static void view_tabs_to_spaces(BteEditorView *self, const BteSettings *settings) {
    if (!self || !self->hwndEdit) return;
    int tabSize = (settings && settings->tabSize > 0 && settings->tabSize <= 16) ? settings->tabSize : 4;
    CHARRANGE range;
    bool hadSelection = false;
    get_target_text_range(self->hwndEdit, &range, &hadSelection);

    TEXTRANGEA tr;
    tr.chrg = range;
    long rawLen = range.cpMax - range.cpMin;
    if (rawLen <= 0) return;
    char *src = (char *)malloc((size_t)rawLen + 1);
    if (!src) return;
    tr.lpstrText = src;
    SendMessageA(self->hwndEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);

    size_t cap = (size_t)rawLen * (size_t)tabSize + 16;
    char *dst = (char *)malloc(cap);
    if (!dst) {
        free(src);
        return;
    }
    size_t di = 0;
    int col = 0;
    for (long i = 0; src[i] != '\0'; i++) {
        char c = src[i];
        if (c == '\t') {
            int spaces = tabSize - (col % tabSize);
            if (spaces <= 0) spaces = tabSize;
            for (int s = 0; s < spaces; s++) {
                if (di + 1 < cap) dst[di++] = ' ';
                col++;
            }
        } else {
            if (di + 1 < cap) dst[di++] = c;
            if (c == '\n' || c == '\r') {
                col = 0;
            } else {
                col++;
            }
        }
    }
    dst[di] = '\0';

    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageA(self->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)dst);
    if (hadSelection) {
        CHARRANGE newSel = { range.cpMin, range.cpMin + (LONG)di };
        SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&newSel);
    }
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
    free(dst);
    free(src);
}

static void view_spaces_to_tabs(BteEditorView *self, const BteSettings *settings) {
    if (!self || !self->hwndEdit) return;
    int tabSize = (settings && settings->tabSize > 0 && settings->tabSize <= 16) ? settings->tabSize : 4;
    CHARRANGE range;
    bool hadSelection = false;
    get_target_text_range(self->hwndEdit, &range, &hadSelection);

    long rawLen = range.cpMax - range.cpMin;
    if (rawLen <= 0) return;
    char *src = (char *)malloc((size_t)rawLen + 1);
    if (!src) return;
    TEXTRANGEA tr;
    tr.chrg = range;
    tr.lpstrText = src;
    SendMessageA(self->hwndEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);

    char *dst = (char *)malloc((size_t)rawLen + 16);
    if (!dst) {
        free(src);
        return;
    }
    size_t di = 0;
    long i = 0;
    while (src[i] != '\0') {
        if (src[i] == ' ') {
            long runStart = i;
            while (src[i] == ' ') i++;
            long runLen = i - runStart;
            if (runLen >= tabSize) {
                long tabs = runLen / tabSize;
                long rem = runLen % tabSize;
                for (long t = 0; t < tabs; t++) dst[di++] = '\t';
                for (long r = 0; r < rem; r++) dst[di++] = ' ';
            } else {
                for (long r = 0; r < runLen; r++) dst[di++] = ' ';
            }
        } else {
            dst[di++] = src[i++];
        }
    }
    dst[di] = '\0';

    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageA(self->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)dst);
    if (hadSelection) {
        CHARRANGE newSel = { range.cpMin, range.cpMin + (LONG)di };
        SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&newSel);
    }
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
    free(dst);
    free(src);
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void transform_backslashes_buf(const char *src, char *dst, size_t dstCap, bool normalizeCrlf) {
    if (!dst || dstCap == 0) return;
    dst[0] = '\0';
    if (!src) return;

    size_t di = 0;
    size_t i = 0;
    while (src[i] != '\0' && di + 1 < dstCap) {
        if (src[i] != '\\' || src[i + 1] == '\0') {
            dst[di++] = src[i++];
            continue;
        }
        char esc = src[i + 1];
        switch (esc) {
            case 'n':
                if (normalizeCrlf) {
                    if (di + 2 < dstCap) {
                        dst[di++] = '\r';
                        dst[di++] = '\n';
                    }
                } else {
                    dst[di++] = '\n';
                }
                i += 2;
                break;
            case 'r':
                if (!normalizeCrlf) {
                    dst[di++] = '\r';
                }
                i += 2;
                break;
            case 't':
                dst[di++] = '\t';
                i += 2;
                break;
            case '\\':
                dst[di++] = '\\';
                i += 2;
                break;
            case '0':
                /* NUL not representable in C-string EM_FINDTEXTEX/EM_REPLACESEL; keep literal \0 */
                if (di + 2 < dstCap) {
                    dst[di++] = '\\';
                    dst[di++] = '0';
                }
                i += 2;
                break;
            case 'x': {
                int h1 = hex_val(src[i + 2]);
                int h2 = (h1 >= 0) ? hex_val(src[i + 3]) : -1;
                if (h1 >= 0 && h2 >= 0) {
                    unsigned char byteVal = (unsigned char)((h1 << 4) | h2);
                    if (byteVal == 0) {
                        if (di + 4 < dstCap) {
                            dst[di++] = '\\';
                            dst[di++] = 'x';
                            dst[di++] = src[i + 2];
                            dst[di++] = src[i + 3];
                        }
                    } else if (byteVal == '\n' && normalizeCrlf) {
                        if (di + 2 < dstCap) {
                            dst[di++] = '\r';
                            dst[di++] = '\n';
                        }
                    } else {
                        dst[di++] = (char)byteVal;
                    }
                    i += 4;
                } else {
                    dst[di++] = '\\';
                    i += 1;
                }
                break;
            }
            default:
                if (di + 2 < dstCap) {
                    dst[di++] = '\\';
                    dst[di++] = esc;
                }
                i += 2;
                break;
        }
    }
    dst[di] = '\0';
}

static bool view_find_next_ex(BteEditorView *self, const char *needle, bool matchCase, bool backward, bool transformBs) {
    if (!needle || !needle[0]) return false;
    char decoded[BTE_MAX_SEARCH * 2];
    const char *effectiveNeedle = needle;
    if (transformBs) {
        transform_backslashes_buf(needle, decoded, sizeof(decoded), true);
        effectiveNeedle = decoded;
    }
    if (!effectiveNeedle[0]) return false;

    CHARRANGE cr;
    SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    FINDTEXTEXA ft;
    memset(&ft, 0, sizeof(ft));
    ft.lpstrText = (LPSTR)effectiveNeedle;
    DWORD flags = matchCase ? FR_MATCHCASE : 0;
    if (backward) {
        ft.chrg.cpMin = cr.cpMin;
        ft.chrg.cpMax = 0;
    } else {
        ft.chrg.cpMin = cr.cpMax;
        ft.chrg.cpMax = -1;
        flags |= FR_DOWN;
    }
    LRESULT pos = SendMessageA(self->hwndEdit, EM_FINDTEXTEX, flags, (LPARAM)&ft);
    if (pos == -1) {
        ft.chrg.cpMin = backward ? -1 : 0;
        ft.chrg.cpMax = backward ? 0 : -1;
        pos = SendMessageA(self->hwndEdit, EM_FINDTEXTEX, flags, (LPARAM)&ft);
        if (pos == -1) return false;
    }
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
    return true;
}

static bool view_find_next(BteEditorView *self, const char *needle, bool matchCase, bool backward) {
    return view_find_next_ex(self, needle, matchCase, backward, false);
}

static int view_replace_all_ex(BteEditorView *self, const char *findWhat, const char *replaceWith, bool matchCase, bool transformBs) {
    if (!findWhat || !findWhat[0]) return 0;
    char decodedFind[BTE_MAX_SEARCH * 2];
    char decodedRepl[BTE_MAX_SEARCH * 2];
    const char *effectiveFind = findWhat;
    const char *effectiveRepl = replaceWith ? replaceWith : "";
    if (transformBs) {
        transform_backslashes_buf(findWhat, decodedFind, sizeof(decodedFind), true);
        transform_backslashes_buf(replaceWith, decodedRepl, sizeof(decodedRepl), true);
        effectiveFind = decodedFind;
        effectiveRepl = decodedRepl;
    }
    if (!effectiveFind[0]) return 0;

    int count = 0;
    CHARRANGE zero = { 0, 0 };
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&zero);
    DWORD flags = FR_DOWN | (matchCase ? FR_MATCHCASE : 0);
    for (;;) {
        CHARRANGE cur;
        SendMessage(self->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cur);
        FINDTEXTEXA ft;
        memset(&ft, 0, sizeof(ft));
        ft.lpstrText = (LPSTR)effectiveFind;
        ft.chrg.cpMin = cur.cpMax;
        ft.chrg.cpMax = -1;
        LRESULT pos = SendMessageA(self->hwndEdit, EM_FINDTEXTEX, flags, (LPARAM)&ft);
        if (pos == -1) break;
        SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageA(self->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)effectiveRepl);
        count++;
    }
    return count;
}

static int view_replace_all(BteEditorView *self, const char *findWhat, const char *replaceWith, bool matchCase) {
    return view_replace_all_ex(self, findWhat, replaceWith, matchCase, false);
}

static void view_goto_line_col(BteEditorView *self, int line, int col) {
    if (!self || !self->hwndEdit) return;
    if (line < 1) line = 1;
    if (col < 1) col = 1;

    long lineCount = (long)SendMessage(self->hwndEdit, EM_GETLINECOUNT, 0, 0);
    if (lineCount < 1) lineCount = 1;
    long targetLine = line - 1;
    if (targetLine >= lineCount) targetLine = lineCount - 1;

    long lineIdx = (long)SendMessage(self->hwndEdit, EM_LINEINDEX, (WPARAM)targetLine, 0);
    if (lineIdx < 0) lineIdx = 0;

    long lineLen = (long)SendMessage(self->hwndEdit, EM_LINELENGTH, (WPARAM)targetLine, 0);
    if (lineLen < 0) lineLen = 0;

    long colOffset = col - 1;
    if (colOffset > lineLen) colOffset = lineLen;
    long target = lineIdx + colOffset;

    if (self->hwndMain) {
        SetActiveWindow(self->hwndMain);
    }
    SetFocus(self->hwndEdit);

    CHARRANGE cr = { target, target };
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessage(self->hwndEdit, EM_SETSEL, (WPARAM)target, (LPARAM)target);
    SendMessage(self->hwndEdit, EM_SCROLLCARET, 0, 0);
    SendMessage(self->hwndEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SetFocus(self->hwndEdit);
    self->vptr->updateStatus(self);
}

static const COLORREF BTE_DLG_BG        = RGB(37, 37, 38);    /* #252526 */
static const COLORREF BTE_DLG_CTRL_BG    = RGB(30, 30, 30);    /* #1E1E1E */
static const COLORREF BTE_DLG_FG         = RGB(220, 220, 220); /* #DCDCDC */
static const COLORREF BTE_DLG_BTN_BG     = RGB(51, 51, 55);    /* #333337 */
static const COLORREF BTE_DLG_BTN_HOT    = RGB(69, 73, 78);    /* #45494E */
static const COLORREF BTE_DLG_BTN_EDGE   = RGB(90, 93, 99);    /* #5A5D63 */

static HBRUSH g_hDlgBgBrush = NULL;
static HBRUSH g_hDlgCtrlBrush = NULL;

static void ensure_dark_dlg_brushes(void) {
    if (!g_hDlgBgBrush) g_hDlgBgBrush = CreateSolidBrush(BTE_DLG_BG);
    if (!g_hDlgCtrlBrush) g_hDlgCtrlBrush = CreateSolidBrush(BTE_DLG_CTRL_BG);
}

static BOOL CALLBACK apply_dark_child_theme_cb(HWND hwnd, LPARAM lParam) {
    (void)lParam;
    apply_dark_scrollbar_theme(hwnd);
    char cls[64] = "";
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (_stricmp(cls, "Button") == 0) {
        LONG style = GetWindowLongA(hwnd, GWL_STYLE);
#ifndef BS_TYPEMASK
#define BS_TYPEMASK 0x0000000FL
#endif
        LONG type = style & BS_TYPEMASK;
        if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON) {
            SetWindowLongA(hwnd, GWL_STYLE, style | BS_OWNERDRAW);
        }
    }
    return TRUE;
}

static void apply_dark_dialog_theme(HWND hDlg) {
    if (!hDlg || !IsWindow(hDlg)) return;
    ensure_dark_dlg_brushes();
    apply_dark_title_bar(hDlg);
    EnumChildWindows(hDlg, apply_dark_child_theme_cb, 0);
}

static INT_PTR handle_dark_dialog_msg(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CTLCOLORDLG: {
            ensure_dark_dlg_brushes();
            return (INT_PTR)g_hDlgBgBrush;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            ensure_dark_dlg_brushes();
            SetTextColor(hdc, BTE_DLG_FG);
            SetBkColor(hdc, BTE_DLG_BG);
            return (INT_PTR)g_hDlgBgBrush;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wParam;
            ensure_dark_dlg_brushes();
            SetTextColor(hdc, BTE_DLG_FG);
            SetBkColor(hdc, BTE_DLG_CTRL_BG);
            return (INT_PTR)g_hDlgCtrlBrush;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
            if (!dis || dis->CtlType != ODT_BUTTON) return FALSE;
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            BOOL disabled = (dis->itemState & ODS_DISABLED) != 0;
            BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF bg = BTE_DLG_BTN_BG;
            if (pressed) bg = BTE_DLG_BTN_HOT;
            if (disabled) bg = RGB(45, 45, 48);

            HBRUSH hBr = CreateSolidBrush(bg);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            COLORREF edge = (dis->itemState & ODS_FOCUS) ? BTE_DLG_FG : BTE_DLG_BTN_EDGE;
            HPEN hPen = CreatePen(PS_SOLID, 1, edge);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);

            char text[128] = "";
            GetWindowTextA(dis->hwndItem, text, sizeof(text));
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, disabled ? RGB(128, 128, 128) : BTE_DLG_FG);
            HFONT hFont = (HFONT)SendMessage(hDlg, WM_GETFONT, 0, 0);
            HFONT hOldFont = hFont ? (HFONT)SelectObject(hdc, hFont) : NULL;
            RECT tr = rc;
            if (pressed) { tr.left += 1; tr.top += 1; }
            DrawTextA(hdc, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (hOldFont) SelectObject(hdc, hOldFont);
            return TRUE;
        }
    }
    return FALSE;
}

typedef struct DialogCtx {
    BteEditorView *view;
    BteDocumentModel *model;
} DialogCtx;

static INT_PTR CALLBACK find_dlg_proc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    DialogCtx *ctx = (DialogCtx *)GetWindowLongPtrA(hDlg, GWLP_USERDATA);

    switch (msg) {
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_DRAWITEM:
            return handle_dark_dialog_msg(hDlg, msg, wParam, lParam);
        case WM_INITDIALOG: {
            apply_dark_dialog_theme(hDlg);
            ctx = (DialogCtx *)lParam;
            SetWindowLongPtrA(hDlg, GWLP_USERDATA, (LONG_PTR)ctx);
            SetDlgItemTextA(hDlg, IDC_FIND_TEXT, ctx->model->findText);
            CheckDlgButton(hDlg, IDC_FIND_MATCHCASE, ctx->model->matchCase ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_FIND_TRANSFORM_BS, ctx->model->transformBackslashes ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }
        case WM_COMMAND: {
            char buf[BTE_MAX_SEARCH];
            GetDlgItemTextA(hDlg, IDC_FIND_TEXT, buf, sizeof(buf));
            bool mc = (IsDlgButtonChecked(hDlg, IDC_FIND_MATCHCASE) == BST_CHECKED);
            bool tbs = (IsDlgButtonChecked(hDlg, IDC_FIND_TRANSFORM_BS) == BST_CHECKED);
            ctx->model->vptr->setSearch(ctx->model, buf, ctx->model->replaceText, mc);
            ctx->model->vptr->setTransformBackslashes(ctx->model, tbs);
            switch (LOWORD(wParam)) {
                case IDC_FIND_NEXT:
                    view_find_next_ex(ctx->view, buf, mc, false, tbs);
                    return TRUE;
                case IDC_FIND_PREV:
                    view_find_next_ex(ctx->view, buf, mc, true, tbs);
                    return TRUE;
                case IDCANCEL:
                    EndDialog(hDlg, IDCANCEL);
                    return TRUE;
            }
            break;
        }
    }
    return FALSE;
}

static INT_PTR CALLBACK replace_dlg_proc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    DialogCtx *ctx = (DialogCtx *)GetWindowLongPtrA(hDlg, GWLP_USERDATA);

    switch (msg) {
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_DRAWITEM:
            return handle_dark_dialog_msg(hDlg, msg, wParam, lParam);
        case WM_INITDIALOG: {
            apply_dark_dialog_theme(hDlg);
            ctx = (DialogCtx *)lParam;
            SetWindowLongPtrA(hDlg, GWLP_USERDATA, (LONG_PTR)ctx);
            SetDlgItemTextA(hDlg, IDC_REPLACE_FIND, ctx->model->findText);
            SetDlgItemTextA(hDlg, IDC_REPLACE_WITH, ctx->model->replaceText);
            CheckDlgButton(hDlg, IDC_REPLACE_MATCHCASE, ctx->model->matchCase ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_REPLACE_TRANSFORM_BS, ctx->model->transformBackslashes ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }
        case WM_COMMAND: {
            char fbuf[BTE_MAX_SEARCH], rbuf[BTE_MAX_SEARCH];
            GetDlgItemTextA(hDlg, IDC_REPLACE_FIND, fbuf, sizeof(fbuf));
            GetDlgItemTextA(hDlg, IDC_REPLACE_WITH, rbuf, sizeof(rbuf));
            bool mc = (IsDlgButtonChecked(hDlg, IDC_REPLACE_MATCHCASE) == BST_CHECKED);
            bool tbs = (IsDlgButtonChecked(hDlg, IDC_REPLACE_TRANSFORM_BS) == BST_CHECKED);
            ctx->model->vptr->setSearch(ctx->model, fbuf, rbuf, mc);
            ctx->model->vptr->setTransformBackslashes(ctx->model, tbs);
            switch (LOWORD(wParam)) {
                case IDC_REPLACE_NEXT:
                    view_find_next_ex(ctx->view, fbuf, mc, false, tbs);
                    return TRUE;
                case IDC_REPLACE_PREV:
                    view_find_next_ex(ctx->view, fbuf, mc, true, tbs);
                    return TRUE;
                case IDC_REPLACE_ONE: {
                    char decodedRepl[BTE_MAX_SEARCH * 2];
                    const char *effRepl = rbuf;
                    if (tbs) {
                        transform_backslashes_buf(rbuf, decodedRepl, sizeof(decodedRepl), true);
                        effRepl = decodedRepl;
                    }
                    SendMessageA(ctx->view->hwndEdit, EM_REPLACESEL, TRUE, (LPARAM)effRepl);
                    view_find_next_ex(ctx->view, fbuf, mc, false, tbs);
                    return TRUE;
                }
                case IDC_REPLACE_ALL: {
                    int n = view_replace_all_ex(ctx->view, fbuf, rbuf, mc, tbs);
                    char msgBuf[128];
                    snprintf(msgBuf, sizeof(msgBuf), "Replaced %d occurrence(s).", n);
                    MessageBoxA(hDlg, msgBuf, "Replace All", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                case IDCANCEL:
                    EndDialog(hDlg, IDCANCEL);
                    return TRUE;
            }
            break;
        }
    }
    return FALSE;
}

static INT_PTR CALLBACK goto_dlg_proc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    BteEditorView *view = (BteEditorView *)GetWindowLongPtrA(hDlg, GWLP_USERDATA);

    switch (msg) {
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_DRAWITEM:
            return handle_dark_dialog_msg(hDlg, msg, wParam, lParam);
        case WM_INITDIALOG: {
            apply_dark_dialog_theme(hDlg);
            view = (BteEditorView *)lParam;
            SetWindowLongPtrA(hDlg, GWLP_USERDATA, (LONG_PTR)view);
            char initBuf[64] = "1:1";
            if (view && view->hwndEdit) {
                CHARRANGE cr = { 0, 0 };
                SendMessage(view->hwndEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
                long line = (long)SendMessage(view->hwndEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
                long lineStart = (long)SendMessage(view->hwndEdit, EM_LINEINDEX, line, 0);
                long col = (lineStart >= 0 && cr.cpMax >= lineStart) ? (cr.cpMax - lineStart) : 0;
                snprintf(initBuf, sizeof(initBuf), "%ld:%ld", line + 1, col + 1);
            }
            SetDlgItemTextA(hDlg, IDC_GOTO_INPUT, initBuf);
            HWND hInput = GetDlgItem(hDlg, IDC_GOTO_INPUT);
            if (hInput) {
                SendMessage(hInput, EM_SETSEL, 0, -1);
                SetFocus(hInput);
            }
            return FALSE;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) {
                char buf[64];
                GetDlgItemTextA(hDlg, IDC_GOTO_INPUT, buf, sizeof(buf));
                int line = 1, col = 1;
                int parsed = sscanf(buf, "%d:%d", &line, &col);
                if (parsed < 1) {
                    parsed = sscanf(buf, "%d,%d", &line, &col);
                }
                if (parsed < 1) line = 1;
                if (parsed < 2) col = 1;
                EndDialog(hDlg, IDOK);
                if (view) {
                    view_goto_line_col(view, line, col);
                    if (view->hwndMain) {
                        PostMessage(view->hwndMain, WM_APP + 100, 0, (LPARAM)view->hwndEdit);
                    }
                }
                return TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL) {
                if (view && view->hwndEdit) SetFocus(view->hwndEdit);
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }
            break;
    }
    return FALSE;
}

static void view_highlight_syntax(BteEditorView *self, const char *filePath, const BteSettings *settings) {
    if (!self || !self->hwndEdit || !settings) return;
    if (!settings->syntaxHighlighting) {
        bte_syntax_clear_richedit(self->hwndEdit, self->hFont);
        return;
    }
    bte_syntax_highlight_richedit(self->hwndEdit, filePath, self->hFont);
}

static void view_show_find_dialog(BteEditorView *self, BteDocumentModel *model) {
    DialogCtx ctx = { self, model };
    DialogBoxParamA(self->hInstance, MAKEINTRESOURCEA(IDD_FIND), self->hwndMain, find_dlg_proc, (LPARAM)&ctx);
}

static void view_show_replace_dialog(BteEditorView *self, BteDocumentModel *model) {
    DialogCtx ctx = { self, model };
    DialogBoxParamA(self->hInstance, MAKEINTRESOURCEA(IDD_REPLACE), self->hwndMain, replace_dlg_proc, (LPARAM)&ctx);
}

static void view_show_goto_dialog(BteEditorView *self) {
    DialogBoxParamA(self->hInstance, MAKEINTRESOURCEA(IDD_GOTO), self->hwndMain, goto_dlg_proc, (LPARAM)self);
}

static HWND view_get_main_wnd(const BteEditorView *self) { return self->hwndMain; }
static HWND view_get_richedit(const BteEditorView *self) { return self->hwndEdit; }

static void view_destroy(void *obj) {
    BteEditorView *self = (BteEditorView *)obj;
    if (self->hFont && self->hFont != (HFONT)GetStockObject(ANSI_FIXED_FONT)) {
        DeleteObject(self->hFont);
    }
    if (self->hwndMain) {
        HBRUSH hBg = (HBRUSH)GetClassLongPtrA(self->hwndMain, GCLP_HBRBACKGROUND);
        if (hBg) {
            SetClassLongPtrA(self->hwndMain, GCLP_HBRBACKGROUND, 0);
            DeleteObject(hBg);
        }
    }
    if (g_hDlgBgBrush) { DeleteObject(g_hDlgBgBrush); g_hDlgBgBrush = NULL; }
    if (g_hDlgCtrlBrush) { DeleteObject(g_hDlgCtrlBrush); g_hDlgCtrlBrush = NULL; }
    if (self->hRichEditDll) {
        FreeLibrary(self->hRichEditDll);
    }
}

static const BteEditorViewVtbl g_view_vtbl = {
    view_create,
    view_layout,
    view_update_title,
    view_update_status,
    view_apply_settings,
    view_sync_menu_checks,
    view_sync_menu_checks_for_file,
    view_load_file,
    view_save_file,
    view_set_text,
    view_is_modified,
    view_set_modified,
    view_indent_selection,
    view_unindent_selection,
    view_tabs_to_spaces,
    view_spaces_to_tabs,
    view_find_next,
    view_replace_all,
    view_goto_line_col,
    view_highlight_syntax,
    view_show_find_dialog,
    view_show_replace_dialog,
    view_show_goto_dialog,
    view_get_main_wnd,
    view_get_richedit,
    view_find_next_ex,
    view_replace_all_ex
};

BteEditorView *bte_editor_view_new(void) {
    BteEditorView *v = (BteEditorView *)calloc(1, sizeof(BteEditorView));
    if (!v) return NULL;
    v->base.destroy = view_destroy;
    v->vptr = &g_view_vtbl;
    return v;
}

