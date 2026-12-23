#include "document_model.h"
#include <string.h>

static void model_reset(BteDocumentModel *self) {
    if (!self) return;
    self->filePath[0] = '\0';
    self->dirty = false;
}

static void model_set_path(BteDocumentModel *self, const char *path) {
    if (!self) return;
    if (path) {
        strncpy(self->filePath, path, BTE_MAX_PATH - 1);
        self->filePath[BTE_MAX_PATH - 1] = '\0';
    } else {
        self->filePath[0] = '\0';
    }
}

static const char *model_get_path(const BteDocumentModel *self) {
    return self ? self->filePath : "";
}

static void model_set_dirty(BteDocumentModel *self, bool dirty) {
    if (!self) return;
    self->dirty = dirty;
}

static bool model_is_dirty(const BteDocumentModel *self) {
    return self ? self->dirty : false;
}

static BteSettings *model_get_settings(BteDocumentModel *self) {
    return self ? &self->settings : NULL;
}

static void model_set_search(BteDocumentModel *self, const char *findText, const char *replaceText, bool matchCase) {
    if (!self) return;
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
    if (!self) return;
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
