// AuraFarmVIng: plays a song while Jason is posing in GTA VI (Xbox Series build 1.0.2.1, on VODKA).
// It can hold the switch camera for the song and bring on the game's own idle camera while he rests. The song plays from inside the game's process.
// Function addresses: ViceHook's NativeDB (CC BY 4.0). Pause flags: gVIro-Aim (GPL-3.0-or-later).
// Hooking: MinHook (BSD 2-clause). Audio: miniaudio (public domain / MIT-0).
// Volume matching and the radio's addresses: GTA VI Spotify Radio by c4k3ss (MIT).
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "MinHook.h"
#include "miniaudio.h"

#define BUILD_STAMP 0x6AF783D4u
#define MIN_IMAGE   0x0ABBEF50u
#define MAX_LOG     (16 * 1024 * 1024)
#define JASON       0x072B3FF4u
#define LUCIA       0xD058819Fu
#define USER_PAUSE  0x0ABBE2E0u
#define MENU_PAUSE  0x0ABBE2E1u

typedef struct { uint64_t* args; uint64_t* ret; int32_t argc; int32_t retc; } Ctx;
typedef void (*Handler)(Ctx*);
typedef struct { const char* name; uint32_t rva; uint64_t id; } Native;

enum { PED_ID, FRAME, PLAYER, CHARACTER, LOADING, SWITCHING, FADED_IN, FADED_OUT, GAMECAM, EXISTS, DEAD, VISIBLE, ONSCREEN,
       MODEL, SPEED, IN_CAR, STILL, STOPPED, WALKING, SCN_ACTIVE, SCN_ANY, SCN_EXIT, SCN_TASK, SCN_BASE, SCN_TYPE, TASK_ON, CAM_AT, PED_AT,
       AGO, CINECAM, LAST_CAR, INTERIOR, INTERIOR_AT, ARRESTED, CUFFED, COUNT };
static const Native N[COUNT] = {
    {"PLAYER_PED_ID", 0x4504480, 0x6471F11FF69D8A77}, {"GET_FRAME_COUNT", 0x3E85700, 0x030EFF3E882056A7},
    {"GET_PLAYER_INDEX", 0x4501320, 0x26A8372BB81C7A4F}, {"PLAYER_CHARACTER_HASH", 0x4500A90, 0x6BB683FC651CCE47},
    {"LOADING_SCREEN", 0x3CCE040, 0x6F9A64F38E2B40A7}, {"PLAYER_SWITCH", 0x445FE00, 0xAD6886E212DF34E0},
    {"FADED_IN", 0x3CD48C0, 0x0430B50DC8065BD9}, {"FADED_OUT", 0x3CD4910, 0x20D007B80AB8D37F},
    {"GAMEPLAY_CAM", 0x3CD4260, 0xB7CB1BED799F158E}, {"DOES_ENTITY_EXIST", 0x3C07510, 0xD1F0E9882BD42914},
    {"IS_ENTITY_DEAD", 0x3C0DDB0, 0x18AFB44582A4E077}, {"IS_ENTITY_VISIBLE", 0x3C0E7D0, 0x805BFB3500369134},
    {"IS_ENTITY_ON_SCREEN", 0x3C0E320, 0x272487E09EC3EA2A}, {"GET_ENTITY_MODEL", 0x3C0A460, 0x6DEF2C9A2589560C},
    {"GET_ENTITY_SPEED", 0x3C0A900, 0x5ACC207E04945AEF}, {"IS_PED_IN_ANY_VEHICLE", 0x4BF5E90, 0xE2DA35F466854298},
    {"IS_PED_STILL", 0x44C0940, 0x1070FE7F53D6DAC1}, {"IS_PED_STOPPED", 0x4BD19B0, 0x0B475DEBACF6BB09},
    {"IS_PED_WALKING", 0x44C09C0, 0xD464F8E521B3E7B4}, {"IS_PED_ACTIVE_IN_SCENARIO", 0x445FAB0, 0x7D37D33C55ECA06B},
    {"IS_PED_USING_ANY_SCENARIO", 0x445FC30, 0x7F07AEBCA854B5CF}, {"IS_PED_EXITING_SCENARIO", 0x445FB30, 0xFF376882F3C34D19},
    {"PED_HAS_USE_SCENARIO_TASK", 0x4460AF0, 0x37863328D6A1C331}, {"PED_IS_IN_SCENARIO_BASE", 0x445FBB0, 0x7648196AFD1444C6},
    {"SCENARIO_TYPE", 0x445F1E0, 0xAA78625DD2FA8E44}, {"GET_IS_TASK_ACTIVE", 0x44BEC30, 0x3855BEAA4F89FCCE},
    {"FINAL_RENDERED_CAM_COORD", 0x3CD2F10, 0x13D4BE90ACAD1FDA}, {"GET_ENTITY_COORDS", 0x3C09D00, 0x6C660BB25792A0F9},
    {"GET_CONTROL_HOW_LONG_AGO", 0x4BC8AE0, 0x6D512745282DD0AA}, {"IS_CINEMATIC_CAM_RENDERING", 0x3CD3D20, 0xCE552407408387F8},
    {"GET_PLAYERS_LAST_VEHICLE", 0x4501530, 0xF4F4E615D069188D}, {"GET_INTERIOR_FROM_ENTITY", 0x3E85E00, 0xA89B909E4BE89767}, {"GET_INTERIOR_AT_COORDS", 0x3E85D40, 0xA3B96F8F322C9361},
    {"IS_PED_BEING_ARRESTED", 0x44C0500, 0xBA0129776F5F60C5}, {"IS_PED_CUFFED", 0x44C05E0, 0x436EF97A8B1AA64C},
};

static uint8_t* g_base;
static Handler g_origPed;
static HANDLE g_log = INVALID_HANDLE_VALUE;
static DWORD g_logSize;
static ULONGLONG g_start;
static volatile LONG g_busy, g_off;
static const char* g_calling = "";

static void say(const char* fmt, ...) {
    if (g_log == INVALID_HANDLE_VALUE || g_logSize > MAX_LOG) return;
    char b[3000];
    const ULONGLONG t = GetTickCount64() - g_start;
    int n = snprintf(b, sizeof b, "[%02llu:%02llu.%03llu] ", t / 60000, t / 1000 % 60, t % 1000);
    va_list a;
    va_start(a, fmt);
    int m = vsnprintf(b + n, sizeof b - n - 2, fmt, a);
    va_end(a);
    n += m < 0 ? 0 : m < (int)sizeof b - n - 2 ? m : (int)sizeof b - n - 3;
    b[n++] = '\r', b[n++] = '\n';
    DWORD w;
    WriteFile(g_log, b, n, &w, NULL);
    g_logSize += n;
}

