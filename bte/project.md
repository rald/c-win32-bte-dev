# Project: BTE Text Editor
## src\main.c
```c
#include <windows.h>
#include "controller/editor_controller.h"

static BteEditorController *g_ctrl = NULL;

LRESULT CALLBACK Bte_MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lParam;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
    }
    BteEditorController *ctrl = (BteEditorController *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    if (!ctrl) ctrl = g_ctrl;
    if (ctrl && ctrl->vptr) {
        return ctrl->vptr->handleMessage(ctrl, hwnd, msg, wParam, lParam);
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    g_ctrl = bte_editor_controller_new();
    if (!g_ctrl) return 1;

    if (!g_ctrl->vptr->init(g_ctrl, hInstance)) {
        bte_destroy(g_ctrl);
        return 1;
    }
    if (lpCmdLine && lpCmdLine[0] != '\0') {
        g_ctrl->vptr->openFromCmdLine(g_ctrl, lpCmdLine);
    }

    MSG msg;
    HWND hwndMain = g_ctrl->vptr->getMainWnd(g_ctrl);
    HACCEL hAccel = g_ctrl->vptr->getAccel(g_ctrl);

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (!hAccel || !TranslateAcceleratorA(hwndMain, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    bte_destroy(g_ctrl);
    g_ctrl = NULL;
    return (int)msg.wParam;
}


```
## src\controller\editor_controller.c
```c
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
    if (!hShell32) hShell32 = LoadLibraryA("shell32.dll");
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
        char newPath[MAX_PATH] = "";
        HWND owner = self->view->vptr->getMainWnd(self->view);
        if (!modern_file_dialog(owner, false, "Save", "c", NULL, newPath, sizeof(newPath))) return;
        if (self->view->vptr->saveFile(self->view, newPath)) {
            self->model->vptr->setPath(self->model, newPath);
            self->model->vptr->setDirty(self->model, false);
            self->view->vptr->updateTitle(self->view, newPath, false);
            self->view->vptr->syncMenuChecksForFile(self->view, self->model->vptr->getSettings(self->model), newPath);
            self->view->vptr->highlightSyntax(self->view, newPath, self->model->vptr->getSettings(self->model));
        }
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
                    self->view->vptr->findNextEx(self->view, self->model->findText, self->model->matchCase, false, self->model->transformBackslashes);
                    return 0;
                case IDM_EDIT_FINDPREV:
                    self->view->vptr->findNextEx(self->view, self->model->findText, self->model->matchCase, true, self->model->transformBackslashes);
                    return 0;
                case IDM_EDIT_REPLACEALL: {
                    int n = self->view->vptr->replaceAllEx(self->view, self->model->findText, self->model->replaceText, self->model->matchCase, self->model->transformBackslashes);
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


```
## src\model\document_model.c
```c
#include "document_model.h"
#include <string.h>

static void model_reset(BteDocumentModel *self) {
    self->filePath[0] = '\0';
    self->dirty = false;
}

static void model_set_path(BteDocumentModel *self, const char *path) {
    if (path) {
        strncpy(self->filePath, path, BTE_MAX_PATH - 1);
        self->filePath[BTE_MAX_PATH - 1] = '\0';
    } else {
        self->filePath[0] = '\0';
    }
}

static const char *model_get_path(const BteDocumentModel *self) {
    return self->filePath;
}

static void model_set_dirty(BteDocumentModel *self, bool dirty) {
    self->dirty = dirty;
}

static bool model_is_dirty(const BteDocumentModel *self) {
    return self->dirty;
}

static BteSettings *model_get_settings(BteDocumentModel *self) {
    return &self->settings;
}

static void model_set_search(BteDocumentModel *self, const char *findText, const char *replaceText, bool matchCase) {
    if (findText) {
        strncpy(self->findText, findText, BTE_MAX_SEARCH - 1);
        self->findText[BTE_MAX_SEARCH - 1] = '\0';
    }
    if (replaceText) {
        strncpy(self->replaceText, replaceText, BTE_MAX_SEARCH - 1);
        self->replaceText[BTE_MAX_SEARCH - 1] = '\0';
    }
    self->matchCase = matchCase;
}

static void model_set_transform_backslashes(BteDocumentModel *self, bool transformBackslashes) {
    self->transformBackslashes = transformBackslashes;
}

static void model_destroy(void *obj) {
    (void)obj;
}

static const BteDocumentModelVtbl g_model_vtbl = {
    model_reset,
    model_set_path,
    model_get_path,
    model_set_dirty,
    model_is_dirty,
    model_get_settings,
    model_set_search,
    model_set_transform_backslashes
};

BteDocumentModel *bte_document_model_new(void) {
    BteDocumentModel *m = (BteDocumentModel *)calloc(1, sizeof(BteDocumentModel));
    if (!m) return NULL;
    m->base.destroy = model_destroy;
    m->vptr = &g_model_vtbl;
    m->settings.statusBar = true;
    m->settings.wordWrap = true;
    m->settings.insertTabsAsSpaces = false;
    m->settings.tabSize = 4;
    m->settings.syntaxHighlighting = true;
    m->settings.autoIndent = true;
    m->transformBackslashes = false;
    return m;
}


```
## src\view\editor_view.c
```c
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


```
## src\view\syntax_highlighter.c
```c
#include "syntax_highlighter.h"
#include <richedit.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifndef CFE_AUTOCOLOR
#define CFE_AUTOCOLOR 0x40000000
#endif

static const char *g_c_keywords[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "_Alignas", "_Alignof", "_Atomic",
    "_Bool", "_Complex", "_Generic", "_Imaginary", "_Noreturn",
    "_Static_assert", "_Thread_local", "bool", "true", "false"
};

static bool equals_ascii_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

bool bte_syntax_is_c_like(const char *filePath) {
    if (!filePath || !filePath[0]) return false;
    const char *dot = strrchr(filePath, '.');
    if (!dot || dot[1] == '\0') return false;
    const char *ext = dot + 1;
    return equals_ascii_ci(ext, "c") || equals_ascii_ci(ext, "h");
}

static bool is_ident_start(char c) {
    return isalpha((unsigned char)c) || c == '_';
}

static bool is_ident_part(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static bool is_keyword(const char *tok, size_t len) {
    if (len == 0 || len >= 32) return false;
    char buf[32];
    memcpy(buf, tok, len);
    buf[len] = '\0';
    size_t n = sizeof(g_c_keywords) / sizeof(g_c_keywords[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(buf, g_c_keywords[i]) == 0) return true;
    }
    return false;
}

static void populate_font_format(HWND hwndEdit, HFONT hFont, CHARFORMATA *cf, int dpiY) {
    if (!hFont || !cf) return;
    LOGFONTA lf;
    if (GetObjectA(hFont, sizeof(lf), &lf) == sizeof(lf)) {
        cf->dwMask |= CFM_FACE | CFM_SIZE;
        strncpy(cf->szFaceName, lf.lfFaceName, LF_FACESIZE - 1);
        cf->szFaceName[LF_FACESIZE - 1] = '\0';
        int pt = (abs(lf.lfHeight) * 72) / (dpiY > 0 ? dpiY : 96);
        if (pt < 6) pt = 9;
        cf->yHeight = pt * 20;
    }
    (void)hwndEdit;
}

static void apply_range_format(HWND hwndEdit, long start, long end,
                               COLORREF color, HFONT hFont, int dpiY) {
    if (end <= start) return;
    CHARRANGE cr = { start, end };
    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&cr);

    CHARFORMATA cf;
    memset(&cf, 0, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = color;
    populate_font_format(hwndEdit, hFont, &cf, dpiY);
    SendMessageA(hwndEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

void bte_syntax_highlight_richedit(HWND hwndEdit, const char *filePath, HFONT hFont) {
    if (!hwndEdit || !IsWindow(hwndEdit)) return;
    if (!bte_syntax_is_c_like(filePath)) return;

    int len = GetWindowTextLengthA(hwndEdit);
    if (len <= 0 || len > 512 * 1024) return;

    GETTEXTEX gtx;
    memset(&gtx, 0, sizeof(gtx));
    size_t bufCap = (size_t)len * 2 + 4;
    char *text = (char *)malloc(bufCap);
    if (!text) return;

    gtx.cb = (DWORD)bufCap;
    gtx.flags = GT_DEFAULT;
    gtx.codepage = CP_ACP;
    int got = (int)SendMessageA(hwndEdit, EM_GETTEXTEX, (WPARAM)&gtx, (LPARAM)text);
    if (got <= 0) {
        got = GetWindowTextA(hwndEdit, text, len + 1);
        if (got <= 0) {
            free(text);
            return;
        }
    }

    long *cpMap = (long *)malloc(((size_t)got + 1) * sizeof(long));
    if (!cpMap) {
        free(text);
        return;
    }

    long cp = 0;
    int idx = 0;
    while (idx < got) {
        unsigned char uc = (unsigned char)text[idx];
        if (uc == '\r' && idx + 1 < got && text[idx + 1] == '\n') {
            cpMap[idx] = cp;
            cpMap[idx + 1] = cp;
            idx += 2;
            cp += 1;
        } else if (IsDBCSLeadByteEx(CP_ACP, uc) && idx + 1 < got) {
            cpMap[idx] = cp;
            cpMap[idx + 1] = cp;
            idx += 2;
            cp += 1;
        } else {
            cpMap[idx] = cp;
            idx += 1;
            cp += 1;
        }
    }
    cpMap[got] = cp;

    CHARRANGE origSel = { 0, 0 };
    POINT origScroll = { 0, 0 };
    long origTopLine = (long)SendMessage(hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessage(hwndEdit, EM_EXGETSEL, 0, (LPARAM)&origSel);
    SendMessage(hwndEdit, EM_GETSCROLLPOS, 0, (LPARAM)&origScroll);
    BOOL origMod = (SendMessage(hwndEdit, EM_GETMODIFY, 0, 0) != 0);
    LRESULT origMask = SendMessage(hwndEdit, EM_SETEVENTMASK, 0, 0);

    HDC hdc = GetDC(hwndEdit);
    int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
    if (hdc) ReleaseDC(hwndEdit, hdc);

    SendMessage(hwndEdit, WM_SETREDRAW, FALSE, 0);

    const COLORREF colDefault = RGB(212, 212, 212);
    const COLORREF colComment = RGB(106, 153, 85);
    const COLORREF colString  = RGB(206, 145, 120);
    const COLORREF colNumber  = RGB(181, 206, 168);
    const COLORREF colKeyword = RGB(86, 156, 214);
    const COLORREF colPreproc = RGB(197, 134, 192);

    SendMessageA(hwndEdit, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(30, 30, 30));
    apply_range_format(hwndEdit, 0, cpMap[got], colDefault, hFont, dpiY);

    int i = 0;
    bool lineStart = true;
    while (i < got) {
        char c = text[i];
        if (c == '\r' || c == '\n') {
            lineStart = true;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t') {
            i++;
            continue;
        }

        if (c == '/' && i + 1 < got && text[i + 1] == '/') {
            int start = i;
            i += 2;
            while (i < got && text[i] != '\n' && text[i] != '\r') i++;
            apply_range_format(hwndEdit, cpMap[start], cpMap[i], colComment, hFont, dpiY);
            lineStart = false;
            continue;
        }

        if (c == '/' && i + 1 < got && text[i + 1] == '*') {
            int start = i;
            i += 2;
            while (i + 1 < got && !(text[i] == '*' && text[i + 1] == '/')) i++;
            if (i + 1 < got) i += 2;
            else i = got;
            apply_range_format(hwndEdit, cpMap[start], cpMap[i], colComment, hFont, dpiY);
            lineStart = false;
            continue;
        }

        if (lineStart && c == '#') {
            int start = i;
            while (i < got && text[i] != '\n' && text[i] != '\r') {
                if (text[i] == '\\' && i + 1 < got) {
                    if (text[i + 1] == '\r' && i + 2 < got && text[i + 2] == '\n') {
                        i += 3;
                    } else {
                        i += 2;
                    }
                    continue;
                }
                i++;
            }
            apply_range_format(hwndEdit, cpMap[start], cpMap[i], colPreproc, hFont, dpiY);
            lineStart = false;
            continue;
        }

        if (c == '"' || c == '\'') {
            char quote = c;
            int start = i;
            i++;
            while (i < got && text[i] != quote && text[i] != '\n' && text[i] != '\r') {
                if (text[i] == '\\' && i + 1 < got) {
                    i += 2;
                    continue;
                }
                i++;
            }
            if (i < got && text[i] == quote) i++;
            apply_range_format(hwndEdit, cpMap[start], cpMap[i], colString, hFont, dpiY);
            lineStart = false;
            continue;
        }

        if (isdigit((unsigned char)c) || (c == '.' && i + 1 < got && isdigit((unsigned char)text[i + 1]))) {
            int start = i;
            if (c == '0' && i + 1 < got && (text[i + 1] == 'x' || text[i + 1] == 'X')) {
                i += 2;
                while (i < got && (isxdigit((unsigned char)text[i]) || text[i] == 'u' || text[i] == 'U' || text[i] == 'l' || text[i] == 'L')) i++;
            } else {
                while (i < got) {
                    char ch = text[i];
                    if ((ch == 'e' || ch == 'E') && i + 1 < got && (text[i + 1] == '+' || text[i + 1] == '-')) {
                        i += 2;
                        continue;
                    }
                    if (isdigit((unsigned char)ch) || ch == '.' ||
                        ch == 'e' || ch == 'E' || ch == 'f' || ch == 'F' ||
                        ch == 'u' || ch == 'U' || ch == 'l' || ch == 'L') {
                        i++;
                    } else {
                        break;
                    }
                }
            }
            apply_range_format(hwndEdit, cpMap[start], cpMap[i], colNumber, hFont, dpiY);
            lineStart = false;
            continue;
        }

        if (is_ident_start(c)) {
            int start = i;
            i++;
            while (i < got && is_ident_part(text[i])) i++;
            if (is_keyword(text + start, (size_t)(i - start))) {
                apply_range_format(hwndEdit, cpMap[start], cpMap[i], colKeyword, hFont, dpiY);
            }
            lineStart = false;
            continue;
        }

        lineStart = false;
        i++;
    }

    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&origSel);
    long curTopLine = (long)SendMessage(hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (origTopLine > 0 && curTopLine != origTopLine) {
        SendMessage(hwndEdit, EM_LINESCROLL, 0, (LPARAM)(origTopLine - curTopLine));
    }
    origScroll.x = 0;
    SendMessage(hwndEdit, EM_SETSCROLLPOS, 0, (LPARAM)&origScroll);
    SendMessage(hwndEdit, EM_SETMODIFY, origMod ? TRUE : FALSE, 0);
    SendMessage(hwndEdit, EM_SETEVENTMASK, 0, origMask);
    SendMessage(hwndEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwndEdit, NULL, TRUE);

    free(cpMap);
    free(text);
}

void bte_syntax_clear_richedit(HWND hwndEdit, HFONT hFont) {
    if (!hwndEdit || !IsWindow(hwndEdit)) return;
    int len = GetWindowTextLengthA(hwndEdit);
    if (len < 0) return;

    CHARRANGE origSel = { 0, 0 };
    POINT origScroll = { 0, 0 };
    long origTopLine = (long)SendMessage(hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessage(hwndEdit, EM_EXGETSEL, 0, (LPARAM)&origSel);
    SendMessage(hwndEdit, EM_GETSCROLLPOS, 0, (LPARAM)&origScroll);
    BOOL origMod = (SendMessage(hwndEdit, EM_GETMODIFY, 0, 0) != 0);
    LRESULT origMask = SendMessage(hwndEdit, EM_SETEVENTMASK, 0, 0);

    HDC hdc = GetDC(hwndEdit);
    int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
    if (hdc) ReleaseDC(hwndEdit, hdc);

    SendMessage(hwndEdit, WM_SETREDRAW, FALSE, 0);

    SendMessageA(hwndEdit, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(30, 30, 30));
    CHARFORMATA cf;
    memset(&cf, 0, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = RGB(212, 212, 212);
    populate_font_format(hwndEdit, hFont, &cf, dpiY);
    SendMessageA(hwndEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);

    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&origSel);
    long curTopLine = (long)SendMessage(hwndEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (origTopLine > 0 && curTopLine != origTopLine) {
        SendMessage(hwndEdit, EM_LINESCROLL, 0, (LPARAM)(origTopLine - curTopLine));
    }
    origScroll.x = 0;
    SendMessage(hwndEdit, EM_SETSCROLLPOS, 0, (LPARAM)&origScroll);
    SendMessage(hwndEdit, EM_SETMODIFY, origMod ? TRUE : FALSE, 0);
    SendMessage(hwndEdit, EM_SETEVENTMASK, 0, origMask);
    SendMessage(hwndEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwndEdit, NULL, TRUE);
}

```
## src\oop.h
```h
#ifndef BTE_OOP_H
#define BTE_OOP_H

#include <stdlib.h>

typedef struct BteObject {
    void (*destroy)(void *self);
} BteObject;

static inline void bte_destroy(void *obj) {
    if (!obj) return;
    BteObject *hdr = (BteObject *)obj;
    if (hdr->destroy) {
        hdr->destroy(obj);
    }
    free(obj);
}

#endif /* BTE_OOP_H */


```
## src\resource.h
```h
#ifndef BTE_RESOURCE_H
#define BTE_RESOURCE_H

#define IDR_MAINMENU              101
#define IDR_ACCEL                 102

#define IDD_FIND                  201
#define IDD_REPLACE               202
#define IDD_GOTO                  203

#define IDC_FIND_TEXT             1001
#define IDC_FIND_MATCHCASE        1002
#define IDC_FIND_NEXT             1003
#define IDC_FIND_PREV             1004
#define IDC_FIND_TRANSFORM_BS     1005

#define IDC_REPLACE_FIND          1011
#define IDC_REPLACE_WITH          1012
#define IDC_REPLACE_MATCHCASE     1013
#define IDC_REPLACE_NEXT          1014
#define IDC_REPLACE_PREV          1015
#define IDC_REPLACE_ONE           1016
#define IDC_REPLACE_ALL           1017
#define IDC_REPLACE_TRANSFORM_BS  1018

#define IDC_GOTO_INPUT            1021

#define IDM_FILE_NEW              40001
#define IDM_FILE_OPEN             40002
#define IDM_FILE_SAVE             40003
#define IDM_FILE_SAVEAS           40004
#define IDM_FILE_EXIT             40005

#define IDM_EDIT_UNDO             40010
#define IDM_EDIT_REDO             40011
#define IDM_EDIT_CUT              40012
#define IDM_EDIT_COPY             40013
#define IDM_EDIT_PASTE            40014
#define IDM_EDIT_SELECTALL        40015
#define IDM_EDIT_FIND             40016
#define IDM_EDIT_REPLACE          40017
#define IDM_EDIT_GOTO             40018
#define IDM_EDIT_FINDNEXT         40019
#define IDM_EDIT_FINDPREV         40020
#define IDM_EDIT_REPLACEALL       40021
#define IDM_EDIT_INDENT           40022
#define IDM_EDIT_UNINDENT         40023
#define IDM_EDIT_TABS_TO_SPACES   40024
#define IDM_EDIT_SPACES_TO_TABS   40025

#define IDM_SETTINGS_STATUSBAR    40030
#define IDM_SETTINGS_WORDWRAP     40031
#define IDM_SETTINGS_TABSTOSPACES 40032
#define IDM_SETTINGS_TABSIZE_2    40033
#define IDM_SETTINGS_TABSIZE_4    40034
#define IDM_SETTINGS_TABSIZE_8    40035
#define IDM_SETTINGS_SYNTAX       40036
#define IDM_SETTINGS_AUTOINDENT   40037

#endif /* BTE_RESOURCE_H */


```
## src\controller\editor_controller.h
```h
#ifndef BTE_EDITOR_CONTROLLER_H
#define BTE_EDITOR_CONTROLLER_H

#include <windows.h>
#include <stdbool.h>
#include "../oop.h"
#include "../model/document_model.h"
#include "../view/editor_view.h"

typedef struct BteEditorController BteEditorController;

typedef struct BteEditorControllerVtbl {
    bool (*init)(BteEditorController *self, HINSTANCE hInstance);
    void (*openFromCmdLine)(BteEditorController *self, const char *cmdLine);
    LRESULT (*handleMessage)(BteEditorController *self, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    HACCEL (*getAccel)(const BteEditorController *self);
    HWND (*getMainWnd)(const BteEditorController *self);
} BteEditorControllerVtbl;

struct BteEditorController {
    BteObject base;
    const BteEditorControllerVtbl *vptr;
    HINSTANCE hInstance;
    HACCEL hAccel;
    BteDocumentModel *model;
    BteEditorView *view;
};

BteEditorController *bte_editor_controller_new(void);

#endif /* BTE_EDITOR_CONTROLLER_H */


```
## src\model\document_model.h
```h
#ifndef BTE_DOCUMENT_MODEL_H
#define BTE_DOCUMENT_MODEL_H

#include <windows.h>
#include <stdbool.h>
#include "../oop.h"

#define BTE_MAX_PATH    MAX_PATH
#define BTE_MAX_SEARCH  256

typedef struct BteSettings {
    bool statusBar;
    bool wordWrap;
    bool insertTabsAsSpaces;
    int  tabSize;
    bool syntaxHighlighting;
    bool autoIndent;
} BteSettings;

typedef struct BteDocumentModel BteDocumentModel;

typedef struct BteDocumentModelVtbl {
    void (*reset)(BteDocumentModel *self);
    void (*setPath)(BteDocumentModel *self, const char *path);
    const char *(*getPath)(const BteDocumentModel *self);
    void (*setDirty)(BteDocumentModel *self, bool dirty);
    bool (*isDirty)(const BteDocumentModel *self);
    BteSettings *(*getSettings)(BteDocumentModel *self);
    void (*setSearch)(BteDocumentModel *self, const char *findText, const char *replaceText, bool matchCase);
    void (*setTransformBackslashes)(BteDocumentModel *self, bool transformBackslashes);
} BteDocumentModelVtbl;

struct BteDocumentModel {
    BteObject base;
    const BteDocumentModelVtbl *vptr;
    char filePath[BTE_MAX_PATH];
    bool dirty;
    BteSettings settings;
    char findText[BTE_MAX_SEARCH];
    char replaceText[BTE_MAX_SEARCH];
    bool matchCase;
    bool transformBackslashes;
};

BteDocumentModel *bte_document_model_new(void);

#endif /* BTE_DOCUMENT_MODEL_H */


```
## src\view\editor_view.h
```h
#ifndef BTE_EDITOR_VIEW_H
#define BTE_EDITOR_VIEW_H

#include <windows.h>
#include <stdbool.h>
#include "../oop.h"
#include "../model/document_model.h"

typedef struct BteEditorView BteEditorView;

typedef struct BteEditorViewVtbl {
    bool (*create)(BteEditorView *self, HINSTANCE hInstance, void *controller);
    void (*layout)(BteEditorView *self);
    void (*updateTitle)(BteEditorView *self, const char *filePath, bool dirty);
    void (*updateStatus)(BteEditorView *self);
    void (*applySettings)(BteEditorView *self, const BteSettings *settings);
    void (*syncMenuChecks)(BteEditorView *self, const BteSettings *settings);
    void (*syncMenuChecksForFile)(BteEditorView *self, const BteSettings *settings, const char *filePath);
    bool (*loadFile)(BteEditorView *self, const char *path);
    bool (*saveFile)(BteEditorView *self, const char *path);
    void (*setText)(BteEditorView *self, const char *text);
    bool (*isModified)(const BteEditorView *self);
    void (*setModified)(BteEditorView *self, bool mod);
    void (*indentSelection)(BteEditorView *self, const BteSettings *settings);
    void (*unindentSelection)(BteEditorView *self, const BteSettings *settings);
    void (*tabsToSpaces)(BteEditorView *self, const BteSettings *settings);
    void (*spacesToTabs)(BteEditorView *self, const BteSettings *settings);
    bool (*findNext)(BteEditorView *self, const char *needle, bool matchCase, bool backward);
    int  (*replaceAll)(BteEditorView *self, const char *findWhat, const char *replaceWith, bool matchCase);
    void (*goToLineCol)(BteEditorView *self, int line, int col);
    void (*highlightSyntax)(BteEditorView *self, const char *filePath, const BteSettings *settings);
    void (*showFindDialog)(BteEditorView *self, BteDocumentModel *model);
    void (*showReplaceDialog)(BteEditorView *self, BteDocumentModel *model);
    void (*showGoToDialog)(BteEditorView *self);
    HWND (*getMainWnd)(const BteEditorView *self);
    HWND (*getRichEdit)(const BteEditorView *self);
    bool (*findNextEx)(BteEditorView *self, const char *needle, bool matchCase, bool backward, bool transformBackslashes);
    int  (*replaceAllEx)(BteEditorView *self, const char *findWhat, const char *replaceWith, bool matchCase, bool transformBackslashes);
} BteEditorViewVtbl;

struct BteEditorView {
    BteObject base;
    const BteEditorViewVtbl *vptr;
    HINSTANCE hInstance;
    HWND hwndMain;
    HWND hwndEdit;
    HWND hwndStatus;
    WNDPROC origEditProc;
    WNDPROC origStatusProc;
    HMODULE hRichEditDll;
    HFONT hFont;
    bool overwriteMode;
    void *controller;
};

BteEditorView *bte_editor_view_new(void);

#endif /* BTE_EDITOR_VIEW_H */


```
## src\view\syntax_highlighter.h
```h
#ifndef BTE_SYNTAX_HIGHLIGHTER_H
#define BTE_SYNTAX_HIGHLIGHTER_H

#include <windows.h>
#include <stdbool.h>

bool bte_syntax_is_c_like(const char *filePath);
void bte_syntax_highlight_richedit(HWND hwndEdit, const char *filePath, HFONT hFont);
void bte_syntax_clear_richedit(HWND hwndEdit, HFONT hFont);

#endif /* BTE_SYNTAX_HIGHLIGHTER_H */


```
## src\resources.rc
```rc
#include <windows.h>
#include "resource.h"

IDR_MAINMENU MENU
BEGIN
    POPUP "&File"
    BEGIN
        MENUITEM "&New\tCtrl+N",              IDM_FILE_NEW
        MENUITEM "&Open...\tCtrl+O",           IDM_FILE_OPEN
        MENUITEM "&Save\tCtrl+S",              IDM_FILE_SAVE
        MENUITEM "Save &As...\tCtrl+Shift+S",    IDM_FILE_SAVEAS
        MENUITEM SEPARATOR
        MENUITEM "E&xit\tAlt+F4",              IDM_FILE_EXIT
    END
    POPUP "&Edit"
    BEGIN
        MENUITEM "&Undo\tCtrl+Z",              IDM_EDIT_UNDO
        MENUITEM "&Redo\tCtrl+Y",              IDM_EDIT_REDO
        MENUITEM SEPARATOR
        MENUITEM "Cu&t\tCtrl+X",               IDM_EDIT_CUT
        MENUITEM "&Copy\tCtrl+C",              IDM_EDIT_COPY
        MENUITEM "&Paste\tCtrl+V",             IDM_EDIT_PASTE
        MENUITEM "Select &All\tCtrl+A",        IDM_EDIT_SELECTALL
        MENUITEM SEPARATOR
        MENUITEM "&Find...\tCtrl+F",           IDM_EDIT_FIND
        MENUITEM "&Replace...\tCtrl+H",        IDM_EDIT_REPLACE
        MENUITEM SEPARATOR
        MENUITEM "&Go To Line:Column...\tCtrl+G", IDM_EDIT_GOTO
        MENUITEM SEPARATOR
        MENUITEM "&Indent Selection\tTab",     IDM_EDIT_INDENT
        MENUITEM "&Unindent Selection\tShift+Tab", IDM_EDIT_UNINDENT
        MENUITEM SEPARATOR
        MENUITEM "&Tabs to Spaces",               IDM_EDIT_TABS_TO_SPACES
        MENUITEM "&Spaces to Tabs",               IDM_EDIT_SPACES_TO_TABS
    END
    POPUP "&Settings"
    BEGIN
        MENUITEM "&Status Bar",                 IDM_SETTINGS_STATUSBAR, CHECKED
        MENUITEM "&Word Wrap",                  IDM_SETTINGS_WORDWRAP, CHECKED
        MENUITEM "Insert &Tabs as Spaces",      IDM_SETTINGS_TABSTOSPACES
        POPUP "Tab &Size"
        BEGIN
            MENUITEM "&2",                      IDM_SETTINGS_TABSIZE_2
            MENUITEM "&4",                      IDM_SETTINGS_TABSIZE_4, CHECKED
            MENUITEM "&8",                      IDM_SETTINGS_TABSIZE_8
        END
        MENUITEM SEPARATOR
        MENUITEM "&Syntax Highlighting",      IDM_SETTINGS_SYNTAX, CHECKED
    END
END

IDR_ACCEL ACCELERATORS
BEGIN
    "N", IDM_FILE_NEW,          VIRTKEY, CONTROL
    "O", IDM_FILE_OPEN,         VIRTKEY, CONTROL
    "S", IDM_FILE_SAVE,         VIRTKEY, CONTROL
    "Z", IDM_EDIT_UNDO,         VIRTKEY, CONTROL
    "Y", IDM_EDIT_REDO,         VIRTKEY, CONTROL
    "X", IDM_EDIT_CUT,          VIRTKEY, CONTROL
    "C", IDM_EDIT_COPY,         VIRTKEY, CONTROL
    "V", IDM_EDIT_PASTE,        VIRTKEY, CONTROL
    "A", IDM_EDIT_SELECTALL,    VIRTKEY, CONTROL
    "F", IDM_EDIT_FIND,         VIRTKEY, CONTROL
    "H", IDM_EDIT_REPLACE,      VIRTKEY, CONTROL
    "G", IDM_EDIT_GOTO,         VIRTKEY, CONTROL
    "S", IDM_FILE_SAVEAS,       VIRTKEY, CONTROL, SHIFT
    VK_F3, IDM_EDIT_FINDNEXT,   VIRTKEY
    VK_F3, IDM_EDIT_FINDPREV,   VIRTKEY, SHIFT
    VK_TAB, IDM_EDIT_UNINDENT,  VIRTKEY, SHIFT
END

IDD_FIND DIALOGEX 0, 0, 240, 82
STYLE DS_SETFONT | DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU
CAPTION "Find"
FONT 8, "MS Shell Dlg"
BEGIN
    LTEXT           "Find what:", -1, 8, 10, 48, 10
    EDITTEXT        IDC_FIND_TEXT, 60, 8, 114, 14, ES_AUTOHSCROLL
    AUTOCHECKBOX    "Match case", IDC_FIND_MATCHCASE, 60, 28, 80, 12
    AUTOCHECKBOX    "Transform backslashes", IDC_FIND_TRANSFORM_BS, 60, 42, 114, 12
    DEFPUSHBUTTON   "Find Next", IDC_FIND_NEXT, 180, 8, 52, 14
    PUSHBUTTON      "Find Prev", IDC_FIND_PREV, 180, 26, 52, 14
    PUSHBUTTON      "Close", IDCANCEL, 180, 44, 52, 14
END

IDD_REPLACE DIALOGEX 0, 0, 256, 104
STYLE DS_SETFONT | DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU
CAPTION "Replace"
FONT 8, "MS Shell Dlg"
BEGIN
    LTEXT           "Find what:", -1, 8, 10, 52, 10
    EDITTEXT        IDC_REPLACE_FIND, 64, 8, 124, 14, ES_AUTOHSCROLL
    LTEXT           "Replace with:", -1, 8, 28, 52, 10
    EDITTEXT        IDC_REPLACE_WITH, 64, 26, 124, 14, ES_AUTOHSCROLL
    AUTOCHECKBOX    "Match case", IDC_REPLACE_MATCHCASE, 64, 46, 80, 12
    AUTOCHECKBOX    "Transform backslashes", IDC_REPLACE_TRANSFORM_BS, 64, 60, 124, 12
    DEFPUSHBUTTON   "Find Next", IDC_REPLACE_NEXT, 194, 8, 54, 14
    PUSHBUTTON      "Find Prev", IDC_REPLACE_PREV, 194, 26, 54, 14
    PUSHBUTTON      "Replace", IDC_REPLACE_ONE, 194, 44, 54, 14
    PUSHBUTTON      "Replace All", IDC_REPLACE_ALL, 194, 62, 54, 14
    PUSHBUTTON      "Close", IDCANCEL, 194, 80, 54, 12
END

IDD_GOTO DIALOGEX 0, 0, 188, 62
STYLE DS_SETFONT | DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU
CAPTION "Go To Line:Column"
FONT 8, "MS Shell Dlg"
BEGIN
    LTEXT           "Line[:Col]:", -1, 8, 12, 42, 10
    EDITTEXT        IDC_GOTO_INPUT, 54, 10, 70, 14, ES_AUTOHSCROLL
    DEFPUSHBUTTON   "Go To", IDOK, 130, 10, 50, 14
    PUSHBUTTON      "Cancel", IDCANCEL, 130, 28, 50, 14
END


```
## Makefile
```
# Classic MinGW32 Makefile for BTE Text Editor (GCC 6.3.0, -std=gnu99 -Os -s)

CC      := gcc
WINDRES := windres
TARGET  := bte.exe

CFLAGS  := -std=gnu99 -Os -Wall -Wextra -Wno-unused-parameter -DWIN32_LEAN_AND_MEAN -D_WIN32_IE=0x0500
LDFLAGS := -mwindows -s
LIBS    := -lcomctl32 -lcomdlg32 -luuid -lole32 -lshell32 -luser32 -lgdi32

SRC_DIR := src
OBJ_DIR := obj

SRCS := \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/model/document_model.c \
	$(SRC_DIR)/view/editor_view.c \
	$(SRC_DIR)/view/syntax_highlighter.c \
	$(SRC_DIR)/controller/editor_controller.c

OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
RES_OBJ := $(OBJ_DIR)/resources.o

.PHONY: all clean dirs

all: dirs $(TARGET)

dirs:
	@mkdir -p $(OBJ_DIR)/model $(OBJ_DIR)/view $(OBJ_DIR)/controller

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(RES_OBJ): $(SRC_DIR)/resources.rc $(SRC_DIR)/resource.h
	$(WINDRES) -i $(SRC_DIR)/resources.rc -I$(SRC_DIR) -O coff -o $@

$(TARGET): $(OBJS) $(RES_OBJ)
	$(CC) $(LDFLAGS) $^ -o $@ $(LIBS)

clean:
	@rm -rf $(OBJ_DIR) $(TARGET)


```
## md.py
```py
from pathlib import Path
import os

title = "BTE Text Editor"
dir = "."
wildcards = ["*.c", "*.h", "*.rc", "Makefile", "md.py"]

root = Path(dir)
matches: list[str] = []
for pattern in wildcards:
    for path in root.rglob(pattern):
        if path.is_file():
            matches.append(str(path))

fout = open("project.md", "w")
fout.write(f"# Project: {title}\n")
for file in matches:
	fin = open(file, "r")
	content = fin.read()
	ext = os.path.splitext(file)[1].lstrip(".")
	fout.write(f"## {file}\n")
	fout.write(f"```{ext}\n")
	fout.write(f"{content}\n")
	fout.write(f"```\n")
	fin.close()
fout.close()


```
