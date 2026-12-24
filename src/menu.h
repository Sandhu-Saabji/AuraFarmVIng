// ---- the settings menu: F7, or RB + D-pad up ([menu]) ----
// The game has no functions for drawing, so this is a window of its own over the game's: always on top, never in focus,
// clicks go through it, and it is only there while the menu is open and the game is in front.
// The pad is read where the launcher reads it (XInput, or SDL 3), so any pad that plays the game works, and what the menu
// uses is kept from the game. The approach comes from gVIro-Aim (GPL-3.0-or-later) and ViceHook (MIT); the code is new.
enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_A = 16, B_B = 32, B_RB = 64, B_DIRS = 15, B_OTHER = 256 /* and up: the rest */ };
static int cMenu = 1, cMenuPad = 1, cMenuKey = VK_F7;
static volatile LONG g_menuOpen;
static volatile LONG g_menuThread;

// ---- what the pads do ----
typedef struct { void* volatile pad; volatile LONG tid, at, bits, kept, stick; } PadSeen;  // one per pad and reader
static PadSeen g_seen[16];
static PadSeen* padSlot(void* pad) {
    const LONG me = (LONG)GetCurrentThreadId(), t = (LONG)GetTickCount();
    for (int i = 0; i < 16; i++) if (g_seen[i].pad == pad && g_seen[i].tid == me) return g_seen[i].at = t, &g_seen[i];
    for (int i = 0; i < 16; i++) {
        PadSeen* s = &g_seen[i];
        void* was = s->pad;
        if (was && t - s->at < 5000) continue;
        if (InterlockedCompareExchangePointer(&s->pad, (void*)1, was) != was) continue;
        s->tid = me, s->at = t, s->bits = s->kept = s->stick = 0, s->pad = pad;
        return s;
    }
    return NULL;
}
// Takes in one button and says whether the game gets to see it. A button that was kept from it stays so until it is let go.
static int padButton(PadSeen* s, LONG bit, int down) {
    if (!down) { s->bits &= ~bit, s->kept &= ~bit; return 0; }
    s->bits |= bit;
    if (g_menuOpen || (bit == B_UP && cMenuPad && (s->bits & B_RB))) s->kept |= bit;
    return !(s->kept & bit);
}
static LONG stickDir(int x, int y) {  // y: up is positive
    const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (ax < 18000 && ay < 18000) return 0;
    return ay >= ax ? y > 0 ? B_UP : B_DOWN : x > 0 ? B_RIGHT : B_LEFT;
}

typedef struct { uint32_t packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; } XState;
typedef uint32_t (WINAPI* XGet)(uint32_t, XState*);
static XGet g_origX;
static uint32_t WINAPI hkX(uint32_t user, XState* st) {
    static volatile LONG turn[4];
    const uint32_t r = g_origX(user, st);
    PadSeen* s;
    if (r || !st || user > 3 || !(s = padSlot((void*)(uintptr_t)(user + 16)))) return r;
    static const struct { uint16_t x; LONG b; } map[] = {{0x0200, B_RB}, {1, B_UP}, {2, B_DOWN}, {4, B_LEFT}, {8, B_RIGHT}, {0x1000, B_A}, {0x2000, B_B}};
    uint16_t out = 0;
    for (int bit = 0; bit < 7; bit++) if (padButton(s, map[bit].b, st->buttons & map[bit].x)) out |= map[bit].x;
    for (int bit = 0; bit < 16; bit++) {
        const uint16_t m = (uint16_t)(1 << bit);
        if (!(m & 0x320F) && padButton(s, B_OTHER << bit, st->buttons & m)) out |= m;
    }
    s->stick = stickDir(st->lx, st->ly);
    if (g_menuOpen) st->lt = st->rt = 0, st->lx = st->ly = st->rx = st->ry = 0;
    if (out != st->buttons || g_menuOpen) turn[user]++;  // a new number, or a reader may skip the changed state
    st->buttons = out, st->packet += (uint32_t)turn[user];
    return r;
}