static int cTrace;
static int readable(const uint8_t* p, size_t n);
static volatile DWORD g_ourThread;  // the thread that is looking at the game right now
static uint64_t R[16];
static uint64_t call(int which, int argc, const uint64_t* args) {
    uint64_t a[16] = {0};
    if (argc) memcpy(a, args, argc * 8);
    memset(R, 0, sizeof R);
    Ctx c = {a, R, argc, 4};
    g_calling = N[which].name;
    (which == PED_ID ? g_origPed : (Handler)(g_base + N[which].rva))(&c);
    return R[0];
}
static int flag(int which) { return (call(which, 0, NULL) & 0xFF) != 0; }
static uint64_t ped(int which, const uint64_t e[2], int extra) {  // extra: how many false flags follow the ped
    uint64_t a[8] = {e[0], e[1]};
    return call(which, 2 + extra, a);
}
static int pedFlag(int which, const uint64_t e[2], int extra) { return (ped(which, e, extra) & 0xFF) != 0; }


// ---- the recorder ([trace] trace=1): which of the game's own calls run a switch, and what they answer ----
#include "tracelist.h"
enum { NTRACE = sizeof kTrace / sizeof *kTrace };
typedef struct { int i; Handler orig; volatile LONG on; LONG calls, lines, last; ULONGLONG first, end; uint32_t args[48]; int nargs; } Slot;
static Slot g_slot[NTRACE];
static volatile LONG g_recording, g_settled;
static ULONGLONG g_recAt;
static int g_quiet;  // recording a rest, not a switch
static CRITICAL_SECTION g_recLock;

