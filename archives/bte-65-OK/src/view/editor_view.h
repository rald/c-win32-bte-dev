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