typedef uint8_t (*SdlButton)(void*, int);
typedef int16_t (*SdlAxis)(void*, int);
static SdlButton g_origB;
static SdlAxis g_origA;
static uint8_t hkSdlButton(void* pad, int b) {
    static const LONG map[15] = {B_A, B_B, 0, 0, 0, 0, 0, 0, 0, 0, B_RB, B_UP, B_DOWN, B_LEFT, B_RIGHT};
    const uint8_t r = g_origB(pad, b);
    if (!pad || b < 0) return r;
    if (b > 21) return g_menuOpen ? 0 : r;
    PadSeen* s = padSlot(pad);
    return s ? (uint8_t)padButton(s, b < 15 && map[b] ? map[b] : B_OTHER << b, r) : r;
}
static int16_t hkSdlAxis(void* pad, int a) {
    static volatile LONG lx;
    const int16_t v = g_origA(pad, a);
    if (!pad) return v;
    PadSeen* s = a < 2 ? padSlot(pad) : NULL;
    if (a == 0) lx = v;
    if (a == 1 && s) s->stick = stickDir(lx, -(int)v);
    return g_menuOpen ? 0 : v;
}

// The keyboard, for launchers that ask for keys this way
static const uint8_t kKeys[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE};
typedef SHORT (WINAPI* KeyGet)(int);
static KeyGet g_origKey;
static SHORT WINAPI hkKey(int vk) {
    static volatile uint8_t kept[256];
    const SHORT r = g_origKey(vk);
    if ((LONG)GetCurrentThreadId() == g_menuThread || !memchr(kKeys, vk & 255, sizeof kKeys)) return r;
    if (!(r & 0x8000)) kept[vk & 255] = 0;
    else if (g_menuOpen) kept[vk & 255] = 1;
    return kept[vk & 255] || g_menuOpen ? 0 : r;
}
static int hookOne(HMODULE m, const char* name, void* to, void** orig) {
    void* t = m ? (void*)GetProcAddress(m, name) : NULL;
    if (!t) return 0;
    MH_STATUS s = MH_CreateHook(t, to, orig);
    if (s == MH_OK) s = MH_EnableHook(t);
    say("menu: %s: %s", name, MH_StatusToString(s));
    return 1;
}
// The launcher may load these later, so they are looked for again
static void padHooks(void) {
    static int x, sdl, key;
    static const wchar_t* const names[] = {L"xinput1_4.dll", L"xinput9_1_0.dll", L"xinput1_3.dll"};
    for (int i = 0; i < 3 && !x; i++) x = hookOne(GetModuleHandleW(names[i]), "XInputGetState", (void*)hkX, (void**)&g_origX);
    if (!sdl && GetModuleHandleW(L"SDL3.dll")) {
        sdl = 1;
        hookOne(GetModuleHandleW(L"SDL3.dll"), "SDL_GetGamepadButton", (void*)hkSdlButton, (void**)&g_origB);
        hookOne(GetModuleHandleW(L"SDL3.dll"), "SDL_GetGamepadAxis", (void*)hkSdlAxis, (void**)&g_origA);
    }
    if (!key) key = 1, hookOne(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState", (void*)hkKey, (void**)&g_origKey);
}
static LONG padsNow(void) {
    const LONG t = (LONG)GetTickCount();
    LONG b = 0;
    for (int i = 0; i < 16; i++) if (g_seen[i].pad && t - g_seen[i].at < 1000) b |= g_seen[i].bits | (g_menuOpen ? g_seen[i].stick : 0);
    return b;
}
static int keyDown(int vk) { return ((g_origKey ? g_origKey : GetAsyncKeyState)(vk) & 0x8000) != 0; }

// ---- the settings in it ----
enum { K_SWITCH, K_DB, K_SONGS, K_SECONDS_MS, K_METRES, K_SECONDS };
typedef struct {
    const wchar_t *head, *name, *help;
    int kind;
    volatile int* i;
    volatile double* d;
    const wchar_t *section, *key;
    double lo, hi, step;
    int hear;  // what A plays: 1 the pose song, 2 the switch song, 3 the switch song around its downbeat
} Row;
static const Row kRows[] = {
    {L"Songs", L"Song Volume", L"For both songs. 0 dB is as loud as the game's radio.", K_DB, 0, &cDb, L"song", L"volume_db", -30, 20, 1, 1},
    {0, L"Loop swag song", L"On: it starts again for as long as the pose lasts. Off: it plays once per pose.", K_SWITCH, &cLoop, 0, L"song", L"repeat", 0, 1, 1, 0},
    {0, L"Song on switch", L"Alternating: a random mix of swag and aura. Aura: always aura.", K_SONGS, &sAlways, 0, L"switch_song", L"always", 0, 1, 1, 0},
    {0, L"Downbeat on Character Switch", L"Where the hit is in your file. Hold to go faster. The value lights up on the downbeat when you listen.", K_SECONDS_MS, &sDownbeat, 0, L"switch_song", L"downbeat_at_ms", 0, 3600000, 1, 3},
    {L"Radio", L"No song while radio is audible", L"Your headphones, your car, and any radio or club music close to you.", K_SWITCH, &cSilent, 0, L"radio", L"stay_silent", 0, 1, 1, 0},
    {0, L"Distance from radio until song plays", L"For car radios, measured from the middle of the car. Off: they don't count.", K_METRES, 0, &cCarNear, L"radio", L"car_distance_m", 0, 100, 0.5, 0},
    {0, L"Distance from world radio until song plays", L"For radios out in the open. One in your room always counts, one behind a wall doesn't. Off: only cars and clubs count.", K_METRES, 0, &cWorldNear, L"radio", L"world_distance_m", 0, 100, 0.5, 0},
    {L"Idle camera after a switch", L"Start when posing", L"Idle Camera has to be on in the game's settings.", K_SWITCH, &cSwCam, 0, L"switch_camera", L"enabled", 0, 1, 1, 0},
    {0, L"Time before start", L"Counted from the end of the switch.", K_SECONDS_MS, &cSwCamDelay, 0, L"switch_camera", L"delay_ms", 0, 600000, 500, 0},
    {0, L"Resume after", L"Seconds without input until it returns. Off: only once.", K_SECONDS, &cSwCamBack, 0, L"switch_camera", L"back_after_s", 0, 3600, 1, 0},
    {L"Idle camera while you play", L"Start at rest", L"Hold B / Circle to rest. Idle Camera has to be on in the game's settings.", K_SWITCH, &cRest, 0, L"rest_camera", L"enabled", 0, 1, 1, 0},
    {0, L"Time before start", L"Counted from the moment you rest.", K_SECONDS_MS, &cRestDelay, 0, L"rest_camera", L"delay_ms", 0, 600000, 500, 0},
    {0, L"Resume after", L"Seconds without input until it returns. Off: only once.", K_SECONDS, &cRestBack, 0, L"rest_camera", L"back_after_s", 0, 3600, 1, 0},
    {L"Lucia", L"Apply all for Lucia", L"Both songs, the downbeat and the idle camera, the same way as for Jason.", K_SWITCH, &cLucia, 0, L"characters", L"lucia", 0, 1, 1, 0},
};
#define TOGGLE(r) ((r)->kind == K_SWITCH || (r)->kind == K_SONGS)
enum { ROWS = sizeof kRows / sizeof *kRows, HEADS = 5 };

static struct {
    HWND wnd, game;
    RECT at;
    double scale;
    int row, byPad, saveBad, lit, noFile;
    uint32_t dirty;
    ULONGLONG changed, away, hearAt, hearEnd;
    HFONT title, head, text, small;
} M = {.byPad = 1};

static double rowGet(const Row* r) { return r->d ? *r->d : *r->i; }
static void rowValue(const Row* r, wchar_t* t, size_t n) {
    const double v = rowGet(r);
    if (r->kind == K_SWITCH) _snwprintf(t, n, v ? L"On" : L"Off");
    else if (v != v) _snwprintf(t, n, L"%d%% of the file", cVolume);  // an ini from before volume_db
    else if (r->kind == K_DB) _snwprintf(t, n, v == (int)v ? L"%+.0f dB" : L"%+.1f dB", v);
    else if (r->kind == K_SONGS) _snwprintf(t, n, v ? L"Aura" : L"Alternating");
    else if (r->kind == K_SECONDS_MS) _snwprintf(t, n, r->hear ? L"%.3f s" : v ? L"%.1f s" : L"None", v / 1000);
    else if (r->kind == K_METRES) _snwprintf(t, n, v ? v == (int)v ? L"%.0f m" : L"%.1f m" : L"Off", v);
    else _snwprintf(t, n, v ? L"%.0f s" : L"Off", v);
    if (r->kind == K_DB && v == 0) wcscpy(t, L"0 dB");
}
static void rowChange(const Row* r, int dir, int times) {
    double v = rowGet(r);
    if (v != v) v = 0;
    else if (TOGGLE(r)) v = !v;
    else v += dir * r->step * times;
    v = v < r->lo ? r->lo : v > r->hi ? r->hi : v;
    if (r->d) *r->d = v;
    else *r->i = (int)v;
    M.dirty |= 1u << (r - kRows), M.changed = GetTickCount64();
}
static void menuSave(void) {
    int bad = 0;
    for (int i = 0; i < ROWS; i++) {
        if (!(M.dirty >> i & 1)) continue;
        const Row* r = &kRows[i];
        wchar_t t[32];
        if (r->d) _snwprintf(t, 32, L"%.6g", *r->d);
        else _snwprintf(t, 32, L"%d", *r->i);
        if (!WritePrivateProfileStringW(r->section, r->key, t, near_(L"AuraFarmVIng.ini"))) bad = 1;
        say("menu: %ls %ls=%ls%s", r->section, r->key, t, bad ? " (NOT SAVED: the ini can't be written)" : "");
    }
    M.dirty = 0, M.saveBad = bad;
}
static void hearStop(void) { M.hearAt = 0, M.lit = 0; InterlockedExchange(&g_hear, 0); SetEvent(g_wake); }
static void hearStart(int what) {
    M.noFile = what == 1 ? !g_havePose : !g_haveSwitch;
    if (M.noFile) return;
    M.hearAt = GetTickCount64();
    M.hearEnd = what == 3 ? M.hearAt + (sDownbeat < HEAR_BEFORE ? sDownbeat : HEAR_BEFORE) + 1500 : 0;
    InterlockedExchange(&g_hear, what);
    SetEvent(g_wake);
}

// ---- drawing ----
#define C_BACK RGB(24, 16, 30)
#define C_PICK RGB(66, 34, 72)
#define C_TEXT RGB(244, 236, 242)
#define C_DIM  RGB(176, 158, 178)
#define C_HOT  RGB(255, 138, 128)
#define C_LIT  RGB(255, 226, 120)
enum { W_MENU = 520, H_TITLE = 60, H_HEAD = 34, H_ROW = 32, H_HELP = 66, H_KEYS = 40, PAD = 24 };
enum { H_MENU = H_TITLE + HEADS * H_HEAD + ROWS * H_ROW + 10 + H_HELP + H_KEYS };
static int px(double v) { return (int)(v * M.scale + 0.5); }
static void box(HDC dc, int x, int y, int w, int h, COLORREF c) {
    const RECT r = {px(x), px(y), px(x + w), px(y + h)};
    SetDCBrushColor(dc, c), FillRect(dc, &r, GetStockObject(DC_BRUSH));
}
static void put(HDC dc, HFONT f, const wchar_t* t, int x, int y, int w, int h, COLORREF c, UINT how) {
    RECT r = {px(x), px(y), px(x + w), px(y + h)};
    SelectObject(dc, f), SetTextColor(dc, c), DrawTextW(dc, t, -1, &r, how | DT_NOPREFIX);
}
static void menuPaint(HDC dc) {
    const UINT line = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    wchar_t t[200];
    SetBkMode(dc, TRANSPARENT);
    box(dc, 0, 0, W_MENU, H_MENU + 2, C_BACK);
    for (int i = 0; i < H_MENU; i += 4) {  // the edge: pink into orange
        const int k = i * 255 / H_MENU;
        box(dc, 0, i, 5, 5, RGB(255, 78 + k * 90 / 255, 150 - k * 70 / 255));
    }
    put(dc, M.title, L"Aura FarmVIng", PAD, 6, 340, H_TITLE - 8, C_TEXT, line);
    put(dc, M.small, L"Version " VERSION_W, W_MENU - PAD - 130, 6, 130, H_TITLE - 8, C_DIM, line | DT_RIGHT);
    int y = H_TITLE;
    for (int i = 0; i < ROWS; i++) {
        const Row* r = &kRows[i];
        const int me = i == M.row;
        if (r->head) put(dc, M.head, r->head, PAD, y + 4, 300, H_HEAD - 4, C_HOT, line), y += H_HEAD;
        if (me) box(dc, 5, y, W_MENU - 5, H_ROW, C_PICK);
        put(dc, M.text, r->name, PAD, y, 350, H_ROW, C_TEXT, line);
        wchar_t v[48];
        rowValue(r, v, 40);
        if (me) _snwprintf(t, 60, L"\x2039  %ls  \x203A", v);
        else wcscpy(t, v);
        put(dc, M.text, t, W_MENU - PAD - 170, y, 170, H_ROW, me && M.lit ? C_LIT : me ? C_HOT : C_DIM, line | DT_RIGHT);
        y += H_ROW;
    }
    y += 10;
    box(dc, PAD, y, W_MENU - 2 * PAD, 1, RGB(74, 54, 80));
    const Row* r = &kRows[M.row];
    const wchar_t* help = r->help;
    if (M.saveBad) help = L"AuraFarmVIng.ini couldn't be saved, so changes last until you close the game.";
    else if (M.noFile) help = r->hear == 1 ? L"There is no song to play: swag.mp3 isn't in the mods folder." : L"There is no song to play: aura.mp3 isn't in the mods folder.";
    put(dc, M.small, help, PAD, y + 10, W_MENU - 2 * PAD, H_HELP - 12, C_TEXT, DT_WORDBREAK);
    const wchar_t* a = r->hear ? M.hearAt ? L"Stop" : L"Listen" : TOGGLE(r) ? L"Change" : NULL;
    if (M.byPad) _snwprintf(t, 200, L"D-pad  Choose and change%ls%ls     B  Close", a ? L"     A  " : L"", a ? a : L"");
    else _snwprintf(t, 200, L"Arrows  Choose and change%ls%ls     Esc  Close", a ? L"     Enter  " : L"", a ? a : L"");
    put(dc, M.small, t, PAD, y + H_HELP - 2, W_MENU - 2 * PAD, H_KEYS - 6, C_DIM, line);
}
static HFONT face(int size, int weight) {
    return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
}
static LRESULT CALLBACK menuProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_CLOSE) return 0;
    if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
    PAINTSTRUCT p;
    HDC dc = BeginPaint(w, &p), mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, px(W_MENU), px(H_MENU));
    HGDIOBJ was = SelectObject(mem, bmp), font = SelectObject(mem, M.text);
    menuPaint(mem);
    BitBlt(dc, 0, 0, px(W_MENU), px(H_MENU), mem, 0, 0, SRCCOPY);
    SelectObject(mem, font), SelectObject(mem, was), DeleteObject(bmp), DeleteDC(mem), EndPaint(w, &p);
    return 0;
}

