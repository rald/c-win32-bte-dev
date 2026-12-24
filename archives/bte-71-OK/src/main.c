#include <windows.h>
#include "controller/editor_controller.h"

static BteEditorController *g_ctrl = NULL;

LRESULT CALLBACK Bte_MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lParam;
        if (cs) {
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        }
    }
    BteEditorController *ctrl = (BteEditorController *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    if (!ctrl) ctrl = g_ctrl;
    if (ctrl && ctrl->vptr && ctrl->vptr->handleMessage) {
        return ctrl->vptr->handleMessage(ctrl, hwnd, msg, wParam, lParam);
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)nCmdShow;

    g_ctrl = bte_editor_controller_new();
    if (!g_ctrl || !g_ctrl->vptr) { bte_destroy(g_ctrl); return 1; }

    if (!g_ctrl->vptr->init(g_ctrl, hInstance)) {
        bte_destroy(g_ctrl);
        g_ctrl = NULL;
        return 1;
    }
    if (lpCmdLine && lpCmdLine[0] != '\0') {
        g_ctrl->vptr->openFromCmdLine(g_ctrl, lpCmdLine);
    }

    MSG msg;
    HWND hwndMain = g_ctrl->vptr->getMainWnd(g_ctrl);
    HACCEL hAccel = g_ctrl->vptr->getAccel(g_ctrl);

    BOOL gm;
    while ((gm = GetMessageA(&msg, NULL, 0, 0)) > 0) {
        if (!hAccel || !TranslateAcceleratorA(hwndMain, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    bte_destroy(g_ctrl);
    g_ctrl = NULL;
    return (gm == -1) ? 1 : (int)msg.wParam;
}
