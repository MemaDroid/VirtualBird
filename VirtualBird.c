/* VirtualBird: Win32 + GDI, Windows 7+. Один exe без зависимостей. */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define W 480
#define H 640
#define GROUND 600
#define BX 110
#define R 14
#define LEVELS 10
enum { MENU, PLAY, PAUSE, DEAD, WIN };

typedef struct { int magic, coins, unlocked, skin, owned, best[LEVELS]; } Save;
typedef struct { float x, y; int on, passed; } Obj;

static Save sv;
static wchar_t dir[MAX_PATH];
static HWND wnd;
static HDC dc;
static HFONT fBig, fSmall;
static int state = MENU, level = 1, score, spawned, kills, running = 1, fps;
static float y, vy, cool, enemyT, last;
static Obj pipe[8], foe[8], shot[16];
static const COLORREF skin[4] = { RGB(255,210,40), RGB(60,150,255), RGB(255,100,180), RGB(50,50,60) };
static const int price[4] = { 0, 20, 40, 80 };
static const wchar_t *skinName[4] = { L"Солнце", L"Небо", L"Роза", L"Ночь" };

static int goal(void) { return 5 + level * 2; }
static float speed(void) { return 130.0f + level * 10; }
static float gap(void) { return 196.0f - level * 6; }

/* ---------- сохранения ---------- */
static void defaults(void) { ZeroMemory(&sv, sizeof sv); sv.magic = 0x31444256; sv.unlocked = 1; sv.owned = 1; }

static void savePath(wchar_t *out, const wchar_t *name) { _snwprintf(out, MAX_PATH - 1, L"%ls\\%ls", dir, name); out[MAX_PATH - 1] = 0; }

static int store(void) {
    wchar_t p[MAX_PATH], t[MAX_PATH];
    savePath(p, L"virtualbird.sav"); savePath(t, L"virtualbird.tmp");
    FILE *f = _wfopen(t, L"wb");
    if (!f) return 0;
    int ok = fwrite(&sv, sizeof sv, 1, f) == 1;
    ok = (fclose(f) == 0) && ok;
    return ok && MoveFileExW(t, p, MOVEFILE_REPLACE_EXISTING);
}

static int load(void) {
    wchar_t p[MAX_PATH]; Save s;
    savePath(p, L"virtualbird.sav");
    FILE *f = _wfopen(p, L"rb");
    if (!f) return 0;
    int ok = fread(&s, sizeof s, 1, f) == 1;
    fclose(f);
    if (!ok || s.magic != 0x31444256 || s.unlocked < 1 || s.unlocked > LEVELS || s.skin < 0 || s.skin > 3 || s.coins < 0) return 0;
    sv = s;
    return 1;
}

static int goodDrive(const wchar_t *p) { wchar_t c = p[0] | 32; return (c == L'c' || c == L'd') && p[1] == L':'; }

static void remember(void) {
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\VirtualBird", L"SaveDir", REG_SZ, dir, (lstrlenW(dir) + 1) * sizeof(wchar_t));
}

static int recall(void) {
    DWORD n = sizeof dir;
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\VirtualBird", L"SaveDir", RRF_RT_REG_SZ, NULL, dir, &n) == ERROR_SUCCESS
        && goodDrive(dir) && GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES;
}

/* Диалог выбора папки. 0 = пользователь отменил. */
static int chooseDir(void) {
    wchar_t old[MAX_PATH], p[MAX_PATH];
    lstrcpyW(old, dir);
    for (;;) {
        BROWSEINFOW bi = {0};
        bi.hwndOwner = wnd;
        bi.lpszTitle = L"Выберите папку для сохранений на диске C или D (можно создать новую)";
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
        if (!id) { lstrcpyW(dir, old); return 0; }
        BOOL got = SHGetPathFromIDListW(id, p);
        CoTaskMemFree(id);
        if (got && goodDrive(p) && lstrlenW(p) < MAX_PATH - 24) {
            lstrcpyW(dir, p);
            Save keep = sv;
            if (load() || (sv = keep, store())) { remember(); return 1; }
        }
        MessageBoxW(wnd, L"Нужна папка на диске C или D с правом записи.", L"VirtualBird", MB_ICONWARNING);
    }
}