static void traced(Ctx* c, Slot* s) {
    if (!g_recording || c->argc < 0 || GetCurrentThreadId() == g_ourThread) { s->orig(c); return; }
    uint64_t a[8] = {0};
    const int n = c->argc > 8 ? 8 : c->argc;
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) a[i] = c->args[i], h = (h ^ (uint32_t)a[i] ^ (uint32_t)(a[i] >> 32)) * 16777619u;
    uint64_t* ret = c->ret;
    s->orig(c);
    const LONG v = kTrace[s->i].isBool ? (LONG)(ret[0] & 0xFF) != 0 : 0;
    const ULONGLONG now = GetTickCount64();
    EnterCriticalSection(&g_recLock);
    if (g_recording) {
        int fresh = 1;
        for (int i = 0; i < s->nargs; i++) fresh &= s->args[i] != h;
        if (fresh && s->nargs < 48) s->args[s->nargs++] = h; else fresh = 0;
        const int turned = s->calls && v != s->last;
        if ((fresh || turned) && s->lines < (g_settled ? 12 : g_quiet ? 0 : 24)) {
            char t[200] = "";
            int m = 0;
            for (int i = 0; i < n; i++) m += snprintf(t + m, sizeof t - m, " %llX", (unsigned long long)a[i]);
            s->lines++;
            say("  T +%.3f %s(%s )%s%s", (now - g_recAt) / 1000.0, kTrace[s->i].name, t, kTrace[s->i].isBool ? v ? " = YES" : " = no" : "", turned ? "  <- changed" : "");
        }
        if (!s->calls) s->first = now;
        s->calls++, s->end = now, s->last = v;
    }
    LeaveCriticalSection(&g_recLock);
}
static void recStart(ULONGLONG now) {
    if (!cTrace && !g_quiet) return;
    EnterCriticalSection(&g_recLock);
    for (int i = 0; i < NTRACE; i++) g_slot[i].calls = g_slot[i].lines = g_slot[i].last = g_slot[i].nargs = 0;
    g_recAt = now, g_settled = 0, g_recording = 1;
    LeaveCriticalSection(&g_recLock);
}
static void recStop(void) {
    if (!g_recording) return;
    EnterCriticalSection(&g_recLock);
    g_recording = 0;
    for (int i = 0; i < NTRACE; i++)
        if (g_slot[i].calls)
            say("  SUM %s: %ld calls, +%.3f to +%.3f%s", kTrace[i].name, g_slot[i].calls, (g_slot[i].first - g_recAt) / 1000.0,
                (g_slot[i].end - g_recAt) / 1000.0, kTrace[i].isBool ? g_slot[i].last ? ", last YES" : ", last no" : "");
    LeaveCriticalSection(&g_recLock);
}
static void recInstall(void) {
    InitializeCriticalSection(&g_recLock);
    uint8_t* p = VirtualAlloc(NULL, NTRACE * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    int ok = 0;
    if (!p) return;
    for (int i = 0; i < NTRACE; i++, p += 32) {
        void *s = &g_slot[i], *to = (void*)&traced;
        g_slot[i].i = i;
        p[0] = 0x48, p[1] = 0xBA, memcpy(p + 2, &s, 8);            // mov rdx, slot
        p[10] = 0x48, p[11] = 0xB8, memcpy(p + 12, &to, 8);        // mov rax, traced
        p[20] = 0xFF, p[21] = 0xE0;                                // jmp rax
        uint8_t* t = g_base + kTrace[i].rva;
        if (readable(t, 16) && MH_CreateHook(t, p, (void**)&g_slot[i].orig) == MH_OK && MH_QueueEnableHook(t) == MH_OK) ok++;
    }
    say("recorder: %d of %d functions, %s", ok, (int)NTRACE, MH_StatusToString(MH_ApplyQueued()));
}

// ---- the camera wait ----
// While the camera hangs over Jason, a script calls this command every frame from the moment the camera may come down
// (its place among the game's commands and its use fit "allow player switch descent"). Without it the camera stays up.
// So to make the camera wait, the calls are kept from the game, from the very first one on, until the song is ready.
#define MAY_COME_DOWN 0x445CB70u
static volatile LONG g_watch;    // a switch with the switch song, past the change of character
static volatile LONG g_cue;      // the first call has come
static volatile LONG g_open;     // let the calls through
static volatile LONG g_kept, g_passed;
static Handler g_origDown;
static void hkDown(Ctx* c) {
    if (c->argc >= 0 && g_watch) {
        g_cue = 1;
        if (!g_open) { g_kept++; return; }
        g_passed++;
    }
    g_origDown(c);
}
static void gateReset(void) { g_watch = g_cue = g_open = g_kept = g_passed = 0; }

// ---- settings (AuraFarmVIng.ini) ----
static volatile int cVolume = 60, cFadeIn = 0, cFadeOut = 400, cStartAt = 0, cSwitch = 0, cLoop = 0;
static volatile int sDownbeat = 0, sAlways = 0;  // [switch_song]
static volatile double cDb = NAN;  // volume_db: against the game's radio. Not in the ini: volume, in percent of the file
static volatile int cLucia;  // [characters] lucia: everything for her too
static int ours(uint32_t who) { return who == JASON || (who == LUCIA && cLucia); }
static const char* name(uint32_t who) { return who == JASON ? "Jason" : who == LUCIA ? "Lucia" : "somebody else"; }
static int cTest;  // [test] test_mode: only the switch song, on every switch to Jason, until you switch away

// ---- what the game side asks of the audio thread ----
static HANDLE g_wake;                      // set when g_want changes
static volatile LONG g_havePose, g_haveSwitch;  // swag.mp3, aura.mp3 are loaded
static volatile LONG g_hear;                // the menu plays: 1 swag, 2 the switch song, 3 the switch song around its downbeat
#define HEAR_BEFORE 2000                    // ms
static volatile LONG g_want, g_pause;       // 0 nothing, 1 swag, 2 the switch song; hold while the game is paused
static volatile LONG g_lastTick;            // GetTickCount of the last look at the game

// ---- the switch song: one decoded buffer, played from its first sample to its last ----
typedef struct { ma_data_source_base base; float* pcm; ma_uint64 len, pos; volatile LONG64 seenPos; } Deck;
static Deck g_deck;
static ma_uint32 g_rate = 48000;
static int deckMs(void) { return (int)(g_deck.seenPos * 1000 / g_rate); }
static ma_result deckRead(ma_data_source* ds, void* out, ma_uint64 n, ma_uint64* got) {
    Deck* d = ds;
    InterlockedExchange64(&d->seenPos, (LONG64)d->pos);
    if (n > d->len - d->pos) n = d->len - d->pos;
    memcpy(out, d->pcm + d->pos * 2, (size_t)n * 8);
    d->pos += n;
    if (got) *got = n;
    return n ? MA_SUCCESS : MA_AT_END;
}
static ma_result deckSeek(ma_data_source* ds, ma_uint64 f) { Deck* d = ds; d->pos = f; return MA_SUCCESS; }
static ma_result deckFormat(ma_data_source* ds, ma_format* f, ma_uint32* c, ma_uint32* sr, ma_channel* m, size_t cap) {
    (void)ds;
    if (f) *f = ma_format_f32;
    if (c) *c = 2;
    if (sr) *sr = g_rate;
    if (m) ma_channel_map_init_standard(ma_standard_channel_map_default, m, cap, 2);
    return MA_SUCCESS;
}
static ma_data_source_vtable kDeck = {deckRead, deckSeek, deckFormat, NULL, NULL, NULL, 0};

static const wchar_t* near_(const wchar_t* name);

// ---- the game side: decides when he is posing ----
enum { OFF, POSE, ARRIVAL, DROP };
static const char* const kMode[] = {"off", "pose", "arrival", "switch song"};
static int g_mode;

static void setMode(int m, const char* why, uint32_t type) {
    if (m == g_mode) return;
    if (m == OFF) say("STOP  (%s)", why);
    else say("PLAY  %s (%s) scenario=%08X", kMode[m], why, type);
    g_mode = m;
    InterlockedExchange(&g_want, m == DROP ? 2 : m != OFF);
    SetEvent(g_wake);
}

// Which song this switch gets: always the switch song, or by chance, but never the same one more than twice in a row.
static int pickDrop(void) {
    static uint32_t x;
    static int last = -1, run;
    if (g_haveSwitch && cTest) return 1;
    if (!g_haveSwitch) return 0;
    if (sAlways) return 1;
    if (!x) { LARGE_INTEGER q; QueryPerformanceCounter(&q); x = (uint32_t)q.QuadPart ^ GetTickCount() * 2654435761u; if (!x) x = 1; }
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    int drop = (int)(x % 100) < 50;
    if (drop == last && run >= 2) drop = !drop;
    run = drop == last ? run + 1 : 1, last = drop;
    return drop;
}
static void camAt(float c[3]) { call(CAM_AT, 0, NULL); memcpy(c, R, 12); }

// A switch to Jason that gets the switch song. The song starts from its first sample at the first "may come down", which
// is kept from the game until only as much of the intro is left as coming down takes: then the camera lands on the
// downbeat. Now and then the game gets stuck and gives up after 30 s; that switch always ends 34.8 s after it began.
#define STUCK_MS 34820
#define TOGETHER_MS 3000  // a switch without the camera going up: about 0.9 s; the others take 7.5 s or more
static int g_lead = 1190;   // ms from letting the camera go to the end of the switch: corrected after every switch
static int target(void) { return sDownbeat; }  // where the song has to be when the switch ends
static void saveLead(void) { wchar_t t[16]; _snwprintf(t, 16, L"%d", g_lead); WritePrivateProfileStringW(L"learned", L"landing_ms", t, near_(L"AuraFarmVIng.ini")); }
static struct { ULONGLONG at, stillAt, letGo, dropAt, playAt, cueAt; float base, last, top; int line, gaveUp, cueSaid, skip; } W;

// The game poses a character in two ways: the scenario state (resting, after a load or a death), or a scripted stance
// with the scripted camera on (seen right after a switch).
typedef struct { int ok, scenario, stance, still, stopped, walk, car, vis, moving; float speed; } Look;
static Look look(void) {
    Look l = {0};
    uint64_t e[2];
    e[0] = call(PED_ID, 0, NULL), e[1] = R[1];
    if (!(e[0] || e[1]) || !pedFlag(EXISTS, e, 0) || pedFlag(DEAD, e, 0)) return l;
    l.ok = 1;
    l.scenario = pedFlag(SCN_ACTIVE, e, 1) && !pedFlag(SCN_EXIT, e, 1);
    l.still = pedFlag(STILL, e, 0), l.stopped = pedFlag(STOPPED, e, 0), l.walk = pedFlag(WALKING, e, 0);
    l.car = pedFlag(IN_CAR, e, 3), l.vis = pedFlag(VISIBLE, e, 0);
    const uint32_t f = (uint32_t)ped(SPEED, e, 0);
    memcpy(&l.speed, &f, 4);
    l.moving = l.walk || (!l.still && !l.stopped) || l.speed > 0.4f;
    const uint64_t t[3] = {e[0], e[1], 164};
    l.stance = !l.scenario && !l.moving && !l.car && !flag(GAMECAM) && (call(TASK_ON, 3, t) & 0xFF);
    return l;
}
static void sayLook(const char* when, const Look* l) {
    say("%s: scenario=%d stance=%d still=%d stopped=%d walk=%d speed=%.2f car=%d visible=%d gamecam=%d", when, l->scenario, l->stance, l->still, l->stopped, l->walk, l->speed, l->car, l->vis, flag(GAMECAM));
}

#include "restcam.h"
#include "radio.h"
#include "idle.h"

// He already holds his pose while the camera is still up, so whether the song belongs here is known before it starts.
static int posesNow(void) { const Look l = look(); return l.ok && !l.car && !l.moving && (l.scenario || l.stance); }

static void dropSwitch(ULONGLONG now, ULONGLONG swAt, uint32_t who, int changed) {
    float c[3];
    camAt(c);
    const float h = c[2];
    const int t = (int)(now - swAt);
    const double sec = t / 1000.0;
    if (W.at != swAt) memset(&W, 0, sizeof W), W.at = swAt, W.base = W.last = h, W.stillAt = now;
    if (h > W.last + 0.05f || h < W.last - 0.05f) W.stillAt = now;
    if (now - W.stillAt >= 250 && h > W.base + 60 && !W.top) W.top = h, say("switch +%.2f s: the camera hangs at %.1f", sec, h);
    if (W.top && h > W.top) W.top = h;
    W.last = h;
    const int pos = g_mode == DROP ? deckMs() : -1;
    if (!W.dropAt && W.top && W.top - h > 0.3f) W.dropAt = now, say("switch +%.2f s: the camera comes down, song at %d ms%s", sec, pos, g_cue && !g_open ? " (THOUGH IT WAS KEPT UP)" : "");
    if (now / 1000 != (ULONGLONG)W.line) W.line = (int)(now / 1000), say("switch +%.2f s: camera height %.1f, song at %d ms%s", sec, h, pos, g_cue && !g_open ? ", kept up" : "");
    if (!changed) return;
    if (!g_watch) g_open = 0, g_watch = 1;
    if (g_cue && !W.cueSaid) {
        const Look l = look();
        W.cueSaid = 1, W.cueAt = now, say("switch +%.2f s: loaded, the camera may come down", sec);
        say("the player is %s now", name(who));
        sayLook("before the intro", &l);
        if (l.car && !cTest) W.skip = 1, g_open = 1, say("he is in a vehicle: no switch song, no waiting");
        else {
            uint64_t e[2];
            e[0] = call(PED_ID, 0, NULL), e[1] = R[1];
            if (radioOn(now, e)) W.skip = 1, g_open = 1, say("a radio is playing: no switch song, no waiting");
        }
    }
    if (W.skip) return;
    if (g_mode != DROP) {
        const int due = g_cue && !W.gaveUp, late = !due && t >= STUCK_MS - target();
        if ((due || late) && !cTest && !posesNow()) {
            if (due && now - W.cueAt < 300) return;  // a moment for the pose to begin
            W.skip = 1, g_open = 1, say("switch +%.2f s: he isn't posing: no switch song, no waiting", sec);
            return;
        }
        if (due) setMode(DROP, "from the beginning", 0);
        else if (t >= STUCK_MS - target()) setMode(DROP, "from the beginning; the game was stuck and is about to give up", 0);
        if (g_mode == DROP) W.playAt = now;
        return;
    }
    if (!W.letGo && (pos >= target() - g_lead || now - W.playAt > 6000 || W.dropAt))
        W.letGo = now, g_open = 1, say("switch +%.2f s: letting the camera go, song at %d ms (%ld calls kept)", sec, pos, g_kept);
    if (!W.dropAt && !W.gaveUp && t < STUCK_MS - target() - 1000 && pos > target() + 1500) {
        W.gaveUp = 1;
        setMode(OFF, "the game is stuck loading; starting over just before it gives up", 0);
    }
}
static void dropEnd(ULONGLONG now, ULONGLONG swAt) {
    if (W.at != swAt) W.skip = 0;
    if (!W.skip && g_mode != DROP && !cTest && !posesNow()) W.skip = 1, say("he isn't posing: no switch song");
    if (W.skip) { gateReset(); return; }
    if (g_mode != DROP) setMode(DROP, "from the beginning; the switch was over before the intro could start", 0);
    else say("switch over after %.2f s: the downbeat was %+d ms from it (minus = still to come)", (now - swAt) / 1000.0, deckMs() - target());
    if (W.letGo) {
        const int lead = (int)(now - W.letGo);
        say("from letting go to the end: %d ms (expected %d); calls kept %ld, passed %ld", lead, g_lead, g_kept, g_passed);
        if (g_kept && !W.gaveUp && lead > 900 && lead < 1700) g_lead += (lead - g_lead) / 2, saveLead();
    }
    gateReset();
}

static void sample(void) {
    static int drop;             // this switch gets the switch song
    static ULONGLONG dropAt, swAt;
    static int posedSeen, lostRuns, checkSaid, mute;
    static ULONGLONG last, armedAt;
    static int poseRuns, wasSwitch, maybeSaid;
    static uint32_t from;  // who the player was before the switch
    static int fresh = 1;  // just loaded in, or back from the dead: the player has not taken over yet
    static ULONGLONG playedSince, bustedAt;  // bustedAt: when he was last seen being arrested
    static int wasBlack, wasBust;
    const ULONGLONG now = GetTickCount64();
    InterlockedExchange(&g_lastTick, (LONG)GetTickCount());
    if (now - last < 50 && !wasSwitch) return;  // every frame during a switch: the downbeat has to land
    last = now;
    InterlockedExchange(&g_pause, g_base[USER_PAUSE] || g_base[MENU_PAUSE]);

    const int load = flag(LOADING), sw = flag(SWITCHING), black = flag(FADED_OUT);
    const uint64_t idx = (uint32_t)call(PLAYER, 0, NULL);
    const uint32_t who = (uint32_t)call(CHARACTER, 1, &idx);
    restWatch(now, who, load || sw || black);
    idleCam(now, load || sw || black);
    if (sw && !wasSwitch) {
        from = who, swAt = now, gateReset();
        const uint32_t to = who == JASON ? LUCIA : JASON;
        if (ours(to) && cTrace) recStart(now);
        drop = ours(to) && pickDrop();
        if (ours(to)) say("switch to %s: this one gets %s", name(to), drop ? "the switch song" : cTest ? "nothing (test mode, but the switch song isn't loaded)" : "swag, if posing");
    }
    if (!sw && wasSwitch) armedAt = ours(who) && from != who && !drop ? now : 0;
    if (!sw && wasSwitch) mute = 0, g_arrived = who != from ? now : 0;
    if (!sw && wasSwitch && ours(who) && from != who && now - swAt < TOGETHER_MS) {
        mute = 1, drop = 0, armedAt = 0, gateReset();
        say("switch over after %.2f s: they are together, so no music", (now - swAt) / 1000.0);
    }
    wasSwitch = sw;
    if (!sw && cTrace) recStop();
    if (load || black) armedAt = 0;
    if (load) fresh = 1, playedSince = 0, bustedAt = 0;
    // Busted: only once the screen has gone black and come back, so not during the arrest
    if (wasBlack && !black && bustedAt) {
        if (now - bustedAt < 90000) fresh = 1, playedSince = 0, say("back after being busted, %.1f s after the arrest", (now - bustedAt) / 1000.0);
        bustedAt = 0;
    }
    wasBlack = black;
    if (drop && load) drop = 0;
    if (drop && sw) return dropSwitch(now, swAt, who, who != from);
    if (drop && (who == from || !ours(who))) drop = 0;
    if (!drop && g_watch) gateReset();  // called off
    if (!ours(who) || load || sw || black) {
        poseRuns = maybeSaid = 0;
        return setMode(OFF, sw ? "switching" : load ? "loading" : black ? "black screen" : "not Jason, and Lucia is off", 0);
    }
    uint64_t e[2];
    e[0] = call(PED_ID, 0, NULL), e[1] = R[1];
    if (!(e[0] || e[1]) || !pedFlag(EXISTS, e, 0) || pedFlag(DEAD, e, 0)) {
        poseRuns = 0, armedAt = 0, fresh = 1, playedSince = 0;
        drop = 0;
        return setMode(OFF, "dead or gone", 0);
    }
    const int arrest = pedFlag(ARRESTED, e, 0), cuffed = pedFlag(CUFFED, e, 0), bust = arrest || cuffed;
    if (bust && !wasBust) fresh = 0;
    if (bust != wasBust) wasBust = bust, say("arrest: being arrested=%d cuffed=%d", arrest, cuffed);
    if (bust) bustedAt = now;
    const int posing = pedFlag(SCN_ACTIVE, e, 1) && !pedFlag(SCN_EXIT, e, 1);
    const int seen = pedFlag(VISIBLE, e, 0) && pedFlag(ONSCREEN, e, 0);
    float speed;
    const uint32_t f = (uint32_t)ped(SPEED, e, 0);
    memcpy(&speed, &f, 4);
    const int still = pedFlag(STILL, e, 0), stopped = pedFlag(STOPPED, e, 0);

    const int radio = radioOn(now, e);
    if (mute) {  // switched while together: silent until he has left that pose
        const Look l = look();
        if (l.moving || (!l.scenario && !l.stance && now - swAt > TOGETHER_MS + 1500)) mute = 0;
        else return setMode(OFF, "they are together", 0);
    }
    if (drop) {  // this look is the first after the switch
        drop = 0, dropAt = now, posedSeen = lostRuns = checkSaid = 0;
        dropEnd(now, swAt);
        if (W.skip) armedAt = now;  // a pose that only begins at the landing gets the pose song
    }
    if (radio) {
        poseRuns = 0, armedAt = 0;
        return setMode(OFF, "a radio is playing", 0);
    }
    if (g_mode == DROP) {
        // The same rule as swag: only while he is posing. The pose may come a moment after the landing.
        const Look l = look();
        if (!checkSaid || (checkSaid == 1 && now - dropAt >= 400)) checkSaid++, sayLook(checkSaid == 1 ? "at the landing" : "0.4 s later", &l);
        if (cTest) return;  // the whole song
        const int posed = l.scenario || l.stance;
        posedSeen |= posed;
        lostRuns = posed ? 0 : lostRuns + 1;
        if (l.moving || l.car) setMode(OFF, posedSeen ? "he moved" : "he arrived on the move", 0);
        else if (posedSeen ? lostRuns >= 2 : now - dropAt > 300) setMode(OFF, posedSeen ? "the pose ended" : "he isn't posing", 0);
        return;
    }
    if (cTest) return;  // no swag while testing
    // Two looks in a row, so a pose cut short at once makes no blip. Turning the camera off him doesn't stop it.
    poseRuns = posing && (seen || g_mode == POSE) ? poseRuns + 1 : 0;
    if (poseRuns >= 2) {
        armedAt = 0;
        if (g_mode != POSE) setMode(POSE, "he is posing and on screen", (uint32_t)ped(SCN_TYPE, e, 0));
        return;
    }
    if (g_mode == POSE) return setMode(OFF, "the pose ended", 0);
    static int byStance;
    const Look l = look();
    if (g_mode == ARRIVAL) {
        if (l.moving || l.car) setMode(OFF, "he moved", 0);
        else if (byStance && !l.stance) setMode(OFF, "the pose ended", 0);
        return;
    }
    // Just switched to him and this switch is swag's: a scripted stance is a pose too.
    if (armedAt) {
        if (l.moving || l.car || now - armedAt > 1500) armedAt = 0;
        else if (seen && (l.stance || (cSwitch && still && stopped))) armedAt = 0, byStance = l.stance, setMode(ARRIVAL, l.stance ? "switched to him, posing" : "switched to him, standing still", 0);
        return;
    }
    // Loaded in, or back after a death or an arrest: that can be a scripted stance too. The game first shows the place from afar; the
    // song waits until the camera is at him. It is over once the player has had the normal camera for a while.
    if (fresh) {
        static int runs;
        if (!flag(GAMECAM)) playedSince = 0;
        else if (!playedSince) playedSince = now;
        else if (now - playedSince > 2000) fresh = 0;
        float c[3], p[3];
        const uint64_t x[3] = {e[0], e[1], 0};
        camAt(c), call(PED_AT, 3, x), memcpy(p, R, 12);
        const double dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2], away = sqrt(dx * dx + dy * dy + dz * dz);
        runs = l.stance && seen && away < 25 ? runs + 1 : 0;
        if (runs >= 2) {
            runs = fresh = 0, byStance = 1;
            say("he is in a scripted pose, the camera is %.1f m away", away);
            return setMode(ARRIVAL, "back in the game, posing", 0);
        }
        if (l.stance && !maybeSaid) maybeSaid = 1, say("back in the game: a scripted pose, but the camera is %.1f m away%s", away, seen ? "" : " and not on him");
        if (l.stance) return;
    }
    const int maybe = l.stance && seen;
    if (maybe && !maybeSaid) say("note: scripted stance outside a switch (not played)");
    maybeSaid = maybe;
}

