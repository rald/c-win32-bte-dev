#include "syntax_highlighter.h"
#include <richedit.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *g_c_keywords[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "_Alignas", "_Alignof", "_Atomic",
    "_Bool", "_Complex", "_Generic", "_Imaginary", "_Noreturn",
    "_Static_assert", "_Thread_local"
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

static void apply_color_range(HWND hwndEdit, long start, long end, COLORREF color, HFONT hFont) {
    if (end <= start) return;
    CHARRANGE cr = { start, end };
    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&cr);

    CHARFORMATA cf;
    memset(&cf, 0, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = color;
    if (hFont) {
        LOGFONTA lf;
        if (GetObjectA(hFont, sizeof(lf), &lf) == sizeof(lf)) {
            cf.dwMask |= CFM_FACE | CFM_SIZE;
            strncpy(cf.szFaceName, lf.lfFaceName, LF_FACESIZE - 1);
            cf.szFaceName[LF_FACESIZE - 1] = '\0';
            HDC hdc = GetDC(hwndEdit);
            int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
            if (hdc) ReleaseDC(hwndEdit, hdc);
            int pt = (abs(lf.lfHeight) * 72) / (dpiY > 0 ? dpiY : 96);
            if (pt < 6) pt = 9;
            cf.yHeight = pt * 20;
        }
    }
    SendMessageA(hwndEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

void bte_syntax_highlight_richedit(HWND hwndEdit, const char *filePath, HFONT hFont) {
    if (!hwndEdit || !IsWindow(hwndEdit)) return;
    if (!bte_syntax_is_c_like(filePath)) return;

    GETTEXTEX gtx;
    memset(&gtx, 0, sizeof(gtx));
    int len = GetWindowTextLengthA(hwndEdit);
    if (len <= 0 || len > 512 * 1024) return; /* Cap for responsiveness */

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

    /* Map byte offsets in `text` (which may contain \r\n) to RichEdit character indices */
    long *cpMap = (long *)malloc(((size_t)got + 1) * sizeof(long));
    if (!cpMap) {
        free(text);
        return;
    }
    long cp = 0;
    for (int idx = 0; idx < got; idx++) {
        cpMap[idx] = cp;
        if (text[idx] == '\r' && idx + 1 < got && text[idx + 1] == '\n') {
            /* RichEdit 2.0 treats CRLF as 1 character in EM_EXSETSEL */
            cpMap[idx + 1] = cp;
            idx++;
            cp++;
        } else {
            cp++;
        }
    }
    cpMap[got] = cp;

    CHARRANGE origSel = { 0, 0 };
    POINT origScroll = { 0, 0 };
    SendMessage(hwndEdit, EM_EXGETSEL, 0, (LPARAM)&origSel);
    SendMessage(hwndEdit, EM_GETSCROLLPOS, 0, (LPARAM)&origScroll);
    BOOL origMod = (SendMessage(hwndEdit, EM_GETMODIFY, 0, 0) != 0);
    LRESULT origMask = SendMessage(hwndEdit, EM_SETEVENTMASK, 0, 0);

    SendMessage(hwndEdit, WM_SETREDRAW, FALSE, 0);

    const COLORREF colDefault = GetSysColor(COLOR_WINDOWTEXT);
    const COLORREF colComment = RGB(0, 128, 0);
    const COLORREF colString  = RGB(163, 21, 21);
    const COLORREF colNumber  = RGB(0, 128, 128);
    const COLORREF colKeyword = RGB(0, 0, 255);
    const COLORREF colPreproc = RGB(128, 0, 128);

    apply_color_range(hwndEdit, 0, cpMap[got], colDefault, hFont);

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

        /* Line comment */
        if (c == '/' && i + 1 < got && text[i + 1] == '/') {
            int start = i;
            i += 2;
            while (i < got && text[i] != '\n' && text[i] != '\r') i++;
            apply_color_range(hwndEdit, cpMap[start], cpMap[i], colComment, hFont);
            lineStart = false;
            continue;
        }

        /* Block comment */
        if (c == '/' && i + 1 < got && text[i + 1] == '*') {
            int start = i;
            i += 2;
            while (i + 1 < got && !(text[i] == '*' && text[i + 1] == '/')) i++;
            if (i + 1 < got) i += 2;
            else i = got;
            apply_color_range(hwndEdit, cpMap[start], cpMap[i], colComment, hFont);
            lineStart = false;
            continue;
        }

        /* Preprocessor directive */
        if (lineStart && c == '#') {
            int start = i;
            while (i < got && text[i] != '\n' && text[i] != '\r') {
                if (text[i] == '\\' && i + 1 < got) {
                    i += 2;
                    continue;
                }
                i++;
            }
            apply_color_range(hwndEdit, cpMap[start], cpMap[i], colPreproc, hFont);
            lineStart = false;
            continue;
        }

        /* String or char literal */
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
            apply_color_range(hwndEdit, cpMap[start], cpMap[i], colString, hFont);
            lineStart = false;
            continue;
        }

        /* Numbers */
        if (isdigit((unsigned char)c) || (c == '.' && i + 1 < got && isdigit((unsigned char)text[i + 1]))) {
            int start = i;
            if (c == '0' && i + 1 < got && (text[i + 1] == 'x' || text[i + 1] == 'X')) {
                i += 2;
                while (i < got && isxdigit((unsigned char)text[i])) i++;
            } else {
                while (i < got && (isdigit((unsigned char)text[i]) || text[i] == '.' ||
                       text[i] == 'f' || text[i] == 'F' || text[i] == 'u' || text[i] == 'U' ||
                       text[i] == 'l' || text[i] == 'L')) {
                    i++;
                }
            }
            apply_color_range(hwndEdit, cpMap[start], cpMap[i], colNumber, hFont);
            lineStart = false;
            continue;
        }

        /* Identifiers / keywords */
        if (is_ident_start(c)) {
            int start = i;
            i++;
            while (i < got && is_ident_part(text[i])) i++;
            if (is_keyword(text + start, (size_t)(i - start))) {
                apply_color_range(hwndEdit, cpMap[start], cpMap[i], colKeyword, hFont);
            }
            lineStart = false;
            continue;
        }

        lineStart = false;
        i++;
    }

    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&origSel);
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
    SendMessage(hwndEdit, EM_EXGETSEL, 0, (LPARAM)&origSel);
    SendMessage(hwndEdit, EM_GETSCROLLPOS, 0, (LPARAM)&origScroll);
    BOOL origMod = (SendMessage(hwndEdit, EM_GETMODIFY, 0, 0) != 0);
    LRESULT origMask = SendMessage(hwndEdit, EM_SETEVENTMASK, 0, 0);

    SendMessage(hwndEdit, WM_SETREDRAW, FALSE, 0);

    COLORREF colDefault = GetSysColor(COLOR_WINDOWTEXT);
    if (len > 0) {
        apply_color_range(hwndEdit, 0, len, colDefault, hFont);
    }

    CHARFORMATA cf;
    memset(&cf, 0, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = colDefault;
    if (hFont) {
        LOGFONTA lf;
        if (GetObjectA(hFont, sizeof(lf), &lf) == sizeof(lf)) {
            cf.dwMask |= CFM_FACE | CFM_SIZE;
            strncpy(cf.szFaceName, lf.lfFaceName, LF_FACESIZE - 1);
            cf.szFaceName[LF_FACESIZE - 1] = '\0';
            HDC hdc = GetDC(hwndEdit);
            int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
            if (hdc) ReleaseDC(hwndEdit, hdc);
            int pt = (abs(lf.lfHeight) * 72) / (dpiY > 0 ? dpiY : 96);
            if (pt < 6) pt = 9;
            cf.yHeight = pt * 20;
        }
    }
    SendMessageA(hwndEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);

    SendMessage(hwndEdit, EM_EXSETSEL, 0, (LPARAM)&origSel);
    SendMessage(hwndEdit, EM_SETSCROLLPOS, 0, (LPARAM)&origScroll);
    SendMessage(hwndEdit, EM_SETMODIFY, origMod ? TRUE : FALSE, 0);
    SendMessage(hwndEdit, EM_SETEVENTMASK, 0, origMask);
    SendMessage(hwndEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwndEdit, NULL, TRUE);
}
