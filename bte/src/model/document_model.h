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

