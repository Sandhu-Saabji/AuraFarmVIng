// ---- every other radio in the world ([radio] stay_silent) ----
// Each of the game's stations keeps a list of the radios that play it: cars, shops, homes, gyms. The game asks each of
// them for its place to find the nearest one (00219D90), and so does this, under the same lock. Club music isn't a
// station; it is noticed in the sound itself: a stream carries a number, and only music that others can follow has one.
// The stations and the streams' numbers were found by GTA VI Spotify Radio by c4k3ss (MIT). Only the lock is written to.
#define WAVE_PLAYER    0x065F4E20u  // its functions; the first one decodes the next bit of sound
#define WAVE_DECODE    0x00034EB0u
#define LIST_LEAVE     0x00323580u  // (lock): done reading the list
enum { W_NUMBER = 0x34, S_NUMBER = 0x8, S_LOCK = 0x338, S_RADIOS = 0x354, S_LIST = 0x358, R_LIST = 0x40, R_COUNT = 0x840, STATIONS = 256,
       E_KIND = 0x388, E_PLACE = 0x40 / 8, KIND_CAR = 2 };
static volatile double cWorldNear = 5;       // metres
static volatile LONG g_decoded[0x10000];      // GetTickCount of the last sound of each number
typedef uint64_t (*Decode)(uint8_t*);
static Decode g_origDecode;
static volatile LONG g_worldBad;
static uint64_t hkDecode(uint8_t* w) {
    const uint16_t n = *(const volatile uint16_t*)(w + W_NUMBER);
    const uint64_t r = g_origDecode(w);
    if (n != 0xFFFF && (r & 0xFF)) g_decoded[n] = (LONG)GetTickCount() | 1;
    return r;
}
#define ROOM_REACH 25  // metres: a radio this far away still counts when it is in the same room
typedef struct { float at[3], away; int station; } Spot;
typedef struct { float car, other; int radios, spots; Spot spot[48]; uint8_t known[0x10000 / 8]; } World;
__attribute__((noinline)) static void placeRaw(uint8_t* radio, float* out) {
    __attribute__((aligned(32))) float at[8] = {0};
    ((void (*)(uint8_t*, float*))(*(void***)radio)[E_PLACE])(radio, at);
    memcpy(out, at, 12);
}
static void (*volatile p_place)(uint8_t*, float*) = placeRaw;
static void leaveRaw(uint8_t* lock) { ((void (*)(uint8_t*))(g_base + LIST_LEAVE))(lock); }
static void (*volatile p_leave)(uint8_t*) = leaveRaw;
__attribute__((noinline)) static void listRaw(World* w, int i, uint8_t* s, const float me[3]) {
    const uint32_t n = *(volatile uint32_t*)(s + S_RADIOS);
    uint8_t* list = q8(s + S_LIST);
    for (uint32_t k = 0; k < n && k < 512; k++) {
        uint8_t* e = q8(list + 8 * k);
        if (!e || *(volatile uint32_t*)(e + E_STATE) != 2) continue;
        float at[3];
        p_place(e, at);
        const double x = at[0] - me[0], y = at[1] - me[1], z = at[2] - me[2], d = sqrt(x * x + y * y + z * z);
        if (!(d < 1e5) || (!at[0] && !at[1])) continue;
        w->radios++;
        if (*(volatile uint32_t*)(e + E_KIND) == KIND_CAR) { if (d < w->car) w->car = (float)d; }
        else {
            if (d < w->other) w->other = (float)d;
            if ((d < ROOM_REACH || d < cWorldNear + 2) && w->spots < 48) w->spot[w->spots++] = (Spot){{at[0], at[1], at[2]}, (float)d, i};
        }
    }
}
static void (*volatile p_list)(World*, int, uint8_t*, const float*) = listRaw;
// One station's radios. 0: the game was busy with the list
__attribute__((noinline)) static int radiosRaw(World* w, int i, uint8_t* s, const float me[3]) {
    volatile LONG* lock = (volatile LONG*)(s + S_LOCK);
    if (!*(volatile uint32_t*)(s + S_RADIOS)) return 1;
    int in = 0;
    for (int k = 0; k < 20 && !in; k++) {
        const LONG v = *lock;
        if (v & 0x1FF0000) return 0;
        in = InterlockedCompareExchange(lock, v + 1, v) == v;
    }
    if (!in) return 0;
    __try { p_list(w, i, s, me); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_worldBad = 1; }
    p_leave(s + S_LOCK);
    return 1;
}
static int (*volatile p_radios)(World*, int, uint8_t*, const float*) = radiosRaw;
__attribute__((noinline)) static int worldRaw(World* w, const float me[3]) {
    uint8_t* o = q8(g_base + RADIO);
    if (!o || q8(o) != g_base + RADIO_VT) return 0;
    const uint32_t n = *(volatile uint32_t*)(o + R_COUNT);
    if (n > STATIONS) return 0;
    int busy = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t* s = q8(o + R_LIST + 8 * i);
        if (!s) continue;
        const uint16_t k = *(volatile uint16_t*)(s + S_NUMBER);
        w->known[k >> 3] |= 1 << (k & 7);
        busy += !p_radios(w, (int)i, s, me);
    }
    return busy ? 2 : 1;
}
static int (*volatile p_world)(World*, const float*) = worldRaw;

