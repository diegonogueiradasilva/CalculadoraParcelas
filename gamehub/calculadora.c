/* Calculadora de Parcelas - versao nativa Win32 (compativel com Wine/GameHub/Winlator)
   Um unico .exe, sem dependencias alem de user32/gdi32/kernel32. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define ID_TAB0   100
#define ID_DISPLAY 200
#define ID_RESULTS 201
#define ID_FIELD0 210
#define ID_FIELD1 211
#define ID_CLEARHIST 220
#define ID_KEY0   300
#define MAXKEYS   24
#define MAXHIST   200

static HWND g_hwnd, g_display, g_results, g_tabs[4], g_fields[2], g_clearHist;
static HWND g_keys[MAXKEYS];
static int g_nkeys = 0;
static int g_tab = 0; /* 0 Parcelas 1 Desconto 2 Calculadora 3 Historico */
static HFONT g_font, g_fontBig, g_fontMono, g_fontTab;
static HBRUSH g_brBg, g_brDark;

static char g_parcelas[32] = "";
static char g_descValor[32] = "";
static char g_descPct[32] = "";
static int  g_descField = 0;

static double g_calcAcc = 0;
static char   g_calcOp = 0;
static char   g_calcEntry[32] = "0";
static int    g_calcFresh = 1;
static char   g_calcExpr[160] = "";

static wchar_t g_hist[MAXHIST][300];
static int g_nhist = 0;
static wchar_t g_lastHistKey[300] = L"";

/* ---------- utilidades de numero ---------- */
static double parseNum(const char *s) {
    char buf[64]; size_t i;
    for (i = 0; s[i] && i < sizeof(buf) - 1; i++) buf[i] = (s[i] == ',') ? '.' : s[i];
    buf[i] = 0;
    return atof(buf);
}
/* R$ 1.234,56 */
static void fmtMoney(double v, wchar_t *out, size_t n) {
    int neg = v < 0; if (neg) v = -v;
    long long cents = (long long)llround(v * 100.0);
    long long reais = cents / 100; int cent = (int)(cents % 100);
    char dig[32]; snprintf(dig, sizeof(dig), "%lld", reais);
    char grouped[48]; int len = (int)strlen(dig), gi = 0, i;
    for (i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) grouped[gi++] = '.';
        grouped[gi++] = dig[i];
    }
    grouped[gi] = 0;
    swprintf(out, n, L"%sR$ %hs,%02d", neg ? L"-" : L"", grouped, cent);
}
static void fmtNum(double v, wchar_t *out, size_t n) {
    if (isnan(v) || isinf(v)) { wcsncpy(out, L"Erro", n); return; }
    char buf[64];
    if (fabs(v - llround(v)) < 1e-9 && fabs(v) < 1e15)
        snprintf(buf, sizeof(buf), "%lld", (long long)llround(v));
    else {
        snprintf(buf, sizeof(buf), "%.10f", v);
        int l = (int)strlen(buf);
        while (l > 0 && buf[l - 1] == '0') buf[--l] = 0;
        if (l > 0 && buf[l - 1] == '.') buf[--l] = 0;
    }
    /* ponto decimal -> virgula, milhar com ponto */
    char *dot = strchr(buf, '.');
    char intpart[48], frac[24] = "";
    if (dot) { size_t il = (size_t)(dot - buf); memcpy(intpart, buf, il); intpart[il] = 0;
               snprintf(frac, sizeof(frac), ",%s", dot + 1); }
    else snprintf(intpart, sizeof(intpart), "%s", buf);
    int neg = intpart[0] == '-';
    const char *d = intpart + (neg ? 1 : 0);
    int len = (int)strlen(d); char grouped[64]; int gi = 0, i;
    for (i = 0; i < len; i++) { if (i > 0 && (len - i) % 3 == 0) grouped[gi++] = '.'; grouped[gi++] = d[i]; }
    grouped[gi] = 0;
    swprintf(out, n, L"%s%hs%hs", neg ? L"-" : L"", grouped, frac);
}
/* entrada digitada (digitos+virgula) -> exibicao com milhar */
static void fmtInput(const char *s, wchar_t *out, size_t n) {
    if (!s[0]) { wcsncpy(out, L"R$ 0,00", n); return; }
    fmtMoney(parseNum(s), out, n);
    /* se ainda esta digitando os centavos, mostra como digitado apos a virgula */
    const char *comma = strchr(s, ',');
    if (comma && strlen(comma + 1) < 2) {
        wchar_t base[64]; fmtMoney(floor(parseNum(s)), base, 64);
        /* remove ",00" final */
        size_t l = wcslen(base); if (l > 3) base[l - 3] = 0;
        swprintf(out, n, L"%s,%hs", base, comma + 1);
    }
}
static void inputDigit(char *s, char d) {
    size_t l = strlen(s);
    char *comma = strchr(s, ',');
    if (comma) { if (strlen(comma + 1) >= 2) return; }
    else if (l >= 9) return;
    if (l == 1 && s[0] == '0' && d != ',') { s[0] = d; return; }
    if (l < 30) { s[l] = d; s[l + 1] = 0; }
}
static void inputComma(char *s) {
    if (strchr(s, ',')) return;
    if (!s[0]) strcpy(s, "0");
    strcat(s, ",");
}
static void inputBack(char *s) { size_t l = strlen(s); if (l) s[l - 1] = 0; }