// ---- opening, moving through it, closing ----
static HWND gameInFront(void) {
    HWND f = GetForegroundWindow();
    DWORD pid = 0;
    if (!f || f == M.wnd || IsIconic(f)) return NULL;
    GetWindowThreadProcessId(f, &pid);
    return pid == GetCurrentProcessId() ? f : NULL;
}
static void place(void) {  // over the left side of the game's window, so he stays in view
    RECT c;
    POINT o = {0, 0};
    if (!GetClientRect(M.game, &c) || c.bottom < 200) return;
    ClientToScreen(M.game, &o);
    OffsetRect(&c, o.x, o.y);
    if (EqualRect(&c, &M.at)) return;
    M.at = c;
    const int h = c.bottom - c.top, w = c.right - c.left;
    M.scale = h / 1080.0 < 0.6 ? 0.6 : h / 1080.0;
    if (px(H_MENU) > h) M.scale = (double)h / H_MENU;
    HFONT old[] = {M.title, M.head, M.text, M.small};
    M.title = face(25, 600), M.head = face(16, 600), M.text = face(18, 400), M.small = face(16, 400);
    for (int i = 0; i < 4; i++) if (old[i]) DeleteObject(old[i]);
    SetWindowPos(M.wnd, HWND_TOPMOST, c.left + w * 4 / 100, c.top + (h - px(H_MENU)) / 2, px(W_MENU), px(H_MENU), SWP_NOACTIVATE);
}
static void menuOpen(int open, const char* why) {
    if (open == g_menuOpen) return;
    if (open) {
        if (!M.saveBad) readSettings();  // so changes made in the ini meanwhile show up too
        SetRectEmpty(&M.at), M.away = 0, M.noFile = 0;
        place();
    } else hearStop();
    InterlockedExchange(&g_menuOpen, open);
    if (!open && M.dirty) menuSave();
    ShowWindow(M.wnd, open ? SW_SHOWNOACTIVATE : SW_HIDE);
    InvalidateRect(M.wnd, NULL, FALSE);
    say("menu: %s (%s)", open ? "open" : "closed", why);
}
static void menuTick(void) {
    static LONG was;
    static ULONGLONG heldAt, stepAt, hooksAt;
    const ULONGLONG now = GetTickCount64();
    if (now - hooksAt >= 1000) hooksAt = now, padHooks();
    HWND game = gameInFront();
    LONG keys = 0;
    static const LONG bit[] = {B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B};
    if (g_menuOpen) for (int i = 0; i < 6; i++) if (keyDown(kKeys[i])) keys |= bit[i];
    const int f = cMenuKey && keyDown(cMenuKey);
    static int wasF;
    const int hotkey = f && !wasF && game;
    wasF = f;
    const LONG pads = padsNow(), all = pads | keys, fresh = all & ~was, before = was;
    was = all;
    if (hotkey) { M.byPad = 0, menuOpen(!g_menuOpen, "key"); return; }
    if (cMenuPad && game && (fresh & B_UP) && (before & B_RB)) { M.byPad = 1, menuOpen(!g_menuOpen, "pad"); return; }
    static int wasOpen;
    const int first = g_menuOpen && !wasOpen;
    wasOpen = g_menuOpen;
    if (!g_menuOpen) return;
    if (!game) {  // another window came in front
        if (!M.away) M.away = now;
        if (now - M.away > 500) menuOpen(0, "the game isn't in front");
        return;
    }
    M.away = 0, M.game = game;
    place();
    if (M.dirty && now - M.changed > 700) menuSave(), InvalidateRect(M.wnd, NULL, FALSE);
    LONG go = fresh;
    if (fresh) M.byPad = !(fresh & keys);
    if (!(all & B_DIRS) || (fresh & B_DIRS)) heldAt = stepAt = now;
    else if (now - heldAt >= 380 && now - stepAt >= 60) stepAt = now, go |= all & B_DIRS;
    if (before & all & B_RB) go &= ~B_DIRS;
    const Row* r = &kRows[M.row];
    int paint = go != 0 || first;
    if (go & B_B) { menuOpen(0, "closed by the player"); return; }
    if (go & (B_UP | B_DOWN)) {
        M.row = (M.row + (go & B_DOWN ? 1 : ROWS - 1)) % ROWS;
        M.noFile = 0, hearStop();
    } else if (go & (B_LEFT | B_RIGHT)) {
        const ULONGLONG held = now - heldAt;
        if (!TOGGLE(r) || (fresh & B_DIRS)) rowChange(r, go & B_RIGHT ? 1 : -1, r->hear != 3 ? 1 : held > 4000 ? 100 : held > 1500 ? 10 : 1);
    } else if (go & B_A) {
        if (TOGGLE(r)) rowChange(r, 1, 1);
        else if (r->hear) { if (M.hearAt) hearStop(); else hearStart(r->hear); }
    }
    if (M.hearAt) {
        const int d = deckMs() - sDownbeat, lit = r->hear == 3 && now - M.hearAt > 100 && d >= 0 && d < 200;
        if (lit != M.lit) M.lit = lit, paint = 1;
        if (M.hearEnd && now > M.hearEnd) hearStop(), paint = 1;
    }
    if (paint) InvalidateRect(M.wnd, NULL, FALSE);
}
static DWORD WINAPI menuThread(void* self) {
    // Real pixels, whatever the display scaling is
    typedef void* (WINAPI* Dpi)(void*);
    Dpi dpi = (Dpi)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
    if (dpi) dpi((void*)(intptr_t)-4);
    g_menuThread = (LONG)GetCurrentThreadId();
    WNDCLASSW c = {.lpfnWndProc = menuProc, .hInstance = self, .lpszClassName = L"AuraFarmVIngMenu"};
    RegisterClassW(&c);
    M.wnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, c.lpszClassName, L"Aura FarmVIng",
                            WS_POPUP, 0, 0, 10, 10, NULL, NULL, self, NULL);
    if (!M.wnd) return say("menu: no window (%lu)", GetLastError()), 0;
    SetLayeredWindowAttributes(M.wnd, 0, 242, LWA_ALPHA);
    say("menu: ready (key %d, pad shortcut %s)", cMenuKey, cMenuPad ? "on" : "off");
    for (MSG m;;) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        menuTick();
        MsgWaitForMultipleObjects(0, NULL, FALSE, 15, QS_ALLINPUT);
    }
}
static int menuKeySetting(void) {
    wchar_t t[32];
    GetPrivateProfileStringW(L"menu", L"key", L"F7", t, 32, near_(L"AuraFarmVIng.ini"));
    const int n = (t[0] | 32) == L'f' ? _wtoi(t + 1) : 0;
    return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
}
