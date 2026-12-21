#ifndef BTE_DARK_THEME_H
#define BTE_DARK_THEME_H

#include <windows.h>
#include <stdbool.h>

#define BTE_DARK_BG          RGB(30, 30, 30)
#define BTE_DARK_SURFACE     RGB(37, 37, 38)
#define BTE_DARK_CONTROL_BG  RGB(51, 51, 55)
#define BTE_DARK_HOVER       RGB(62, 62, 66)
#define BTE_DARK_BORDER      RGB(70, 70, 74)
#define BTE_DARK_TEXT        RGB(220, 220, 220)
#define BTE_DARK_TEXT_DIM    RGB(130, 130, 130)
#define BTE_DARK_ACCENT      RGB(0, 122, 204)

void bte_dark_init(void);
void bte_dark_cleanup(void);
HBRUSH bte_dark_get_bg_brush(void);
HBRUSH bte_dark_get_surface_brush(void);
HBRUSH bte_dark_get_control_brush(void);
void bte_dark_apply_titlebar(HWND hwnd);
void bte_dark_apply_window_theme(HWND hwnd);
void bte_dark_apply_dialog(HWND hDlg);
void bte_dark_owner_draw_menu(HMENU hMenu);
void bte_dark_free_menu_labels(void);

#endif /* BTE_DARK_THEME_H */