/* ---------- historico (arquivo ao lado do exe) ---------- */
static void histPath(wchar_t *out, size_t n) {
    GetModuleFileNameW(NULL, out, (DWORD)n);
    wchar_t *slash = wcsrchr(out, L'\\');
    if (slash) wcscpy(slash + 1, L"historico.txt");
    else wcsncpy(out, L"historico.txt", n);
}
static void histSave(void) {
    wchar_t path[MAX_PATH]; histPath(path, MAX_PATH);
    FILE *f = _wfopen(path, L"wb");
    if (!f) return;
    int i;
    for (i = 0; i < g_nhist; i++) {
        char utf8[1024];
        int m = WideCharToMultiByte(CP_UTF8, 0, g_hist[i], -1, utf8, sizeof(utf8), NULL, NULL);
        if (m > 0) { fputs(utf8, f); fputc('\n', f); }
    }
    fclose(f);
}
static void histLoad(void) {
    wchar_t path[MAX_PATH]; histPath(path, MAX_PATH);
    FILE *f = _wfopen(path, L"rb");
    if (!f) return;
    char line[1024];
    while (g_nhist < MAXHIST && fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (!l) continue;
        MultiByteToWideChar(CP_UTF8, 0, line, -1, g_hist[g_nhist], 300);
        g_nhist++;
    }
    fclose(f);
}
static void histAdd(const wchar_t *origem, const wchar_t *resumo) {
    wchar_t key[300];
    swprintf(key, 300, L"%s|%s", origem, resumo);
    if (wcscmp(key, g_lastHistKey) == 0) return;
    wcsncpy(g_lastHistKey, key, 299);
    SYSTEMTIME st; GetLocalTime(&st);
    if (g_nhist >= MAXHIST) { /* descarta o mais antigo */
        memmove(g_hist, g_hist + 1, sizeof(g_hist[0]) * (MAXHIST - 1));
        g_nhist = MAXHIST - 1;
    }
    swprintf(g_hist[g_nhist], 300, L"%02d/%02d %02d:%02d  %s: %s",
             st.wDay, st.wMonth, st.wHour, st.wMinute, origem, resumo);
    g_nhist++;
    histSave();
}

/* ---------- tela ---------- */
static void layout(void);
static void update(void);
static void buildKeypad(void);