/* ---------- игра ---------- */
static void start(void) {
    ZeroMemory(pipe, sizeof pipe); ZeroMemory(foe, sizeof foe); ZeroMemory(shot, sizeof shot);
    y = 300; vy = -250; score = spawned = kills = 0; cool = 0; enemyT = 3; last = 300;
    state = PLAY;
}

static void finish(int s) {
    state = s;
    if (score > sv.best[level - 1]) sv.best[level - 1] = score;
    if (s == WIN && level == sv.unlocked && level < LEVELS) sv.unlocked++;
    if (!store()) MessageBoxW(wnd, L"Не удалось сохранить. Выберите другую папку (F в меню).", L"VirtualBird", MB_ICONWARNING);
}

static void flap(void) { if (state == PLAY) vy = -340; }

static void fire(void) {
    if (state != PLAY || cool > 0) return;
    for (int i = 0; i < 16; i++) if (!shot[i].on) { shot[i] = (Obj){ BX + R, y, 1, 0 }; cool = 0.25f; return; }
}

static void update(float dt) {
    if (state != PLAY) return;
    cool -= dt; vy += 1100 * dt; y += vy * dt;
    if (y < R) { y = R; vy = 0; }

    float right = 0;
    for (int i = 0; i < 8; i++) if (pipe[i].on && pipe[i].x > right) right = pipe[i].x;
    if (spawned < goal() && right < W - 240)
        for (int i = 0; i < 8; i++) if (!pipe[i].on) {
            float c = last + (float)(rand() % 281 - 140);
            if (c < 140) c = 140;
            if (c > 460) c = 460;
            pipe[i] = (Obj){ W + 20, last = c, 1, 0 }; spawned++; break;
        }

    enemyT -= dt;
    if (enemyT <= 0) {
        enemyT = 3.6f - level * 0.2f;
        for (int i = 0; i < 8; i++) if (!foe[i].on) { foe[i] = (Obj){ W + 20, (float)(80 + rand() % 440), 1, 0 }; break; }
    }

    for (int i = 0; i < 16; i++) if (shot[i].on) {
        shot[i].x += 500 * dt;
        if (shot[i].x > W) shot[i].on = 0;
        for (int j = 0; j < 8; j++) {
            if (foe[j].on && fabsf(shot[i].x - foe[j].x) < 18 && fabsf(shot[i].y - foe[j].y) < 18 && shot[i].on) {
                shot[i].on = foe[j].on = 0; kills++; sv.coins += 2;
            }
            if (pipe[j].on && shot[i].x > pipe[j].x && shot[i].x < pipe[j].x + 60 && fabsf(shot[i].y - pipe[j].y) > gap() / 2) shot[i].on = 0;
        }
    }

    for (int i = 0; i < 8; i++) {
        if (foe[i].on) {
            foe[i].x -= (speed() + 50) * dt;
            if (foe[i].x < -20) foe[i].on = 0;
            else if (hypotf(foe[i].x - BX, foe[i].y - y) < R * 2 - 3) { finish(DEAD); return; }
        }
        if (!pipe[i].on) continue;
        pipe[i].x -= speed() * dt;
        if (BX + R - 3 > pipe[i].x && BX - R + 3 < pipe[i].x + 60 && fabsf(y - pipe[i].y) > gap() / 2 - R + 3) { finish(DEAD); return; }
        if (!pipe[i].passed && pipe[i].x + 60 < BX - R) {
            pipe[i].passed = 1; score++; sv.coins++;
            if (score >= goal()) { finish(WIN); return; }
        }
        if (pipe[i].x < -70) pipe[i].on = 0;
    }
    if (y > GROUND - R) finish(DEAD);
}