static int tick(void) {  // 1: this was a new frame
    static uint32_t last = 0xFFFFFFFF;
    static int first = 1;
    const uint32_t f = (uint32_t)call(FRAME, 0, NULL);
    if (f == last) return 0;
    last = f;
    g_tick++;
    if (first) first = 0, say("first tick: reading the game works");
    sample();
    return 1;
}

static void gateReset(void);
static void guarded(void) {
    __try {
        g_ourThread = GetCurrentThreadId();
        tick();
        g_ourThread = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_off = 1, g_ourThread = 0, g_recording = 0;
        InterlockedExchange(&g_want, 0);
        gateReset();
        say("STOPPED: %s faulted (%08lX). Nothing more is read this session.", g_calling, (unsigned long)GetExceptionCode());
    }
}

// The game's scripts call this many times a frame, so it runs on a script thread, where these functions are safe.
// argc below 0 is the game asking for the function's id, not a script's call.
static void hkPed(Ctx* c) {
    if (c->argc >= 0 && !g_off && InterlockedCompareExchange(&g_busy, 1, 0) == 0) {
        guarded();
        InterlockedExchange(&g_busy, 0);
    }
    g_origPed(c);
}

static int readable(const uint8_t* p, size_t n) {
    MEMORY_BASIC_INFORMATION m;
    return VirtualQuery(p, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
           p + n <= (uint8_t*)m.BaseAddress + m.RegionSize;
}
static int isGame(uint8_t* b) {
    if (!readable(b, 0x1000) || *(uint16_t*)b != 0x5A4D) return 0;
    const uint32_t at = *(uint32_t*)(b + 0x3C);
    if (at < 0x40 || at > 0xF00) return 0;
    return *(uint32_t*)(b + at) == 0x4550 && *(uint32_t*)(b + at + 8) == BUILD_STAMP && *(uint32_t*)(b + at + 0x50) >= MIN_IMAGE;
}
static uint8_t* findGame(void) {
    MEMORY_BASIC_INFORMATION m;
    for (uint8_t* p = (uint8_t*)0x10000; (uintptr_t)p < 0x7FFF00000000ull && VirtualQuery(p, &m, sizeof m); p = (uint8_t*)m.BaseAddress + m.RegionSize)
        if (m.State == MEM_COMMIT && m.Type == MEM_IMAGE && m.BaseAddress == m.AllocationBase && isGame(m.BaseAddress)) return m.BaseAddress;
    return NULL;
}


// ---- the audio side: its own thread, so the game never waits for it ----
static wchar_t g_dir[MAX_PATH + 1];
static size_t g_dirLen;
static const wchar_t* near_(const wchar_t* name) {  // good until eight more were asked for; from any thread
    static wchar_t path[8][MAX_PATH + 80];
    static volatile LONG turn;
    wchar_t* p = path[InterlockedIncrement(&turn) & 7];
    memcpy(p, g_dir, g_dirLen * sizeof *p), wcscpy(p + g_dirLen, name);
    return p;
}

static ma_engine g_engine;
#include "loud.h"
static Loud g_loud[3];  // 1 swag, 2 the switch song
static void measure(Loud* l, const wchar_t* file, const float* pcm, ma_uint64 frames) {
    static Meter m;
    static float part[8192];
    meterInit(&m, g_rate);
    if (pcm) meterPush(&m, pcm, frames);
    else {
        const ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, g_rate);
        static ma_decoder d;
        if (ma_decoder_init_file_w(near_(file), &c, &d) == MA_SUCCESS) {
            for (ma_uint64 got = 1; got;) got = 0, ma_decoder_read_pcm_frames(&d, part, 4096, &got), meterPush(&m, part, got);
            ma_decoder_uninit(&d);
        }
    }
    l->lufs = meterLufs(&m), l->peak = m.peak;
    say("loudness: %ls is %.1f LUFS%s", file, l->lufs, l->lufs <= -70 ? ": silent or too short to measure, played as it is" : "");
}
static void setVolumes(ma_sound* songs, const int* have) {
    static float at[3] = {-1, -1, -1};
    for (int i = 1; i < 3; i++) {
        const double db = cDb;
        const float g = db != db ? cVolume / 100.0f : gainFor(&g_loud[i], db);
        if (!have[i] || g == at[i]) continue;
        at[i] = g, ma_sound_set_volume(&songs[i], g);
        say("volume: %s played at %+.1f dB (volume_db %+.1f)%s", i == 1 ? "swag" : "aura", 20 * log10(g + 1e-9), db, db == db && heldBack(&g_loud[i], db) ? ", as loud as it goes without clipping" : "");
    }
}
// Decoded whole, so a start from the middle of an MP3 is instant and exact.
static int loadSong(ma_sound* s, const wchar_t* name, int fromMs, ma_uint64* from) {
    static const wchar_t* const ext[] = {L".wav", L".flac", L".mp3"};
    wchar_t file[64];
    for (int i = 0; i < 3; i++) {
        wcscpy(file, name), wcscat(file, ext[i]);
        const wchar_t* p = near_(file);
        if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        const ma_result r = ma_sound_init_from_file_w(&g_engine, p, MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH, NULL, NULL, s);
        if (r != MA_SUCCESS) return say("NO SOUND: %ls can't be read as audio (%s)", file, ma_result_description(r)), 0;
        ma_uint32 rate = 48000;
        ma_uint64 len = 0;
        ma_sound_get_data_format(s, NULL, NULL, &rate, NULL, 0);
        ma_sound_get_length_in_pcm_frames(s, &len);
        *from = (ma_uint64)fromMs * rate / 1000;
        if (*from >= len) *from = 0, say("%ls is shorter than its start time: starting at 0", file);
        measure(&g_loud[1], file, NULL, 0);
        say("song: %ls, %.1f s long, starts at %.3f s", file, (double)len / rate, (double)*from / rate);
        return 1;
    }
    return say("no %ls.wav / .flac / .mp3 beside the DLL", name), 0;
}