typedef struct { const wchar_t *label; char action; int span; } KeyDef;
static const KeyDef KEYS_PARCELAS[] = {
    {L"7",'7',1},{L"8",'8',1},{L"9",'9',1},{L"C",'C',1},
    {L"4",'4',1},{L"5",'5',1},{L"6",'6',1},{L"\u232B",'B',1},
    {L"1",'1',1},{L"2",'2',1},{L"3",'3',1},{L",",',',1},
    {L"0",'0',4}
};
static const KeyDef KEYS_CALC[] = {
    {L"C",'C',1},{L"\u232B",'B',1},{L"%",'%',1},{L"\u00F7",'/',1},
    {L"7",'7',1},{L"8",'8',1},{L"9",'9',1},{L"\u00D7",'*',1},
    {L"4",'4',1},{L"5",'5',1},{L"6",'6',1},{L"-",'-',1},
    {L"1",'1',1},{L"2",'2',1},{L"3",'3',1},{L"+",'+',1},
    {L"\u00B1",'N',1},{L"0",'0',1},{L",",',',1},{L"=",'=',1}
};
static const KeyDef *curKeys(int *count, int *rows) {
    if (g_tab == 2) { *count = 20; *rows = 5; return KEYS_CALC; }
    *count = 13; *rows = 4; return KEYS_PARCELAS;
}

static void buildKeypad(void) {
    int i;
    for (i = 0; i < g_nkeys; i++) DestroyWindow(g_keys[i]);
    g_nkeys = 0;
    if (g_tab == 3) return;
    int count, rows; const KeyDef *defs = curKeys(&count, &rows);
    for (i = 0; i < count; i++) {
        g_keys[i] = CreateWindowW(L"BUTTON", defs[i].label,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)(ID_KEY0 + i), NULL, NULL);
        SendMessageW(g_keys[i], WM_SETFONT, (WPARAM)g_fontBig, TRUE);
    }
    g_nkeys = count;
    layout();
}

static void layout(void) {
    if (!g_hwnd) return;
    RECT rc; GetClientRect(g_hwnd, &rc);
    int W = rc.right, H = rc.bottom, m = 8, gap = 6;
    int tabH = 42, tabW = (W - 2 * m - 3 * gap) / 4, i;
    for (i = 0; i < 4; i++)
        MoveWindow(g_tabs[i], m + i * (tabW + gap), m, tabW, tabH, TRUE);
    int y = m + tabH + gap;
    int fieldH = (g_tab == 1) ? 58 : 0;
    if (g_tab == 1) {
        int fw = (W - 2 * m - gap) / 2;
        MoveWindow(g_fields[0], m, y, fw, fieldH, TRUE);
        MoveWindow(g_fields[1], m + fw + gap, y, fw, fieldH, TRUE);
        y += fieldH + gap;
    }
    ShowWindow(g_fields[0], g_tab == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_fields[1], g_tab == 1 ? SW_SHOW : SW_HIDE);
    int dispH = (g_tab == 1 || g_tab == 3) ? 0 : 66;
    if (dispH) { MoveWindow(g_display, m, y, W - 2 * m, dispH, TRUE); y += dispH + gap; }
    ShowWindow(g_display, dispH ? SW_SHOW : SW_HIDE);

    int keyAreaH = 0;
    if (g_tab == 3) keyAreaH = 48;
    else { int count, rows; curKeys(&count, &rows); keyAreaH = (H * 42) / 100; }
    int resH = H - y - keyAreaH - gap - m;
    if (resH < 40) resH = 40;
    MoveWindow(g_results, m, y, W - 2 * m, resH, TRUE);
    int ky = y + resH + gap;

    if (g_tab == 3) {
        MoveWindow(g_clearHist, m, ky, W - 2 * m, 42, TRUE);
        ShowWindow(g_clearHist, SW_SHOW);
        return;
    }
    ShowWindow(g_clearHist, SW_HIDE);
    int count, rows; const KeyDef *defs = curKeys(&count, &rows);
    int cols = 4;
    int kw = (W - 2 * m - (cols - 1) * gap) / cols;
    int kh = (keyAreaH - (rows - 1) * gap) / rows;
    int col = 0, row = 0;
    for (i = 0; i < g_nkeys; i++) {
        int span = defs[i].span;
        int w = kw * span + gap * (span - 1);
        MoveWindow(g_keys[i], m + col * (kw + gap), ky + row * (kh + gap), w, kh, TRUE);
        col += span;
        if (col >= cols) { col = 0; row++; }
    }
}