/* ---------- отрисовка ---------- */
static void box(int l, int t, int r, int b, COLORREF c) { RECT q = { l, t, r, b }; SetDCBrushColor(dc, c); FillRect(dc, &q, GetStockObject(DC_BRUSH)); }
static void ball(float x, float yy, int r, COLORREF c) { SetDCBrushColor(dc, c); Ellipse(dc, (int)x - r, (int)yy - r, (int)x + r, (int)yy + r); }
static void text(int yy, HFONT f, const wchar_t *s) {
    RECT q = { 0, yy, W, yy + 40 };
    SelectObject(dc, f); SetTextColor(dc, RGB(20,30,50));
    DrawTextW(dc, s, -1, &q, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
}
static void bird(float x, float yy, COLORREF c, int dirx) {
    ball(x, yy, R, c);
    ball(x + 6 * dirx, yy - 5, 5, RGB(255,255,255)); ball(x + 7 * dirx, yy - 5, 2, RGB(0,0,0));
    box((int)x + (dirx > 0 ? 10 : -20), (int)yy + 1, (int)x + (dirx > 0 ? 20 : -10), (int)yy + 6, RGB(255,130,0));
    ball(x - 6 * dirx, yy + 3, 7, RGB(255,255,255));
}

static void draw(void) {
    wchar_t s[128];
    box(0, 0, W, GROUND, RGB(140,210,245));
    box(0, GROUND, W, H, RGB(210,180,100)); box(0, GROUND, W, GROUND + 10, RGB(90,180,70));
    if (state != MENU) {
        for (int i = 0; i < 8; i++) if (pipe[i].on) {
            int x = (int)pipe[i].x, top = (int)(pipe[i].y - gap() / 2), bot = (int)(pipe[i].y + gap() / 2);
            box(x, 0, x + 60, top, RGB(70,170,60)); box(x - 4, top - 16, x + 64, top, RGB(50,140,45));
            box(x, bot, x + 60, GROUND, RGB(70,170,60)); box(x - 4, bot, x + 64, bot + 16, RGB(50,140,45));
        }
        for (int i = 0; i < 8; i++) if (foe[i].on) bird(foe[i].x, foe[i].y, RGB(220,50,40), -1);
        for (int i = 0; i < 16; i++) if (shot[i].on) ball(shot[i].x, shot[i].y, 5, RGB(255,80,0));
        bird(BX, y, skin[sv.skin], 1);
        _snwprintf(s, 127, L"Уровень %d   %d/%d   Сбито %d   Монеты %d", level, score, goal(), kills, sv.coins);
        text(10, fSmall, s);
        if (state == PAUSE) text(260, fBig, L"ПАУЗА (P)");
        if (state == DEAD) { text(240, fBig, L"ПРОИГРЫШ"); text(290, fSmall, L"Enter: заново    Esc: меню"); }
        if (state == WIN) { text(240, fBig, level == LEVELS ? L"ИГРА ПРОЙДЕНА!" : L"УРОВЕНЬ ПРОЙДЕН!"); text(290, fSmall, L"Enter: дальше    Esc: меню"); }
    } else {
        text(50, fBig, L"VirtualBird");
        _snwprintf(s, 127, L"Монеты: %d", sv.coins); text(110, fSmall, s);
        _snwprintf(s, 127, L"← Уровень %d из %d →   рекорд %d", level, sv.unlocked, sv.best[level - 1]); text(160, fSmall, s);
        bird(W / 2, 250, skin[sv.skin], 1);
        _snwprintf(s, 127, L"Скин «%ls»  (S: следующий)", skinName[sv.skin]); text(280, fSmall, s);
        for (int i = 1; i < 4; i++) {
            _snwprintf(s, 127, L"%d: %ls (%ls, %d)", i + 1, skinName[i], sv.owned & (1 << i) ? L"куплен" : L"цена", price[i]);
            text(300 + i * 24, fSmall, s);
        }
        text(330 + 70, fSmall, L"1–4: купить или надеть скин");
        text(450, fSmall, L"Enter: играть    F: папка сохранений    Esc: выход");
        text(490, fSmall, L"В игре: Пробел/ЛКМ: взмах, X/ПКМ: огонь, P: пауза");
    }
    _snwprintf(s, 127, L"FPS %d", fps); SelectObject(dc, fSmall); TextOutW(dc, 8, H - 26, s, lstrlenW(s));
}

static void pick(int i) {
    if (!(sv.owned & (1 << i))) {
        if (sv.coins < price[i]) { MessageBeep(MB_ICONWARNING); return; }
        sv.coins -= price[i]; sv.owned |= 1 << i;
    }
    sv.skin = i; store();
}

static void key(WPARAM k) {
    if (state == MENU) {
        if (k == VK_LEFT && level > 1) level--;
        if (k == VK_RIGHT && level < sv.unlocked) level++;
        if (k == 'S') { int i = sv.skin; do i = (i + 1) % 4; while (!(sv.owned & (1 << i))); pick(i); }
        if (k >= '1' && k <= '4') pick((int)k - '1');
        if (k == 'F' && chooseDir()) level = sv.unlocked;
        if (k == VK_RETURN) start();
        if (k == VK_ESCAPE) DestroyWindow(wnd);
        return;
    }
    if (k == VK_ESCAPE) { if (state == PLAY || state == PAUSE) finish(DEAD); state = MENU; return; }
    if (k == 'P') { if (state == PLAY) state = PAUSE; else if (state == PAUSE) state = PLAY; }
    if (k == VK_SPACE || k == VK_UP) flap();
    if (k == 'X' || k == VK_CONTROL) fire();
    if (k == VK_RETURN) {
        if (state == WIN && level < LEVELS) { level++; start(); }
        else if (state == DEAD) start();
        else if (state == WIN) state = MENU;
    }
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN: if (!(l & (1 << 30))) key(w); return 0;
    case WM_LBUTTONDOWN: flap(); return 0;
    case WM_RBUTTONDOWN: fire(); return 0;
    case WM_KILLFOCUS: if (state == PLAY) state = PAUSE; return 0;
    case WM_DESTROY: if (dir[0]) store(); running = 0; PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev; (void)cmd;
    SetProcessDPIAware();
    OleInitialize(NULL);
    srand(GetTickCount());
    defaults();
    if (recall()) load(); else if (!chooseDir()) return 0;
    level = sv.unlocked;

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"VirtualBird";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, W, H };
    AdjustWindowRect(&r, style, FALSE);
    wnd = CreateWindowW(wc.lpszClassName, L"VirtualBird", style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, hi, NULL);
    ShowWindow(wnd, show);

    HDC screen = GetDC(wnd);
    dc = CreateCompatibleDC(screen);
    SelectObject(dc, CreateCompatibleBitmap(screen, W, H));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetBkMode(dc, TRANSPARENT);
    fBig = CreateFontW(36, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Arial");
    fSmall = CreateFontW(18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Arial");

    timeBeginPeriod(1);
    LARGE_INTEGER freq, now, prevT, fpsT;
    QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&prevT); fpsT = prevT;
    int frames = 0;
    while (running) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if (!running) break;
        for (;;) { /* ограничитель 200 FPS */
            QueryPerformanceCounter(&now);
            double left = 0.005 - (double)(now.QuadPart - prevT.QuadPart) / freq.QuadPart;
            if (left <= 0) break;
            if (left > 0.002) Sleep(1);
        }
        float dt = (float)(now.QuadPart - prevT.QuadPart) / freq.QuadPart;
        prevT = now;
        update(dt > 0.03f ? 0.03f : dt);
        if (IsIconic(wnd)) { Sleep(30); continue; }
        draw();
        BitBlt(screen, 0, 0, W, H, dc, 0, 0, SRCCOPY);
        frames++;
        if (now.QuadPart - fpsT.QuadPart >= freq.QuadPart) { fps = frames; frames = 0; fpsT = now; }
    }
    timeEndPeriod(1);
    OleUninitialize();
    return 0;
}
