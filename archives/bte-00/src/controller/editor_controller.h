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