static void setResults(const wchar_t *txt) { SetWindowTextW(g_results, txt); }

static void update(void) {
    wchar_t buf[4096], line[256], money[64];
    int i;
    for (i = 0; i < 4; i++) InvalidateRect(g_tabs[i], NULL, TRUE);
    if (g_tab == 0) {
        double v = parseNum(g_parcelas);
        wchar_t disp[64]; fmtInput(g_parcelas, disp, 64);
        SetWindowTextW(g_display, disp);
        buf[0] = 0;
        if (v > 0) {
            fmtMoney(v * 0.90, money, 64);
            swprintf(line, 256, L"10%% OFF      %s\r\n", money); wcscat(buf, line);
            for (i = 2; i <= 10; i++) {
                fmtMoney(v / i, money, 64);
                swprintf(line, 256, L"%dx           %s\r\n", i, money); wcscat(buf, line);
            }
            SetTimer(g_hwnd, 1, 1200, NULL);
        }
        setResults(buf);
    } else if (g_tab == 1) {
        double v = parseNum(g_descValor), pct = parseNum(g_descPct);
        if (pct > 100) pct = 100;
        double desc = v * pct / 100.0, final = v - desc;
        wchar_t d0[64], d1[64];
        fmtInput(g_descValor, d0, 64);
        swprintf(d1, 64, L"%hs%%", g_descPct[0] ? g_descPct : "0");
        SetWindowTextW(g_fields[0], d0);
        SetWindowTextW(g_fields[1], d1);
        InvalidateRect(g_fields[0], NULL, TRUE);
        InvalidateRect(g_fields[1], NULL, TRUE);
        buf[0] = 0;
        if (v > 0) {
            fmtMoney(v, money, 64);
            swprintf(line, 256, L"Valor original  %s\r\n", money); wcscat(buf, line);
            fmtMoney(desc, money, 64);
            swprintf(line, 256, L"Desconto        - %s\r\n", money); wcscat(buf, line);
            fmtMoney(final, money, 64);
            swprintf(line, 256, L"Valor final     %s\r\n", money); wcscat(buf, line);
            swprintf(line, 256, L"\u00C0 vista         %s\r\n", money); wcscat(buf, line);
            for (i = 2; i <= 10; i++) {
                fmtMoney(final / i, money, 64);
                swprintf(line, 256, L"%dx              %s\r\n", i, money); wcscat(buf, line);
            }
            SetTimer(g_hwnd, 1, 1200, NULL);
        }
        setResults(buf);
    } else if (g_tab == 2) {
        wchar_t disp[256], num[64];
        fmtNum(parseNum(g_calcEntry), num, 64);
        if (g_calcExpr[0]) swprintf(disp, 256, L"%hs\r\n%s", g_calcExpr, num);
        else swprintf(disp, 256, L"%s", num);
        SetWindowTextW(g_display, disp);
        setResults(L"");
    } else {
        buf[0] = 0;
        if (g_nhist == 0) wcscat(buf, L"Nenhum c\u00E1lculo ainda.\r\nFa\u00E7a um c\u00E1lculo em qualquer aba\r\ne ele aparece aqui automaticamente.");
        for (i = g_nhist - 1; i >= 0; i--) {
            wcscat(buf, g_hist[i]); wcscat(buf, L"\r\n");
            if (wcslen(buf) > 3500) break;
        }
        setResults(buf);
    }
}

