#include "editor_controller.h"
#include "../view/syntax_highlighter.h"
#include "../resource.h"
#include <commdlg.h>
#include <richedit.h>
#include <objbase.h>

#ifndef COINIT_APARTMENTTHREADED
#define COINIT_APARTMENTTHREADED 0x2
#endif
#ifndef COINIT_DISABLE_OLE1DDE
#define COINIT_DISABLE_OLE1DDE 0x4
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* MinGW32 (GCC 6.3.0) headers often omit IFileDialog declarations; use dynamic shell32/comdlg32 + Explorer OFN */
typedef struct BteComdlgFilterSpec {
    LPCWSTR pszName;
    LPCWSTR pszSpec;
} BteComdlgFilterSpec;

typedef enum BteSigdn {
    BTE_SIGDN_FILESYSPATH = (int)0x80058000
} BteSigdn;

typedef enum BteFos {
    BTE_FOS_OVERWRITEPROMPT = 0x2,
    BTE_FOS_FORCEFILESYSTEM = 0x40,
    BTE_FOS_PATHMUSTEXIST   = 0x800,
    BTE_FOS_FILEMUSTEXIST   = 0x1000
} BteFos;

typedef struct BteShellItem BteShellItem;
typedef struct BteShellItemVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(BteShellItem *, REFIID, void **);
    ULONG   (STDMETHODCALLTYPE *AddRef)(BteShellItem *);
    ULONG   (STDMETHODCALLTYPE *Release)(BteShellItem *);
    HRESULT (STDMETHODCALLTYPE *BindToHandler)(BteShellItem *, void *, REFGUID, REFIID, void **);
    HRESULT (STDMETHODCALLTYPE *GetParent)(BteShellItem *, BteShellItem **);
    HRESULT (STDMETHODCALLTYPE *GetDisplayName)(BteShellItem *, BteSigdn, LPWSTR *);
    HRESULT (STDMETHODCALLTYPE *GetAttributes)(BteShellItem *, ULONG, ULONG *);
    HRESULT (STDMETHODCALLTYPE *Compare)(BteShellItem *, BteShellItem *, ULONG, int *);
} BteShellItemVtbl;

struct BteShellItem {
    const BteShellItemVtbl *lpVtbl;
};

typedef struct BteFileDialog BteFileDialog;
typedef struct BteFileDialogVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(BteFileDialog *, REFIID, void **);
    ULONG   (STDMETHODCALLTYPE *AddRef)(BteFileDialog *);
    ULONG   (STDMETHODCALLTYPE *Release)(BteFileDialog *);
    HRESULT (STDMETHODCALLTYPE *Show)(BteFileDialog *, HWND);
    HRESULT (STDMETHODCALLTYPE *SetFileTypes)(BteFileDialog *, UINT, const BteComdlgFilterSpec *);
    HRESULT (STDMETHODCALLTYPE *SetFileTypeIndex)(BteFileDialog *, UINT);
    HRESULT (STDMETHODCALLTYPE *GetFileTypeIndex)(BteFileDialog *, UINT *);
    HRESULT (STDMETHODCALLTYPE *Advise)(BteFileDialog *, void *, DWORD *);
    HRESULT (STDMETHODCALLTYPE *Unadvise)(BteFileDialog *, DWORD);
    HRESULT (STDMETHODCALLTYPE *SetOptions)(BteFileDialog *, DWORD);
    HRESULT (STDMETHODCALLTYPE *GetOptions)(BteFileDialog *, DWORD *);
    HRESULT (STDMETHODCALLTYPE *SetDefaultFolder)(BteFileDialog *, BteShellItem *);
    HRESULT (STDMETHODCALLTYPE *SetFolder)(BteFileDialog *, BteShellItem *);
    HRESULT (STDMETHODCALLTYPE *GetFolder)(BteFileDialog *, BteShellItem **);
    HRESULT (STDMETHODCALLTYPE *GetCurrentSelection)(BteFileDialog *, BteShellItem **);
    HRESULT (STDMETHODCALLTYPE *SetFileName)(BteFileDialog *, LPCWSTR);
    HRESULT (STDMETHODCALLTYPE *GetFileName)(BteFileDialog *, LPWSTR *);
    HRESULT (STDMETHODCALLTYPE *SetTitle)(BteFileDialog *, LPCWSTR);
    HRESULT (STDMETHODCALLTYPE *SetOkButtonLabel)(BteFileDialog *, LPCWSTR);
    HRESULT (STDMETHODCALLTYPE *SetFileNameLabel)(BteFileDialog *, LPCWSTR);
    HRESULT (STDMETHODCALLTYPE *GetResult)(BteFileDialog *, BteShellItem **);
    HRESULT (STDMETHODCALLTYPE *AddPlace)(BteFileDialog *, BteShellItem *, int);
    HRESULT (STDMETHODCALLTYPE *SetDefaultExtension)(BteFileDialog *, LPCWSTR);
    HRESULT (STDMETHODCALLTYPE *Close)(BteFileDialog *, HRESULT);
    HRESULT (STDMETHODCALLTYPE *SetClientGuid)(BteFileDialog *, REFGUID);
    HRESULT (STDMETHODCALLTYPE *ClearClientData)(BteFileDialog *);
    HRESULT (STDMETHODCALLTYPE *SetFilter)(BteFileDialog *, void *);
} BteFileDialogVtbl;