enum { NOTHING, OWN, LEFT_CAR, NEAR_CAR, NEAR_RADIO, CLUB };
static float g_nearCar = 9999, g_nearOther = 9999;
static uint32_t roomAt(const float at[3]) {
    uint64_t v[2] = {0};
    memcpy(v, at, 12);
    return (uint32_t)call(INTERIOR_AT, 2, v);
}
// Whether a radio in the world is close, or club music plays where he is.
static int worldRadio(const uint64_t ped[2]) {
    static World w;
    static int last, seen;
    float me[3];
    const uint64_t x[3] = {ped[0], ped[1], 0};
    if (g_worldBad) return 0;
    call(PED_AT, 3, x), memcpy(me, R, 12);
    memset(&w, 0, sizeof w), w.car = w.other = 9999;
    int ok = 0;
    __try { ok = p_world(&w, me); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_worldBad = 1, say("world radios: they can't be read (%08lX), so they no longer count", (unsigned long)GetExceptionCode()); return 0; }
    if (g_worldBad) say("world radios: one of them can't be read, so they no longer count");
    if (!ok || g_worldBad) return 0;
    if (!seen && w.radios) seen = 1, say("world radios: reading them works, %d play now, nearest %.1f m (car) and %.1f m (other)", w.radios, w.car, w.other);
    g_nearCar = w.car, g_nearOther = w.other;
    const uint32_t room = (uint32_t)call(INTERIOR, 2, ped);
    int music = 0;
    if (room && g_origDecode) {
        const LONG now = (LONG)GetTickCount();
        for (int k = 0; k < 0xFFFF && !music; k++) if (g_decoded[k] && now - g_decoded[k] < 600 && !(w.known[k >> 3] >> (k & 7) & 1)) music = k;
    }
    static uint32_t wasRoom;
    static int wasMusic;
    if (room != wasRoom || music != wasMusic) wasRoom = room, wasMusic = music, say("place: interior %08X, music that isn't a station: %d, nearest radio: car %.1f m, other %.1f m", room, music, w.car, w.other);
    // A radio in his room counts anywhere in it, one in another room or behind a wall doesn't, and outdoors the distance
    // decides, with a margin so that standing right at the limit doesn't go back and forth. His own room comes from him,
    // not from his place: a building's zone reaches out past its walls.
    static int wasNear;
    int near5 = -1;
    uint32_t its = 0;
    for (int k = 0; k < w.spots && cWorldNear > 0; k++) {
        const uint32_t r = roomAt(w.spot[k].at);
        if (r ? r != room : w.spot[k].away > cWorldNear + (wasNear ? 1.5 : 0)) continue;
        if (near5 < 0 || w.spot[k].away < w.spot[near5].away) near5 = k, its = r;
    }
    wasNear = near5 >= 0 && !its;
    int is = 0;
    static int wasCar;
    wasCar = cCarNear > 0 && w.car <= cCarNear + (wasCar ? 1 : 0);
    if (wasCar) is = NEAR_CAR;
    else if (near5 >= 0) is = NEAR_RADIO;
    else if (music) is = CLUB;
    static int wasIs = -1;
    if (is != wasIs) {
        wasIs = is;
        for (int k = 0; k < w.spots && k < 6; k++) say("  a radio of station %d, %.1f m away, in %08X; he is in %08X", w.spot[k].station, w.spot[k].away, roomAt(w.spot[k].at), room);
        if (near5 >= 0) say("  counts: %.1f m, %s", w.spot[near5].away, its ? "in the same room" : "by distance");
    }
    if (ok == 2 && !is) return last;  // some lists couldn't be read just now
    return last = is;
}
static void worldInstall(void) {
    uint8_t* t = g_base + WAVE_DECODE;
    if (!readable(g_base + WAVE_PLAYER, 8) || !readable(t, 16)) { say("club music: the game's sound isn't where it should be, left alone"); return; }
    uint8_t* slot = q8(g_base + WAVE_PLAYER);  // GTA VI Spotify Radio puts its own function here, which then calls the game's
    if (slot != t && slot >= g_base && slot < g_base + MIN_IMAGE) { say("club music: another function than expected, left alone"); return; }
    MH_STATUS s = MH_CreateHook(t, (void*)&hkDecode, (void**)&g_origDecode);
    if (s == MH_OK) s = MH_EnableHook(t);
    if (s != MH_OK) g_origDecode = NULL;
    say("club music: %s", MH_StatusToString(s));
}