/* ---------- acoes ---------- */
static double calcApply(double a, char op, double b) {
    switch (op) {
        case '+': return a + b;
        case '-': return a - b;
        case '*': return a * b;
        case '/': return b == 0 ? NAN : a / b;
    }
    return b;
}
static void calcAction(char a) {
    if (a >= '0' && a <= '9') {
        if (g_calcFresh) { g_calcEntry[0] = 0; g_calcFresh = 0; }
        inputDigit(g_calcEntry, a);
    } else if (a == ',') {
        if (g_calcFresh) { strcpy(g_calcEntry, "0"); g_calcFresh = 0; }
        inputComma(g_calcEntry);
    } else if (a == 'C') {
        g_calcAcc = 0; g_calcOp = 0; strcpy(g_calcEntry, "0"); g_calcFresh = 1; g_calcExpr[0] = 0;
    } else if (a == 'B') {
        if (!g_calcFresh) { inputBack(g_calcEntry); if (!g_calcEntry[0]) strcpy(g_calcEntry, "0"); }
    } else if (a == 'N') {
        double v = -parseNum(g_calcEntry);
        char tmp[64]; snprintf(tmp, sizeof(tmp), "%.10f", v);
        int l = (int)strlen(tmp);
        while (l > 0 && tmp[l-1] == '0') tmp[--l] = 0;
        if (l > 0 && tmp[l-1] == '.') tmp[--l] = 0;
        char *dot = strchr(tmp, '.'); if (dot) *dot = ',';
        strncpy(g_calcEntry, tmp, 31); g_calcEntry[31] = 0;
    } else if (a == '%') {
        double v = parseNum(g_calcEntry);
        double r = (g_calcOp == '+' || g_calcOp == '-') ? g_calcAcc * v / 100.0 : v / 100.0;
        char tmp[64]; snprintf(tmp, sizeof(tmp), "%.10f", r);
        int l = (int)strlen(tmp);
        while (l > 0 && tmp[l-1] == '0') tmp[--l] = 0;
        if (l > 0 && tmp[l-1] == '.') tmp[--l] = 0;
        char *dot = strchr(tmp, '.'); if (dot) *dot = ',';
        strncpy(g_calcEntry, tmp, 31); g_calcEntry[31] = 0; g_calcFresh = 0;
    } else if (a == '+' || a == '-' || a == '*' || a == '/') {
        double v = parseNum(g_calcEntry);
        if (g_calcOp && !g_calcFresh) g_calcAcc = calcApply(g_calcAcc, g_calcOp, v);
        else g_calcAcc = v;
        g_calcOp = a; g_calcFresh = 1;
        wchar_t n[64]; fmtNum(g_calcAcc, n, 64);
        char nb[96]; WideCharToMultiByte(CP_UTF8, 0, n, -1, nb, sizeof(nb), NULL, NULL);
        snprintf(g_calcExpr, sizeof(g_calcExpr), "%s %c", nb,
                 a == '*' ? 'x' : a);
        /* volta a entrada para o acumulado formatado simples */
        snprintf(g_calcEntry, sizeof(g_calcEntry), "%.10f", g_calcAcc);
        int l = (int)strlen(g_calcEntry);
        while (l > 0 && g_calcEntry[l-1] == '0') g_calcEntry[--l] = 0;
        if (l > 0 && g_calcEntry[l-1] == '.') g_calcEntry[--l] = 0;
        char *dot = strchr(g_calcEntry, '.'); if (dot) *dot = ',';
    } else if (a == '=') {
        double v = parseNum(g_calcEntry);
        double r = g_calcOp ? calcApply(g_calcAcc, g_calcOp, v) : v;
        wchar_t rn[64], vn[64], an[64];
        fmtNum(r, rn, 64); fmtNum(v, vn, 64); fmtNum(g_calcAcc, an, 64);
        if (g_calcOp) {
            wchar_t resumo[300];
            swprintf(resumo, 300, L"%s %c %s = %s", an,
                     g_calcOp == '*' ? L'x' : g_calcOp, vn, rn);
            histAdd(L"Calculadora", resumo);
        }
        snprintf(g_calcEntry, sizeof(g_calcEntry), "%.10f", r);
        int l = (int)strlen(g_calcEntry);
        while (l > 0 && g_calcEntry[l-1] == '0') g_calcEntry[--l] = 0;
        if (l > 0 && g_calcEntry[l-1] == '.') g_calcEntry[--l] = 0;
        char *dot = strchr(g_calcEntry, '.'); if (dot) *dot = ',';
        g_calcAcc = r; g_calcOp = 0; g_calcFresh = 1; g_calcExpr[0] = 0;
    }
}

