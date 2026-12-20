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
