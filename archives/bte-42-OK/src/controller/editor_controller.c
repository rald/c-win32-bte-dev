#include "editor_controller.h"
#include "../view/syntax_highlighter.h"
#include "../view/dark_theme.h"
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
    self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), NULL);
    self->view->vptr->highlightSyntax(self->view, NULL, self->model->vptr->getSettings(self->model));
}

static void cmd_file_open(BteEditorController *self) {
    if (!confirm_discard_changes(self)) return;
    char path[MAX_PATH] = "";
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = self->view->vptr->getMainWnd(self->view);
    ofn.lpstrFilter = "C/H Source Files (*.c;*.h)\0*.c;*.h\0Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        if (self->view->vptr->loadFile(self->view, path)) {
            self->model->vptr->setPath(self->model, path);
            self->model->vptr->setDirty(self->model, false);
            self->view->vptr->updateTitle(self->view, path, false);
            self->view->vptr->updateStatus(self->view);
            self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), path);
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
    ofn.lpstrFilter = "C/H Source Files (*.c;*.h)\0*.c;*.h\0Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt = "c";
    if (!GetSaveFileNameA(&ofn)) return false;
    if (self->view->vptr->saveFile(self->view, path)) {
        self->model->vptr->setPath(self->model, path);
        self->model->vptr->setDirty(self->model, false);
        self->view->vptr->updateTitle(self->view, path, false);
        self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), path);
        self->view->vptr->highlightSyntax(self->view, path, self->model->vptr->getSettings(self->model));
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
    self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), NULL);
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
        self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), path);
        self->view->vptr->highlightSyntax(self->view, path, self->model->vptr->getSettings(self->model));
    } else {
        self->model->vptr->setPath(self->model, path);
        self->view->vptr->updateTitle(self->view, path, false);
        self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), path);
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
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, bte_dark_get_surface_brush());
            return 1;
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
                int nameW = 100;
                int accelW = 0;
                bool hasTab = false;
                if (label && hdc) {
                    const char *tab = strchr(label, '\t');
                    char cleanName[256];
                    char cleanAccel[128];
                    SIZE sz = { 0, 0 };
                    if (tab) {
                        hasTab = true;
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
                if (hasTab) {
                    mis->itemWidth = nameW + accelW + 76;
                    if (mis->itemWidth < 180) mis->itemWidth = 180;
                } else {
                    mis->itemWidth = nameW + 24;
                    if (mis->itemWidth < 40) mis->itemWidth = 40;
                }
                mis->itemHeight = 22;
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
            if (dis && dis->CtlType == ODT_MENU) {
                HDC hdc = dis->hDC;
                RECT rc = dis->rcItem;
                bool selected = (dis->itemState & (ODS_SELECTED | ODS_HOTLIGHT)) != 0;
                bool disabled = (dis->itemState & (ODS_DISABLED | ODS_GRAYED)) != 0;
                bool checked  = (dis->itemState & ODS_CHECKED) != 0;

                HBRUSH br = selected ? CreateSolidBrush(BTE_DARK_HOVER) : bte_dark_get_surface_brush();
                FillRect(hdc, &rc, br);
                if (selected) DeleteObject(br);

                if (dis->itemData == 1) {
                    int y = (rc.top + rc.bottom) / 2;
                    HPEN pen = CreatePen(PS_SOLID, 1, BTE_DARK_BORDER);
                    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
                    MoveToEx(hdc, rc.left + 8, y, NULL);
                    LineTo(hdc, rc.right - 8, y);
                    SelectObject(hdc, oldPen);
                    DeleteObject(pen);
                    return TRUE;
                }

                const char *label = (const char *)(ULONG_PTR)dis->itemData;
                if (label) {
                    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
                    HFONT hOldFont = hFont ? (HFONT)SelectObject(hdc, hFont) : NULL;
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, disabled ? BTE_DARK_TEXT_DIM : BTE_DARK_TEXT);

                    DWORD dtFlags = DT_SINGLELINE | DT_VCENTER;
                    if (dis->itemState & ODS_NOACCEL) dtFlags |= DT_HIDEPREFIX;

                    const char *tab = strchr(label, '\t');
                    if (tab) {
                        RECT rcName = rc;
                        rcName.left += 22;
                        rcName.right -= 12;
                        char nameBuf[256];
                        int nameLen = (int)(tab - label);
                        if (nameLen >= (int)sizeof(nameBuf)) nameLen = (int)sizeof(nameBuf) - 1;
                        memcpy(nameBuf, label, (size_t)nameLen);
                        nameBuf[nameLen] = '\0';
                        DrawTextA(hdc, nameBuf, -1, &rcName, dtFlags | DT_LEFT);

                        RECT rcAccel = rc;
                        rcAccel.right -= 16;
                        DrawTextA(hdc, tab + 1, -1, &rcAccel, dtFlags | DT_RIGHT | DT_NOPREFIX);
                    } else {
                        RECT rcText = rc;
                        rcText.left += (checked ? 22 : 10);
                        rcText.right -= 8;
                        DrawTextA(hdc, label, -1, &rcText, dtFlags | DT_LEFT);
                    }

                    if (checked) {
                        RECT rcChk = rc;
                        rcChk.left += 4;
                        rcChk.right = rc.left + 20;
                        DrawTextA(hdc, "v", -1, &rcChk, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
                    }

                    if (hOldFont) SelectObject(hdc, hOldFont);
                }
                return TRUE;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_ACTIVE || LOWORD(wParam) == WA_CLICKACTIVE) {
                HWND targetEdit = self->view ? self->view->vptr->getRichEdit(self->view) : NULL;
                if (targetEdit && IsWindow(targetEdit)) {
                    SetFocus(targetEdit);
                    PostMessage(hwnd, WM_APP + 100, 0, (LPARAM)targetEdit);
                }
            }
            break;

        case WM_SETFOCUS:
        case WM_LBUTTONDOWN: {
            HWND targetEdit = self->view ? self->view->vptr->getRichEdit(self->view) : NULL;
            if (targetEdit && IsWindow(targetEdit)) {
                SetFocus(targetEdit);
                return 0;
            }
            break;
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

                case IDM_EDIT_UNDO:
                    if (edit && SendMessage(edit, EM_CANUNDO, 0, 0)) {
                        SendMessage(edit, EM_UNDO, 0, 0);
                        SetFocus(edit);
                    }
                    return 0;
                case IDM_EDIT_REDO:
                    if (edit && SendMessage(edit, EM_CANREDO, 0, 0)) {
                        SendMessage(edit, EM_REDO, 0, 0);
                        SetFocus(edit);
                    }
                    return 0;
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
                case IDM_SETTINGS_AUTOINDENT:
                    settings->autoIndent = !settings->autoIndent;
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
                case IDM_SETTINGS_SYNTAX: {
                    const char *curPath = self->model->vptr->getPath(self->model);
                    if (!bte_syntax_is_c_like(curPath)) {
                        settings->syntaxHighlighting = false;
                        self->view->vptr->syncMenuChecksForFile(self->view, settings, curPath);
                        self->view->vptr->highlightSyntax(self->view, curPath, settings);
                        return 0;
                    }
                    settings->syntaxHighlighting = !settings->syntaxHighlighting;
                    self->view->vptr->syncMenuChecksForFile(self->view, settings, curPath);
                    self->view->vptr->highlightSyntax(self->view, curPath, settings);
                    return 0;
                }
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
            bte_dark_cleanup();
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