static void doAction(char a) {
    if (g_tab == 0) {
        if (a >= '0' && a <= '9') inputDigit(g_parcelas, a);
        else if (a == ',') inputComma(g_parcelas);
        else if (a == 'C') g_parcelas[0] = 0;
        else if (a == 'B') inputBack(g_parcelas);
    } else if (g_tab == 1) {
        char *s = g_descField == 0 ? g_descValor : g_descPct;
        if (a >= '0' && a <= '9') inputDigit(s, a);
        else if (a == ',') inputComma(s);
        else if (a == 'C') s[0] = 0;
        else if (a == 'B') inputBack(s);
    } else if (g_tab == 2) {
        calcAction(a);
    }
    update();
}

static void recordPending(void) {
    wchar_t resumo[300], m1[64], m2[64];
    if (g_tab == 0) {
        double v = parseNum(g_parcelas);
        if (v <= 0) return;
        fmtMoney(v, m1, 64); fmtMoney(v * 0.9, m2, 64);
        swprintf(resumo, 300, L"%s | 10%% OFF %s | 10x ", m1, m2);
        fmtMoney(v / 10, m2, 64); wcscat(resumo, m2);
        histAdd(L"Parcelas", resumo);
    } else if (g_tab == 1) {
        double v = parseNum(g_descValor), pct = parseNum(g_descPct);
        if (v <= 0) return;
        if (pct > 100) pct = 100;
        double final = v * (1 - pct / 100.0);
        fmtMoney(v, m1, 64); fmtMoney(final, m2, 64);
        swprintf(resumo, 300, L"%s - %hs%% = %s | 10x ", m1,
                 g_descPct[0] ? g_descPct : "0", m2);
        fmtMoney(final / 10, m2, 64); wcscat(resumo, m2);
        histAdd(L"Desconto", resumo);
    }
}