static int loadDeck(ma_sound* s) {
    static const wchar_t* const files[] = {L"aura.wav", L"aura.flac", L"aura.mp3"};
    for (int i = 0; i < 3; i++) {
        const wchar_t* p = near_(files[i]);
        if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        const ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, g_rate);
        static ma_decoder d;
        ma_result r = ma_decoder_init_file_w(p, &c, &d);
        if (r != MA_SUCCESS) return say("NO SOUND: %ls can't be read as audio (%s)", files[i], ma_result_description(r)), 0;
        size_t cap = 0;
        for (ma_uint64 got = 1; got;) {
            if (g_deck.len + 65536 > cap) {
                cap = cap ? cap * 2 : (size_t)g_rate * 200;
                float* q = realloc(g_deck.pcm, cap * 8);
                if (!q) return ma_decoder_uninit(&d), say("NO SOUND: no memory for %ls", files[i]), 0;
                g_deck.pcm = q;
            }
            got = 0;
            ma_decoder_read_pcm_frames(&d, g_deck.pcm + g_deck.len * 2, 65536, &got);
            g_deck.len += got;
        }
        ma_decoder_uninit(&d);
        if (g_deck.len < g_rate) return say("NO SOUND: %ls is empty or under a second", files[i]), 0;
        ma_data_source_config dc = ma_data_source_config_init();
        dc.vtable = &kDeck;
        ma_data_source_init(&dc, &g_deck.base);
        r = ma_sound_init_from_data_source(&g_engine, &g_deck, MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH, NULL, s);
        if (r != MA_SUCCESS) return say("NO SOUND: %s", ma_result_description(r)), 0;
        measure(&g_loud[2], files[i], g_deck.pcm, g_deck.len);
        return say("song: %ls, %.1f s long, downbeat at %.3f s", files[i], (double)g_deck.len / g_rate, sDownbeat / 1000.0), 1;
    }
    return say("no aura.wav / .flac / .mp3 beside the DLL"), 0;
}

