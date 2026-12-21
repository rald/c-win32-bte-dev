#ifndef BTE_SYNTAX_HIGHLIGHTER_H
#define BTE_SYNTAX_HIGHLIGHTER_H

#include <windows.h>
#include <stdbool.h>

bool bte_syntax_is_c_like(const char *filePath);
void bte_syntax_highlight_richedit(HWND hwndEdit, const char *filePath, HFONT hFont);
void bte_syntax_clear_richedit(HWND hwndEdit, HFONT hFont);

#endif /* BTE_SYNTAX_HIGHLIGHTER_H */