/* ---------- janela ---------- */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        g_brBg = CreateSolidBrush(RGB(17, 17, 17));
        g_brDark = CreateSolidBrush(RGB(34, 34, 34));
        g_font = CreateFontW(20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
            0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_fontBig = CreateFontW(28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
            0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_fontTab = CreateFontW(17, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
            0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_fontMono = CreateFontW(20, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
            0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
        const wchar_t *tabNames[4] = {L"Parcelas", L"Desconto", L"Calculadora", L"Hist\u00F3rico"};
        int i;
        for (i = 0; i < 4; i++) {
            g_tabs[i] = CreateWindowW(L"BUTTON", tabNames[i],
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10,
                hwnd, (HMENU)(INT_PTR)(ID_TAB0 + i), NULL, NULL);
            SendMessageW(g_tabs[i], WM_SETFONT, (WPARAM)g_fontTab, TRUE);
        }
        g_display = CreateWindowW(L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE,
            0, 0, 10, 10, hwnd, (HMENU)ID_DISPLAY, NULL, NULL);
        SendMessageW(g_display, WM_SETFONT, (WPARAM)g_fontBig, TRUE);
        g_results = CreateWindowW(L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            0, 0, 10, 10, hwnd, (HMENU)ID_RESULTS, NULL, NULL);
        SendMessageW(g_results, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        for (i = 0; i < 2; i++) {
            g_fields[i] = CreateWindowW(L"BUTTON", L"",
                WS_CHILD | BS_OWNERDRAW, 0, 0, 10, 10,
                hwnd, (HMENU)(INT_PTR)(ID_FIELD0 + i), NULL, NULL);
            SendMessageW(g_fields[i], WM_SETFONT, (WPARAM)g_fontBig, TRUE);
        }
        g_clearHist = CreateWindowW(L"BUTTON", L"Limpar hist\u00F3rico",
            WS_CHILD | BS_OWNERDRAW, 0, 0, 10, 10,
            hwnd, (HMENU)ID_CLEARHIST, NULL, NULL);
        SendMessageW(g_clearHist, WM_SETFONT, (WPARAM)g_font, TRUE);
        histLoad();
        buildKeypad();
        update();
        return 0;
    }
    case WM_SIZE:
        layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = 300;
        mm->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) { KillTimer(hwnd, 1); recordPending(); }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_TAB0 && id < ID_TAB0 + 4) {
            g_tab = id - ID_TAB0;
            buildKeypad();
            update();
        } else if (id == ID_FIELD0 || id == ID_FIELD1) {
            g_descField = id - ID_FIELD0;
            update();
        } else if (id == ID_CLEARHIST) {
            g_nhist = 0; g_lastHistKey[0] = 0; histSave(); update();
        } else if (id >= ID_KEY0 && id < ID_KEY0 + MAXKEYS) {
            int count, rows; const KeyDef *defs = curKeys(&count, &rows);
            int idx = id - ID_KEY0;
            if (idx < count) doAction(defs[idx].action);
        }
        SetFocus(hwnd);
        return 0;
    }
    case WM_CHAR: {
        wchar_t c = (wchar_t)wp;
        if (c >= L'0' && c <= L'9') doAction((char)c);
        else if (c == L',' || c == L'.') doAction(',');
        else if (c == L'+' || c == L'-' || c == L'*' || c == L'/' || c == L'%')
            { if (g_tab == 2) doAction((char)c); }
        else if (c == L'=' || c == L'\r') { if (g_tab == 2) doAction('='); }
        else if (c == 8) doAction('B');
        else if (c == 27) doAction('C');
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_BACK) doAction('B');
        else if (wp == VK_DELETE || wp == VK_ESCAPE) doAction('C');
        else if (wp == VK_RETURN && g_tab == 2) doAction('=');
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkColor(dc, RGB(17, 17, 17));
        return (LRESULT)g_brBg;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        int id = (int)di->CtlID;
        COLORREF bg = RGB(34, 34, 34), fg = RGB(255, 255, 255);
        wchar_t text[128];
        GetWindowTextW(di->hwndItem, text, 128);
        if (id >= ID_TAB0 && id < ID_TAB0 + 4) {
            bg = (id - ID_TAB0 == g_tab) ? RGB(0, 102, 255) : RGB(43, 43, 43);
        } else if (id == ID_FIELD0 || id == ID_FIELD1) {
            bg = RGB(34, 34, 34);
        } else if (id >= ID_KEY0) {
            int count, rows; const KeyDef *defs = curKeys(&count, &rows);
            char a = defs[id - ID_KEY0].action;
            if (a == 'C') bg = RGB(211, 47, 47);
            else if (a == '=') bg = RGB(0, 200, 83);
            else if (a == '+' || a == '-' || a == '*' || a == '/' || a == '%')
                bg = RGB(0, 71, 171);
        } else if (id == ID_CLEARHIST) {
            bg = RGB(43, 43, 43);
        }
        HBRUSH br = CreateSolidBrush(bg);
        FillRect(di->hDC, &di->rcItem, br);
        DeleteObject(br);
        if ((id == ID_FIELD0 && g_descField == 0) ||
            (id == ID_FIELD1 && g_descField == 1)) {
            HPEN pen = CreatePen(PS_SOLID, 3, RGB(0, 102, 255));
            HGDIOBJ old = SelectObject(di->hDC, pen);
            SelectObject(di->hDC, GetStockObject(NULL_BRUSH));
            Rectangle(di->hDC, di->rcItem.left + 1, di->rcItem.top + 1,
                      di->rcItem.right - 1, di->rcItem.bottom - 1);
            SelectObject(di->hDC, old);
            DeleteObject(pen);
        }
        SetTextColor(di->hDC, fg);
        SetBkMode(di->hDC, TRANSPARENT);
        HFONT oldFont = (HFONT)SelectObject(di->hDC,
            (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
        DrawTextW(di->hDC, text, -1, &di->rcItem,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(di->hDC, oldFont);
        return TRUE;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show) {
    (void)hPrev; (void)cmd;
    WNDCLASSW wc; memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(17, 17, 17));
    wc.lpszClassName = L"CalculadoraParcelasGameHub";
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Calculadora de Parcelas",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 366, 620,
        NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);
    SetFocus(hwnd);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