static DWORD WINAPI audioThread(void* x) {
    (void)x;
    static ma_sound songs[3];
    ma_uint64 from[3] = {0};
    int have[3] = {0};
    const ma_result r = ma_engine_init(NULL, &g_engine);
    if (r != MA_SUCCESS) return say("NO SOUND: the audio device didn't open (%s)", ma_result_description(r)), 0;
    say("audio: %s, %u Hz", ma_get_backend_name(ma_engine_get_device(&g_engine)->pContext->backend), ma_engine_get_sample_rate(&g_engine));
    g_rate = ma_engine_get_sample_rate(&g_engine);
    have[1] = loadSong(&songs[1], L"swag", cStartAt, &from[1]);
    have[2] = loadDeck(&songs[2]);
    InterlockedExchange(&g_havePose, have[1]);
    InterlockedExchange(&g_haveSwitch, have[2]);
    enum { IDLE, ON, HELD, FADING } st = IDLE;
    int now = 0, for_ = 0, loop = -1;  // the song in the deck, and for whom: 0 the game, or what the menu asked for
    ULONGLONG fadeEnd = 0;
    for (;; WaitForSingleObject(g_wake, 10)) {
        // No look at the game for half a second: it is frozen, loading hard or paused
        const int away = (LONG)GetTickCount() - g_lastTick > (g_want == 2 ? 3000 : 500);
        int want = g_off ? 0 : g_want;
        if (!have[want]) want = 0;
        // The menu's request comes before the pose song, but never before a switch
        int ask = want == 2 ? 0 : g_hear;
        if (ask == want || !have[ask > 2 ? 2 : ask]) ask = 0;
        if (ask) want = ask > 2 ? 2 : ask;
        const int hold = !ask && (g_pause || away), other = want != now || ask != for_;
        setVolumes(songs, have);
        if (have[1] && loop != cLoop) {
            loop = cLoop, ma_sound_set_looping(&songs[1], loop);
            // Turned on while he still poses and the song is over: start it again
            if (loop && st == ON && now == 1 && ma_sound_at_end(&songs[1])) ma_sound_seek_to_pcm_frame(&songs[1], from[1]), ma_sound_start(&songs[1]);
        }
        if (st == ON && other) {
            ma_sound_set_fade_in_milliseconds(&songs[now], -1, 0, cFadeOut);
            fadeEnd = GetTickCount64() + cFadeOut + 20, st = FADING;
        } else if (st == ON && hold) {
            ma_sound_stop(&songs[now]), st = HELD;
        } else if (st == HELD && other) {
            st = IDLE;
        } else if (st == HELD && !hold) {
            if (!ma_sound_at_end(&songs[now])) ma_sound_start(&songs[now]);  // a song that is over stays over
            st = ON;
        }
        if (st == FADING && (GetTickCount64() >= fadeEnd || want)) ma_sound_stop(&songs[now]), st = IDLE;
        if (st == IDLE && want && !hold) {
            now = want, for_ = ask;
            const int skip = ask == 3 && sDownbeat > HEAR_BEFORE ? sDownbeat - HEAR_BEFORE : 0;
            if (now == 2) g_deck.pos = (ma_uint64)skip * g_rate / 1000 < g_deck.len ? (ma_uint64)skip * g_rate / 1000 : 0, g_deck.seenPos = (LONG64)g_deck.pos;
            else ma_sound_seek_to_pcm_frame(&songs[now], from[now]);
            ma_sound_set_fade_in_milliseconds(&songs[now], now == 1 ? 0 : 1, 1, now == 1 ? cFadeIn : 0);
            const ma_result q = ma_sound_start(&songs[now]);
            if (q != MA_SUCCESS) say("the song didn't start (%s)", ma_result_description(q));
            st = ON;
        }
    }
}

