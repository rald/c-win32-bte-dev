#include "editor_controller.h"
#include "../resource.h"
#include <commdlg.h>
#include <richedit.h>
#include <stdio.h>

#ifndef ODS_HOTLIGHT
#define ODS_HOTLIGHT 0x0040
#endif
#ifndef ODS_NOACCEL
#define ODS_NOACCEL 0x0100
#endif
#ifndef DT_HIDEPREFIX
#define DT_HIDEPREFIX 0x00100000
#endif

static void strip_mnemonics_copy(const char *src, int srcLen, char *dst, size_t dstCap) {
    size_t di = 0;
    int i = 0;
    if (!src || !dst || dstCap == 0) {
        if (dst && dstCap > 0) dst[0] = '\0';
        return;
    }
    while (src[i] != '\0' && (srcLen < 0 || i < srcLen) && di + 1 < dstCap) {
        if (src[i] == '&') {
            if (src[i + 1] == '&') {
                dst[di++] = '&';
                i += 2;
                continue;
            }
            i++;
            continue;
        }
        dst[di++] = src[i++];
    }
    dst[di] = '\0';
}

static bool confirm_discard_changes(BteEditorController *self) {
    bool dirty = self->model->vptr->isDirty(self->model) || self->view->vptr->isModified(self->view);
    if (!dirty) return true;
    int res = MessageBoxA(
        self->view->vptr->getMainWnd(self->view),
        "Save changes to the current document?",
        "BTE Text Editor",
        MB_YESNOCANCEL | MB_ICONQUESTION
    );
    if (res == IDCANCEL) return false;
    if (res == IDYES) {
        SendMessage(self->view->vptr->getMainWnd(self->view), WM_COMMAND, IDM_FILE_SAVE, 0);
        return !(self->model->vptr->isDirty(self->model) || self->view->vptr->isModified(self->view));
    }
    return true;
}

static void cmd_file_new(BteEditorController *self) {
    if (!confirm_discard_changes(self)) return;
    self->model->vptr->reset(self->model);
    self->view->vptr->setText(self->view, "");
    self->view->vptr->updateTitle(self->view, NULL, false);
    self->view->vptr->updateStatus(self->view);
}

static void cmd_file_open(BteEditorController *self) {
    if (!confirm_discard_changes(self)) return;
    char path[MAX_PATH] = "";
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = self->view->vptr->getMainWnd(self->view);
    ofn.lpstrFilter = "Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        if (self->view->vptr->loadFile(self->view, path)) {
            self->model->vptr->setPath(self->model, path);
            self->model->vptr->setDirty(self->model, false);
            self->view->vptr->updateTitle(self->view, path, false);
            self->view->vptr->updateStatus(self->view);
            self->view->vptr->highlightSyntax(self->view, path, self->model->vptr->getSettings(self->model));
            HWND edit = self->view->vptr->getRichEdit(self->view);
            if (edit && IsWindow(edit)) {
                SetFocus(edit);
                SendMessage(edit, EM_SCROLLCARET, 0, 0);
            }
        }
    }
}

static bool cmd_file_save_as(BteEditorController *self) {
    char path[MAX_PATH] = "";
    strncpy(path, self->model->vptr->getPath(self->model), MAX_PATH - 1);
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = self->view->vptr->getMainWnd(self->view);
    ofn.lpstrFilter = "Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt = "txt";
    if (!GetSaveFileNameA(&ofn)) return false;
    if (self->view->vptr->saveFile(self->view, path)) {
        self->model->vptr->setPath(self->model, path);
        self->model->vptr->setDirty(self->model, false);
        self->view->vptr->updateTitle(self->view, path, false);
        return true;
    }
    return false;
}

static void cmd_file_save(BteEditorController *self) {
    const char *path = self->model->vptr->getPath(self->model);
    if (!path || path[0] == '\0') {
        cmd_file_save_as(self);
        return;
    }
    if (self->view->vptr->saveFile(self->view, path)) {
        self->model->vptr->setDirty(self->model, false);
        self->view->vptr->updateTitle(self->view, path, false);
    }
}