struct BteFileDialog {
    const BteFileDialogVtbl *lpVtbl;
};

typedef HRESULT (WINAPI *PFN_SHCreateItemFromParsingName)(PCWSTR, void *, REFIID, void **);

static const CLSID BTE_CLSID_FileOpenDialog = {0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
static const CLSID BTE_CLSID_FileSaveDialog = {0xC0B4E2F3, 0xBA21, 0x4773, {0x8D, 0xBA, 0x33, 0x5E, 0xC9, 0x46, 0xEB, 0x8B}};
static const IID   BTE_IID_IFileDialog      = {0x42F85136, 0xDB7E, 0x439C, {0x85, 0xF1, 0xE4, 0x07, 0x5D, 0x13, 0x5F, 0xC8}};
static const IID   BTE_IID_IShellItem       = {0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};

static bool modern_file_dialog(HWND owner, bool isOpen, const char *title,
                               const char *defaultExt, const char *initialPath,
                               char *outPath, size_t outCap) {
    if (!outPath || outCap == 0) return false;
    outPath[0] = '\0';

    HRESULT hrCo = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool shouldUninit = SUCCEEDED(hrCo);

    HMODULE hShell32 = GetModuleHandleA("shell32.dll");
    PFN_SHCreateItemFromParsingName pfnCreateItem = hShell32
        ? (PFN_SHCreateItemFromParsingName)GetProcAddress(hShell32, "SHCreateItemFromParsingName")
        : NULL;

    if (hrCo == S_OK || hrCo == S_FALSE || hrCo == RPC_E_CHANGED_MODE) {
        const CLSID *clsid = isOpen ? &BTE_CLSID_FileOpenDialog : &BTE_CLSID_FileSaveDialog;
        BteFileDialog *pfd = NULL;
        HRESULT hr = CoCreateInstance(clsid, NULL, CLSCTX_INPROC_SERVER, &BTE_IID_IFileDialog, (void **)&pfd);
        if (SUCCEEDED(hr) && pfd) {
            DWORD opts = 0;
            if (SUCCEEDED(pfd->lpVtbl->GetOptions(pfd, &opts))) {
                opts |= BTE_FOS_FORCEFILESYSTEM | BTE_FOS_PATHMUSTEXIST;
                if (isOpen) {
                    opts |= BTE_FOS_FILEMUSTEXIST;
                } else {
                    opts |= BTE_FOS_OVERWRITEPROMPT;
                }
                pfd->lpVtbl->SetOptions(pfd, opts);
            }

            static const BteComdlgFilterSpec rgSpec[] = {
                { L"C/H Source Files (*.c;*.h)", L"*.c;*.h" },
                { L"Text Files (*.txt)",          L"*.txt" },
                { L"All Files (*.*)",             L"*.*" }
            };
            pfd->lpVtbl->SetFileTypes(pfd, (UINT)(sizeof(rgSpec) / sizeof(rgSpec[0])), rgSpec);
            pfd->lpVtbl->SetFileTypeIndex(pfd, 1);

            if (defaultExt && defaultExt[0] != '\0') {
                WCHAR wExt[32] = {0};
                MultiByteToWideChar(CP_ACP, 0, defaultExt, -1, wExt, 32);
                pfd->lpVtbl->SetDefaultExtension(pfd, wExt);
            }

            if (title && title[0] != '\0') {
                WCHAR wTitle[128] = {0};
                MultiByteToWideChar(CP_ACP, 0, title, -1, wTitle, 128);
                pfd->lpVtbl->SetTitle(pfd, wTitle);
            }

            if (initialPath && initialPath[0] != '\0') {
                WCHAR wInit[MAX_PATH * 2] = {0};
                if (MultiByteToWideChar(CP_ACP, 0, initialPath, -1, wInit, MAX_PATH * 2) > 0) {
                    WCHAR *slash = wcsrchr(wInit, L'\\');
                    WCHAR *fslash = wcsrchr(wInit, L'/');
                    if (fslash && (!slash || fslash > slash)) slash = fslash;
                    if (slash) {
                        *slash = L'\0';
                        if (pfnCreateItem) {
                            BteShellItem *pFolder = NULL;
                            if (SUCCEEDED(pfnCreateItem(wInit, NULL, &BTE_IID_IShellItem, (void **)&pFolder)) && pFolder) {
                                pfd->lpVtbl->SetFolder(pfd, pFolder);
                                pFolder->lpVtbl->Release(pFolder);
                            }
                        }
                        if (!isOpen && slash[1] != L'\0') {
                            pfd->lpVtbl->SetFileName(pfd, slash + 1);
                        }
                    } else if (!isOpen) {
                        pfd->lpVtbl->SetFileName(pfd, wInit);
                    }
                }
            }

            hr = pfd->lpVtbl->Show(pfd, owner);
            if (SUCCEEDED(hr)) {
                BteShellItem *psi = NULL;
                hr = pfd->lpVtbl->GetResult(pfd, &psi);
                if (SUCCEEDED(hr) && psi) {
                    PWSTR pszPath = NULL;
                    hr = psi->lpVtbl->GetDisplayName(psi, BTE_SIGDN_FILESYSPATH, &pszPath);
                    if (SUCCEEDED(hr) && pszPath) {
                        int n = WideCharToMultiByte(CP_ACP, 0, pszPath, -1, outPath, (int)outCap, NULL, NULL);
                        CoTaskMemFree(pszPath);
                        psi->lpVtbl->Release(psi);
                        pfd->lpVtbl->Release(pfd);
                        if (shouldUninit) CoUninitialize();
                        return n > 0;
                    }
                    psi->lpVtbl->Release(psi);
                }
                pfd->lpVtbl->Release(pfd);
                if (shouldUninit) CoUninitialize();
                return false;
            }
            pfd->lpVtbl->Release(pfd);
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
                if (shouldUninit) CoUninitialize();
                return false;
            }
        }
    }

    if (shouldUninit) CoUninitialize();

    /* Fallback to standard Explorer-style common dialog */
    char path[MAX_PATH] = "";
    if (initialPath && initialPath[0] != '\0') {
        strncpy(path, initialPath, MAX_PATH - 1);
        path[MAX_PATH - 1] = '\0';
    }
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrTitle = title;
    ofn.lpstrFilter = "C/H Source Files (*.c;*.h)\0*.c;*.h\0Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    if (isOpen) {
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
        if (!GetOpenFileNameA(&ofn)) return false;
    } else {
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
        ofn.lpstrDefExt = defaultExt;
        if (!GetSaveFileNameA(&ofn)) return false;
    }
    strncpy(outPath, path, outCap - 1);
    outPath[outCap - 1] = '\0';
    return true;
}