static int setting(const wchar_t* section, const wchar_t* key, int def, int lo, int hi) {
    wchar_t t[32];
    GetPrivateProfileStringW(section, key, L"", t, 32, near_(L"AuraFarmVIng.ini"));
    const int v = *t ? _wtoi(t) : def;
    return v < lo ? lo : v > hi ? hi : v;
}

static double settingDb(const wchar_t* section) {
    wchar_t t[32], *end;
    GetPrivateProfileStringW(section, L"volume_db", L"", t, 32, near_(L"AuraFarmVIng.ini"));
    const double v = wcstod(t, &end);
    return end == t ? NAN : v < -30 ? -30 : v > 20 ? 20 : v;
}

static double settingNum(const wchar_t* section, const wchar_t* key, double def, double lo, double hi) {
    wchar_t t[32], *end;
    GetPrivateProfileStringW(section, key, L"", t, 32, near_(L"AuraFarmVIng.ini"));
    const double v = wcstod(t, &end);
    return end == t ? def : v < lo ? lo : v > hi ? hi : v;
}

static void readSettings(void) {
    cVolume = setting(L"song", L"volume", 60, 0, 100), cFadeIn = setting(L"song", L"fade_in_ms", 0, 0, 10000);
    cFadeOut = setting(L"song", L"fade_out_ms", 400, 0, 10000), cStartAt = setting(L"song", L"start_at_ms", 0, 0, 3600000);
    cLoop = setting(L"song", L"repeat", 0, 0, 1), cSwitch = setting(L"song", L"play_after_switch", 0, 0, 1);
    cDb = settingDb(L"song");
    sDownbeat = setting(L"switch_song", L"downbeat_at_ms", 0, 0, 3600000);
    sAlways = setting(L"switch_song", L"always", 0, 0, 1);
    cLucia = setting(L"characters", L"lucia", 0, 0, 1);
    cRest = setting(L"rest_camera", L"enabled", 1, 0, 1), cRestWho = setting(L"rest_camera", L"lucia_too", 0, 0, 1);
    cRestDelay = setting(L"rest_camera", L"delay_ms", 0, 0, 600000), cRestBack = setting(L"rest_camera", L"back_after_s", 10, 0, 3600);
    cSwCam = setting(L"switch_camera", L"enabled", 1, 0, 1), cSwCamDelay = setting(L"switch_camera", L"delay_ms", 5000, 0, 600000);
    cSwCamBack = setting(L"switch_camera", L"back_after_s", 10, 0, 3600);
    cSilent = setting(L"radio", L"stay_silent", 1, 0, 1), cCarNear = settingNum(L"radio", L"car_distance_m", 2, 0, 100);
    cWorldNear = settingNum(L"radio", L"world_distance_m", 5, 0, 100);
    cTest = setting(L"test", L"test_mode", 0, 0, 1);
}