static bool ctrl_init(BteEditorController *self, HINSTANCE hInstance) {
    self->hInstance = hInstance;
    self->hAccel = LoadAcceleratorsA(hInstance, MAKEINTRESOURCEA(IDR_ACCEL));
    self->model = bte_document_model_new();
    self->view = bte_editor_view_new();
    if (!self->model || !self->view) return false;
    if (!self->view->vptr->create(self->view, hInstance, self)) return false;
    self->view->vptr->applySettings(self->view, self->model->vptr->getSettings(self->model));
    self->view->vptr->updateTitle(self->view, NULL, false);
    self->view->vptr->updateStatus(self->view);
    return true;
}

static void parse_cmdline_target(const char *cmdLine, char *outPath, size_t pathCap, int *outLine, int *outCol) {
    outPath[0] = '\0';
    *outLine = 0;
    *outCol = 0;
    if (!cmdLine) return;

    const char *p = cmdLine;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0') return;

    char token[MAX_PATH * 2];
    size_t ti = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && ti + 1 < sizeof(token)) {
            token[ti++] = *p++;
        }
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && ti + 1 < sizeof(token)) {
            token[ti++] = *p++;
        }
    }
    token[ti] = '\0';

    /* Optional trailing :line[:col] on the path token */
    char *colon1 = strrchr(token, ':');
    if (colon1 && colon1 > token + 1) {
        char *endp = NULL;
        long val = strtol(colon1 + 1, &endp, 10);
        if (endp && *endp == '\0' && val > 0) {
            *outLine = (int)val;
            *colon1 = '\0';
        }
    }

    strncpy(outPath, token, pathCap - 1);
    outPath[pathCap - 1] = '\0';

    /* Optional separate +line or line:col argument */
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '\0') {
        int line = 0, col = 0;
        if (*p == '+') {
            if (sscanf(p + 1, "%d:%d", &line, &col) >= 1 && line > 0) {
                *outLine = line;
                if (col > 0) *outCol = col;
            }
        } else if (sscanf(p, "%d:%d", &line, &col) >= 1 && line > 0) {
            *outLine = line;
            if (col > 0) *outCol = col;
        }
    }
}

static void ctrl_open_from_cmdline(BteEditorController *self, const char *cmdLine) {
    if (!self || !self->view || !self->model) return;
    char path[MAX_PATH];
    int line = 0, col = 0;
    parse_cmdline_target(cmdLine, path, sizeof(path), &line, &col);
    if (path[0] == '\0') return;

    if (self->view->vptr->loadFile(self->view, path)) {
        self->model->vptr->setPath(self->model, path);
        self->model->vptr->setDirty(self->model, false);
        self->view->vptr->updateTitle(self->view, path, false);
        self->view->vptr->highlightSyntax(self->view, path, self->model->vptr->getSettings(self->model));
    } else {
        self->model->vptr->setPath(self->model, path);
        self->view->vptr->updateTitle(self->view, path, false);
    }

    if (line > 0) {
        self->view->vptr->goToLineCol(self->view, line, col > 0 ? col : 1);
    } else {
        HWND edit = self->view->vptr->getRichEdit(self->view);
        if (edit && IsWindow(edit)) {
            SetFocus(edit);
            SendMessage(edit, EM_SCROLLCARET, 0, 0);
        }
    }
    self->view->vptr->updateStatus(self->view);
}