static bool cmd_file_save_as(BteEditorController *self);
static void cmd_file_save(BteEditorController *self);

static bool confirm_discard_changes(BteEditorController *self) {
    if (!self || !self->model || !self->view) return true;
    bool dirty = self->model->vptr->isDirty(self->model) || self->view->vptr->isModified(self->view);
    if (!dirty) return true;
    HWND hwndMain = self->view->vptr->getMainWnd(self->view);
    int res = MessageBoxA(
        hwndMain,
        "Save changes to the current document?",
        "BTE Text Editor",
        MB_YESNOCANCEL | MB_ICONQUESTION
    );
    if (res == IDCANCEL) return false;
    if (res == IDYES) {
        cmd_file_save(self);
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
    const char *curPath = self->model->vptr->getPath(self->model);
    HWND owner = self->view->vptr->getMainWnd(self->view);
    if (modern_file_dialog(owner, true, "Open", NULL, curPath, path, sizeof(path))) {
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
    const char *curPath = self->model->vptr->getPath(self->model);
    HWND owner = self->view->vptr->getMainWnd(self->view);
    if (!modern_file_dialog(owner, false, "Save As", "c", curPath, path, sizeof(path))) return false;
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
    if (!self->model || !self->model->vptr || !self->view || !self->view->vptr) return false;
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
    if (!self) return DefWindowProcA(hwnd, msg, wParam, lParam);
    HWND edit = self->view ? self->view->vptr->getRichEdit(self->view) : NULL;
    BteSettings *settings = self->model ? self->model->vptr->getSettings(self->model) : NULL;

    switch (msg) {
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
            if (nm && nm->code == EN_SELCHANGE && self->view) {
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
                case IDM_EDIT_CUT:       if (edit) SendMessage(edit, WM_CUT, 0, 0); return 0;
                case IDM_EDIT_COPY:      if (edit) SendMessage(edit, WM_COPY, 0, 0); return 0;
                case IDM_EDIT_PASTE:     if (edit) SendMessage(edit, WM_PASTE, 0, 0); return 0;
                case IDM_EDIT_SELECTALL: if (edit) SendMessage(edit, EM_SETSEL, 0, -1); return 0;

                case IDM_EDIT_FIND:
                    if (self->view && self->model) self->view->vptr->showFindDialog(self->view, self->model);
                    return 0;
                case IDM_EDIT_REPLACE:
                    if (self->view && self->model) self->view->vptr->showReplaceDialog(self->view, self->model);
                    return 0;
                case IDM_EDIT_GOTO:
                    if (self->view) self->view->vptr->showGoToDialog(self->view);
                    return 0;
                case IDM_EDIT_FINDNEXT:
                    if (self->view && self->model) self->view->vptr->findNextEx(self->view, self->model->findText, self->model->matchCase, false, self->model->transformBackslashes);
                    return 0;
                case IDM_EDIT_FINDPREV:
                    if (self->view && self->model) self->view->vptr->findNextEx(self->view, self->model->findText, self->model->matchCase, true, self->model->transformBackslashes);
                    return 0;
                case IDM_EDIT_REPLACEALL: {
                    if (self->view && self->model) {
                        int n = self->view->vptr->replaceAllEx(self->view, self->model->findText, self->model->replaceText, self->model->matchCase, self->model->transformBackslashes);
                        char buf[128];
                        snprintf(buf, sizeof(buf), "Replaced %d occurrence(s).", n);
                        MessageBoxA(hwnd, buf, "Replace All", MB_OK | MB_ICONINFORMATION);
                    }
                    return 0;
                }
                case IDM_EDIT_INDENT:
                    if (self->view && settings) self->view->vptr->indentSelection(self->view, settings);
                    return 0;
                case IDM_EDIT_UNINDENT:
                    if (self->view && settings) self->view->vptr->unindentSelection(self->view, settings);
                    return 0;
                case IDM_EDIT_TABS_TO_SPACES:
                    if (self->view && settings) self->view->vptr->tabsToSpaces(self->view, settings);
                    return 0;
                case IDM_EDIT_SPACES_TO_TABS:
                    if (self->view && settings) self->view->vptr->spacesToTabs(self->view, settings);
                    return 0;

                case IDM_SETTINGS_STATUSBAR:
                    if (settings && self->view) {
                        settings->statusBar = !settings->statusBar;
                        self->view->vptr->applySettings(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_WORDWRAP:
                    if (settings && self->view) {
                        settings->wordWrap = !settings->wordWrap;
                        self->view->vptr->applySettings(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_TABSTOSPACES:
                    if (settings && self->view) {
                        settings->insertTabsAsSpaces = !settings->insertTabsAsSpaces;
                        self->view->vptr->syncMenuChecks(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_AUTOINDENT:
                    if (settings && self->view) {
                        settings->autoIndent = !settings->autoIndent;
                        self->view->vptr->syncMenuChecks(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_TABSIZE_2:
                    if (settings && self->view) {
                        settings->tabSize = 2;
                        self->view->vptr->applySettings(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_TABSIZE_4:
                    if (settings && self->view) {
                        settings->tabSize = 4;
                        self->view->vptr->applySettings(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_TABSIZE_8:
                    if (settings && self->view) {
                        settings->tabSize = 8;
                        self->view->vptr->applySettings(self->view, settings);
                    }
                    return 0;
                case IDM_SETTINGS_SYNTAX: {
                    if (settings && self->view && self->model) {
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
                    }
                    return 0;
                }
            }
            if (HIWORD(wParam) == EN_CHANGE && self->model && self->view) {
                bool mod = self->view->vptr->isModified(self->view);
                self->model->vptr->setDirty(self->model, mod);
                self->view->vptr->updateTitle(self->view, self->model->vptr->getPath(self->model), mod);
                self->view->vptr->updateStatus(self->view);
                BteSettings *st = self->model->vptr->getSettings(self->model);
                const char *curPath = self->model->vptr->getPath(self->model);
                if (st && st->syntaxHighlighting && bte_syntax_is_c_like(curPath)) {
                    SetTimer(hwnd, 1, 120, NULL);
                }
            }
            break;
        }

        case WM_CLOSE:
            if (!confirm_discard_changes(self)) return 0;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static HACCEL ctrl_get_accel(const BteEditorController *self) { return self ? self->hAccel : NULL; }
static HWND ctrl_get_main_wnd(const BteEditorController *self) { return (self && self->view) ? self->view->vptr->getMainWnd(self->view) : NULL; }

static void ctrl_destroy(void *obj) {
    BteEditorController *self = (BteEditorController *)obj;
    if (!self) return;
    bte_destroy(self->view);
    self->view = NULL;
    bte_destroy(self->model);
    self->model = NULL;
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