#define VERSION "1.0"
#define VERSION_W L"1.0"
#include "menu.h"

static DWORD WINAPI start(void* self) {
    DWORD n = GetModuleFileNameW((HMODULE)self, g_dir, MAX_PATH);
    while (n && g_dir[n - 1] != L'\\' && g_dir[n - 1] != L'/') n--;
    g_dirLen = n;
    g_start = GetTickCount64();
    g_log = CreateFileW(near_(L"AuraFarmVIng.log"), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    say("Aura FarmVIng " VERSION);
    // The settings of the mod under its earlier names
    static const wchar_t* const old[] = {L"Aurafarm.ini", L"JasonAurafarming.ini"};
    for (int i = 0; i < 2 && GetFileAttributesW(near_(L"AuraFarmVIng.ini")) == INVALID_FILE_ATTRIBUTES; i++)
        if (CopyFileW(near_(old[i]), near_(L"AuraFarmVIng.ini"), TRUE)) say("settings taken over from %ls", old[i]);
    readSettings();
    g_lead = setting(L"learned", L"landing_ms", 1190, 900, 1700);
    cTrace = setting(L"trace", L"trace", 0, 0, 1);
    cMenu = setting(L"menu", L"enabled", 1, 0, 1), cMenuPad = setting(L"menu", L"pad_shortcut", 1, 0, 1), cMenuKey = menuKeySetting();
    if (cTest) say("TEST MODE: only the switch song, on every switch");
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    uint8_t* seen = NULL;
    for (int i = 0; i < 1200; i++, Sleep(250)) {  // five minutes
        uint8_t* b = findGame();
        if (b && b == seen) break;
        seen = b;
        if (b) Sleep(2000);  // the runner puts its own hooks in first
    }
    if (GetModuleHandleW(L"Aurafarm.dll") || GetModuleHandleW(L"JasonAurafarming.dll"))
        return say("NOT STARTED: Aurafarm.dll or JasonAurafarming.dll, this mod under an earlier name, is still in the mods folder. Delete it."), 0;
    if (!seen) return say("NOT STARTED: the game wasn't found, or it isn't build 1.0.2.1"), 0;
    g_base = seen;
    say("game image at %p", (void*)g_base);
    uint8_t* target = g_base + N[PED_ID].rva;
    // The middle of the function has to be the one we know. Its first bytes may already be another mod's jump.
    static const uint8_t mid[] = {0x48, 0x8D, 0x5C, 0x24, 0x20, 0x48, 0x89, 0xD9, 0xE8};
    if (!readable(target, 0x59) || memcmp(target + 0x1F, mid, sizeof mid) || memcmp(target + 0x4C, &N[PED_ID].id, 8))
        return say("NOT STARTED: PLAYER_PED_ID isn't where it should be"), 0;
    for (int i = 0; i < COUNT; i++) {
        if (!readable(g_base + N[i].rva, 16)) return say("NOT STARTED: %s can't be read", N[i].name), 0;
        int ok = 0;
        for (int k = 0; k < 0x400 && !ok && readable(g_base + N[i].rva + k, 8); k++) ok = !memcmp(g_base + N[i].rva + k, &N[i].id, 8);
        if (!ok) say("note: %s: its id wasn't seen near its address", N[i].name);
    }
    MH_STATUS st = MH_Initialize();
    if (cTrace && st == MH_OK) recInstall();
    if (st == MH_OK) {
        void* down = g_base + MAY_COME_DOWN;
        MH_STATUS a = MH_CreateHook(down, (void*)&hkDown, (void**)&g_origDown);
        if (a == MH_OK) a = MH_EnableHook(down);
        say("camera wait: %s", MH_StatusToString(a));
        idleInstall();
        worldInstall();
    }
    if (st == MH_OK || st == MH_ERROR_ALREADY_INITIALIZED) st = MH_CreateHook(target, (void*)&hkPed, (void**)&g_origPed);
    if (st == MH_OK) st = MH_EnableHook(target);
    say(st == MH_OK ? "hook is in: waiting for the game's scripts" : "NOT STARTED: the hook failed (%s)", MH_StatusToString(st));
    if (st != MH_OK) return 0;
    HANDLE t = CreateThread(NULL, 0, audioThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    if (cMenu && (t = CreateThread(NULL, 0, menuThread, self, 0, NULL))) CloseHandle(t);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, void* r) {
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        HMODULE pin;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)self, &pin);
        DisableThreadLibraryCalls(self);
        HANDLE t = CreateThread(NULL, 0, start, self, 0, NULL);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