static LRESULT ctrl_handle_message(BteEditorController *self, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    HWND edit = self->view ? self->view->vptr->getRichEdit(self->view) : NULL;
    BteSettings *settings = self->model ? self->model->vptr->getSettings(self->model) : NULL;

    switch (msg) {
        case 0x0091: /* WM_UAHDRAWMENU */ {
            MENUBARINFO mbi;
            memset(&mbi, 0, sizeof(mbi));
            mbi.cbSize = sizeof(mbi);
            if (GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) {
                typedef struct { HDC hdc; HMENU hmenu; DWORD dwFlags; } UAHM_LOCAL;
                UAHM_LOCAL *p = (UAHM_LOCAL *)lParam;
                if (p && p->hdc) {
                    RECT rcWin;
                    GetWindowRect(hwnd, &rcWin);
                    RECT rcMenu = mbi.rcBar;
                    OffsetRect(&rcMenu, -rcWin.left, -rcWin.top);
                    rcMenu.left = 0;
                    rcMenu.right = rcWin.right - rcWin.left;
                    HBRUSH hBg = CreateSolidBrush(RGB(45, 45, 48));
                    FillRect(p->hdc, &rcMenu, hBg);
                    DeleteObject(hBg);
                    return 1;
                }
            }
            break;
        }
        case 0x0092: /* WM_UAHDRAWMENUITEM */ {
            typedef struct {
                DRAWITEMSTRUCT dis;
                struct { HMENU hmenu; HDC hdc; DWORD dwFlags; } um;
            } UAHDM_LOCAL;
            UAHDM_LOCAL *p = (UAHDM_LOCAL *)lParam;
            if (p && p->um.hmenu && p->dis.hDC) {
                int idx = ((int *)((char *)p + sizeof(DRAWITEMSTRUCT) + sizeof(p->um)))[0];
                wchar_t wbuf[256] = { 0 };
                MENUITEMINFOW mii;
                memset(&mii, 0, sizeof(mii));
                mii.cbSize = sizeof(mii);
                mii.fMask = MIIM_STRING;
                mii.dwTypeData = wbuf;
                mii.cch = 255;
                GetMenuItemInfoW(p->um.hmenu, (UINT)idx, TRUE, &mii);
                BOOL hot = (p->dis.itemState & (ODS_HOTLIGHT | ODS_SELECTED)) != 0;
                HBRUSH hBg = CreateSolidBrush(hot ? RGB(62, 62, 66) : RGB(45, 45, 48));
                FillRect(p->dis.hDC, &p->dis.rcItem, hBg);
                DeleteObject(hBg);
                DWORD dt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
                if (p->dis.itemState & ODS_NOACCEL) dt |= DT_HIDEPREFIX;
                SetBkMode(p->dis.hDC, TRANSPARENT);
                SetTextColor(p->dis.hDC, hot ? RGB(255, 255, 255) : RGB(225, 225, 225));
                DrawTextW(p->dis.hDC, wbuf, -1, &p->dis.rcItem, dt);
                return 1;
            }
            break;
        }
        case 0x0094: /* WM_UAHMEASUREMENUITEM */ {
            LRESULT lr = DefWindowProcA(hwnd, msg, wParam, lParam);
            return lr;
        }
        case WM_MEASUREITEM: {
            LPMEASUREITEMSTRUCT mis = (LPMEASUREITEMSTRUCT)lParam;
            if (mis && mis->CtlType == ODT_MENU) {
                if (mis->itemData == 1) {
                    mis->itemWidth = 80;
                    mis->itemHeight = 7;
                    return TRUE;
                }
                const char *label = (const char *)(ULONG_PTR)mis->itemData;
                HDC hdc = GetDC(hwnd);
                HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
                HFONT hOld = hFont ? (HFONT)SelectObject(hdc, hFont) : NULL;
                int nameW = 120;
                int accelW = 0;
                if (label && hdc) {
                    const char *tab = strchr(label, '\t');
                    char cleanName[256];
                    char cleanAccel[128];
                    SIZE sz = { 0, 0 };
                    if (tab) {
                        int nameLen = (int)(tab - label);
                        strip_mnemonics_copy(label, nameLen, cleanName, sizeof(cleanName));
                        if (cleanName[0] != '\0') {
                            GetTextExtentPoint32A(hdc, cleanName, (int)strlen(cleanName), &sz);
                            nameW = sz.cx;
                        }
                        strip_mnemonics_copy(tab + 1, -1, cleanAccel, sizeof(cleanAccel));
                        if (cleanAccel[0] != '\0') {
                            GetTextExtentPoint32A(hdc, cleanAccel, (int)strlen(cleanAccel), &sz);
                            accelW = sz.cx;
                        }
                    } else {
                        strip_mnemonics_copy(label, -1, cleanName, sizeof(cleanName));
                        GetTextExtentPoint32A(hdc, cleanName, (int)strlen(cleanName), &sz);
                        nameW = sz.cx;
                    }
                }
                if (hOld) SelectObject(hdc, hOld);
                if (hdc) ReleaseDC(hwnd, hdc);
                mis->itemWidth = nameW + (accelW > 0 ? (accelW + 76) : 56);
                if (mis->itemWidth < 160) mis->itemWidth = 160;
                mis->itemHeight = 24;
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
            if (dis && dis->CtlType == ODT_MENU) {
                if (dis->itemData == 1) {
                    HBRUSH hBg = CreateSolidBrush(RGB(43, 43, 46));
                    FillRect(dis->hDC, &dis->rcItem, hBg);
                    DeleteObject(hBg);
                    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(70, 70, 74));
                    HPEN hOld = (HPEN)SelectObject(dis->hDC, hPen);
                    int y = (dis->rcItem.top + dis->rcItem.bottom) / 2;
                    MoveToEx(dis->hDC, dis->rcItem.left + 8, y, NULL);
                    LineTo(dis->hDC, dis->rcItem.right - 8, y);
                    SelectObject(dis->hDC, hOld);
                    DeleteObject(hPen);
                    return TRUE;
                }
                const char *label = (const char *)(ULONG_PTR)dis->itemData;
                BOOL hot = (dis->itemState & (ODS_SELECTED | ODS_HOTLIGHT)) != 0;
                BOOL checked = (dis->itemState & ODS_CHECKED) != 0;
                HBRUSH hBg = CreateSolidBrush(hot ? RGB(62, 62, 66) : RGB(43, 43, 46));
                FillRect(dis->hDC, &dis->rcItem, hBg);
                DeleteObject(hBg);

                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, hot ? RGB(255, 255, 255) : RGB(225, 225, 225));

                if (checked) {
                    RECT chk = dis->rcItem;
                    chk.left += 6;
                    chk.right = chk.left + 16;
                    DrawTextA(dis->hDC, "v", 1, &chk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                if (label) {
                    const char *tab = strchr(label, '\t');
                    RECT tr = dis->rcItem;
                    tr.left += 26;
                    tr.right -= 14;
                    char cleanName[256];
                    if (tab) {
                        int nameLen = (int)(tab - label);
                        char cleanAccel[128];
                        strip_mnemonics_copy(label, nameLen, cleanName, sizeof(cleanName));
                        strip_mnemonics_copy(tab + 1, -1, cleanAccel, sizeof(cleanAccel));

                        SIZE accelSz = { 0, 0 };
                        if (cleanAccel[0] != '\0') {
                            GetTextExtentPoint32A(dis->hDC, cleanAccel, (int)strlen(cleanAccel), &accelSz);
                        }
                        int accelColW = accelSz.cx + 12;
                        RECT nameRect = tr;
                        nameRect.right = tr.right - accelColW;
                        if (nameRect.right < nameRect.left + 20) nameRect.right = nameRect.left + 20;
                        DrawTextA(dis->hDC, cleanName, -1, &nameRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                        RECT accelRect = tr;
                        accelRect.left = nameRect.right + 4;
                        SetTextColor(dis->hDC, hot ? RGB(230, 230, 230) : RGB(155, 155, 160));
                        DrawTextA(dis->hDC, cleanAccel, -1, &accelRect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    } else {
                        strip_mnemonics_copy(label, -1, cleanName, sizeof(cleanName));
                        DrawTextA(dis->hDC, cleanName, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    }
                }
                return TRUE;
            }
            break;
        }
        case WM_NCPAINT: {
            LRESULT lr = DefWindowProcA(hwnd, msg, wParam, lParam);
            MENUBARINFO mbi;
            memset(&mbi, 0, sizeof(mbi));
            mbi.cbSize = sizeof(mbi);
            if (GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) {
                RECT rcWin;
                GetWindowRect(hwnd, &rcWin);
                HDC hdc = GetWindowDC(hwnd);
                if (hdc) {
                    RECT rcBar = mbi.rcBar;
                    OffsetRect(&rcBar, -rcWin.left, -rcWin.top);
                    /* Expand slightly to cover the full menu bar container strip */
                    rcBar.left = 0;
                    rcBar.right = rcWin.right - rcWin.left;
                    HBRUSH hBarBrush = CreateSolidBrush(RGB(45, 45, 48));
                    FillRect(hdc, &rcBar, hBarBrush);
                    DeleteObject(hBarBrush);

                    /* Dark menu bottom border & seam fill */
                    {
                        RECT rcBottom = { 0, rcBar.bottom - 2, rcWin.right - rcWin.left, rcBar.bottom + 2 };
                        HBRUSH hBot = CreateSolidBrush(RGB(45, 45, 48));
                        FillRect(hdc, &rcBottom, hBot);
                        DeleteObject(hBot);
                    }
                    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(45, 45, 48));
                    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
                    MoveToEx(hdc, 0, rcBar.bottom - 1, NULL);
                    LineTo(hdc, rcWin.right - rcWin.left, rcBar.bottom - 1);
                    SelectObject(hdc, hOldPen);
                    DeleteObject(hPen);

                    /* Redraw top-level menu bar labels */
                    HMENU hMenu = GetMenu(hwnd);
                    if (hMenu) {
                        int count = GetMenuItemCount(hMenu);
                        HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
                        HFONT hOldFont = hFont ? (HFONT)SelectObject(hdc, hFont) : NULL;
                        SetBkMode(hdc, TRANSPARENT);
                        for (int i = 0; i < count; i++) {
                            RECT rcItem;
                            if (GetMenuItemRect(hwnd, hMenu, (UINT)i, &rcItem)) {
                                OffsetRect(&rcItem, -rcWin.left, -rcWin.top);
                                char textBuf[128] = { 0 };
                                GetMenuStringA(hMenu, (UINT)i, textBuf, sizeof(textBuf) - 1, MF_BYPOSITION);
                                SetTextColor(hdc, RGB(225, 225, 225));
                                char cleanTop[128];
                                strip_mnemonics_copy(textBuf, -1, cleanTop, sizeof(cleanTop));
                                DrawTextA(hdc, cleanTop, -1, &rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                            }
                        }
                        if (hOldFont) SelectObject(hdc, hOldFont);
                    }
                    ReleaseDC(hwnd, hdc);
                }
            }
            /* Paint dark outer border frame, top seam, and right edge over non-client window edge */
            {
                RECT rcWin;
                GetWindowRect(hwnd, &rcWin);
                int w = rcWin.right - rcWin.left;
                int h = rcWin.bottom - rcWin.top;
                HDC hdc = GetWindowDC(hwnd);
                if (hdc && w > 0 && h > 0) {
                    int bx = GetSystemMetrics(SM_CXFRAME);
                    int by = GetSystemMetrics(SM_CYFRAME);
                    if (bx < 4) bx = 4;
                    if (by < 4) by = 4;

                    /* Top border / edit top seam fill in dark mode */
                    RECT rcTopEdge = { 0, 0, w, by };
                    HBRUSH hTop = CreateSolidBrush(RGB(45, 45, 48));
                    FillRect(hdc, &rcTopEdge, hTop);
                    DeleteObject(hTop);

                    RECT rcRightEdge = { w - bx, 0, w, h };
                    HBRUSH hEdge = CreateSolidBrush(RGB(45, 45, 48));
                    FillRect(hdc, &rcRightEdge, hEdge);
                    DeleteObject(hEdge);

                    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(62, 62, 66));
                    HPEN hOld = (HPEN)SelectObject(hdc, hPen);
                    HBRUSH hNull = (HBRUSH)GetStockObject(NULL_BRUSH);
                    HBRUSH hOldB = (HBRUSH)SelectObject(hdc, hNull);
                    Rectangle(hdc, 0, 0, w, h);
                    SelectObject(hdc, hOldB);
                    SelectObject(hdc, hOld);
                    DeleteObject(hPen);
                    ReleaseDC(hwnd, hdc);
                }
            }
            return lr;
        }
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH hBg = CreateSolidBrush(RGB(45, 45, 48));
            FillRect(hdc, &rc, hBg);
            DeleteObject(hBg);
            if (self->view && self->view->hwndEdit && IsWindowVisible(self->view->hwndEdit)) {
                RECT er;
                if (GetWindowRect(self->view->hwndEdit, &er)) {
                    POINT tl = { er.left, er.top };
                    POINT br = { er.right, er.bottom };
                    ScreenToClient(hwnd, &tl);
                    ScreenToClient(hwnd, &br);
                    /* Fill top strip above editor in client area in dark */
                    if (tl.y > 0) {
                        RECT rcTop = { 0, 0, rc.right, tl.y };
                        HBRUSH hT = CreateSolidBrush(RGB(45, 45, 48));
                        FillRect(hdc, &rcTop, hT);
                        DeleteObject(hT);
                    }
                    /* Fill right strip from editor right edge to client right edge in dark */
                    if (br.x < rc.right) {
                        RECT rcRight = { br.x, 0, rc.right, rc.bottom };
                        HBRUSH hR = CreateSolidBrush(RGB(45, 45, 48));
                        FillRect(hdc, &rcRight, hR);
                        DeleteObject(hR);
                    }
                    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(45, 45, 48));
                    HPEN hOld = (HPEN)SelectObject(hdc, hPen);
                    HBRUSH hNull = (HBRUSH)GetStockObject(NULL_BRUSH);
                    HBRUSH hOldB = (HBRUSH)SelectObject(hdc, hNull);
                    Rectangle(hdc, tl.x - 1, tl.y - 1, br.x + 1, br.y + 1);
                    SelectObject(hdc, hOldB);
                    SelectObject(hdc, hOld);
                    DeleteObject(hPen);
                }
            }
            return 1;
        }
        case WM_SIZE:
            if (self->view) self->view->vptr->layout(self->view);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;

        case WM_APP + 100: {
            HWND targetEdit = (HWND)lParam;
            if (!targetEdit && self->view) targetEdit = self->view->vptr->getRichEdit(self->view);
            if (targetEdit && IsWindow(targetEdit)) {
                SetFocus(targetEdit);
                SendMessage(targetEdit, EM_SCROLLCARET, 0, 0);
            }
            return 0;
        }

        case WM_NOTIFY: {
            NMHDR *nm = (NMHDR *)lParam;
            if (nm && nm->code == EN_SELCHANGE) {
                self->view->vptr->updateStatus(self->view);
                SetTimer(hwnd, 1, 250, NULL);
            }
            break;
        }

        case WM_TIMER:
            if (wParam == 1) {
                KillTimer(hwnd, 1);
                if (self->view && self->model) {
                    self->view->vptr->highlightSyntax(
                        self->view,
                        self->model->vptr->getPath(self->model),
                        self->model->vptr->getSettings(self->model)
                    );
                }
                return 0;
            }
            break;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            switch (id) {
                case IDM_FILE_NEW:     cmd_file_new(self); return 0;
                case IDM_FILE_OPEN:    cmd_file_open(self); return 0;
                case IDM_FILE_SAVE:    cmd_file_save(self); return 0;
                case IDM_FILE_SAVEAS:  cmd_file_save_as(self); return 0;
                case IDM_FILE_EXIT:    PostMessage(hwnd, WM_CLOSE, 0, 0); return 0;

                case IDM_EDIT_UNDO:      SendMessage(edit, EM_UNDO, 0, 0); return 0;
                case IDM_EDIT_REDO:      SendMessage(edit, EM_REDO, 0, 0); return 0;
                case IDM_EDIT_CUT:       SendMessage(edit, WM_CUT, 0, 0); return 0;
                case IDM_EDIT_COPY:      SendMessage(edit, WM_COPY, 0, 0); return 0;
                case IDM_EDIT_PASTE:     SendMessage(edit, WM_PASTE, 0, 0); return 0;
                case IDM_EDIT_SELECTALL: SendMessage(edit, EM_SETSEL, 0, -1); return 0;

                case IDM_EDIT_FIND:
                    self->view->vptr->showFindDialog(self->view, self->model);
                    return 0;
                case IDM_EDIT_REPLACE:
                    self->view->vptr->showReplaceDialog(self->view, self->model);
                    return 0;
                case IDM_EDIT_GOTO:
                    self->view->vptr->showGoToDialog(self->view);
                    return 0;
                case IDM_EDIT_FINDNEXT:
                    self->view->vptr->findNext(self->view, self->model->findText, self->model->matchCase, false);
                    return 0;
                case IDM_EDIT_FINDPREV:
                    self->view->vptr->findNext(self->view, self->model->findText, self->model->matchCase, true);
                    return 0;
                case IDM_EDIT_REPLACEALL: {
                    int n = self->view->vptr->replaceAll(self->view, self->model->findText, self->model->replaceText, self->model->matchCase);
                    char buf[128];
                    snprintf(buf, sizeof(buf), "Replaced %d occurrence(s).", n);
                    MessageBoxA(hwnd, buf, "Replace All", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                case IDM_EDIT_INDENT:
                    self->view->vptr->indentSelection(self->view, settings);
                    return 0;
                case IDM_EDIT_UNINDENT:
                    self->view->vptr->unindentSelection(self->view, settings);
                    return 0;
                case IDM_EDIT_TABS_TO_SPACES:
                    self->view->vptr->tabsToSpaces(self->view, settings);
                    return 0;
                case IDM_EDIT_SPACES_TO_TABS:
                    self->view->vptr->spacesToTabs(self->view, settings);
                    return 0;

                case IDM_SETTINGS_STATUSBAR:
                    settings->statusBar = !settings->statusBar;
                    self->view->vptr->applySettings(self->view, settings);
                    return 0;
                case IDM_SETTINGS_WORDWRAP:
                    settings->wordWrap = !settings->wordWrap;
                    self->view->vptr->applySettings(self->view, settings);
                    return 0;
                case IDM_SETTINGS_TABSTOSPACES:
                    settings->insertTabsAsSpaces = !settings->insertTabsAsSpaces;
                    self->view->vptr->syncMenuChecks(self->view, settings);
                    return 0;
                case IDM_SETTINGS_TABSIZE_2:
                    settings->tabSize = 2;
                    self->view->vptr->applySettings(self->view, settings);
                    return 0;
                case IDM_SETTINGS_TABSIZE_4:
                    settings->tabSize = 4;
                    self->view->vptr->applySettings(self->view, settings);
                    return 0;
                case IDM_SETTINGS_TABSIZE_8:
                    settings->tabSize = 8;
                    self->view->vptr->applySettings(self->view, settings);
                    return 0;
                case IDM_SETTINGS_SYNTAX:
                    settings->syntaxHighlighting = !settings->syntaxHighlighting;
                    self->view->vptr->syncMenuChecks(self->view, settings);
                    if (settings->syntaxHighlighting) {
                        self->view->vptr->highlightSyntax(self->view, self->model->vptr->getPath(self->model), settings);
                    }
                    return 0;
            }
            if (HIWORD(wParam) == EN_CHANGE && self->model && self->view) {
                bool mod = self->view->vptr->isModified(self->view);
                self->model->vptr->setDirty(self->model, mod);
                self->view->vptr->updateTitle(self->view, self->model->vptr->getPath(self->model), mod);
                self->view->vptr->updateStatus(self->view);
            }
            break;
        }

        case WM_CLOSE:
            if (!confirm_discard_changes(self)) return 0;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static HACCEL ctrl_get_accel(const BteEditorController *self) { return self->hAccel; }
static HWND ctrl_get_main_wnd(const BteEditorController *self) { return self->view ? self->view->vptr->getMainWnd(self->view) : NULL; }

static void ctrl_destroy(void *obj) {
    BteEditorController *self = (BteEditorController *)obj;
    bte_destroy(self->view);
    bte_destroy(self->model);
}

static const BteEditorControllerVtbl g_ctrl_vtbl = {
    ctrl_init,
    ctrl_open_from_cmdline,
    ctrl_handle_message,
    ctrl_get_accel,
    ctrl_get_main_wnd
};

BteEditorController *bte_editor_controller_new(void) {
    BteEditorController *c = (BteEditorController *)calloc(1, sizeof(BteEditorController));
    if (!c) return NULL;
    c->base.destroy = ctrl_destroy;
    c->vptr = &g_ctrl_vtbl;
    return c;
}
