// ---- the game's own idle camera, early ----
// Each frame the game's camera code asks one small function whether its idle camera is due (001A19D0; it looks at a flag
// the game sets after about 45 s without input). While he rests, the mod answers yes. Nothing in the game's memory is
// searched or changed.
#define IDLE_DUE 0x001A19D0u
static const uint8_t kIdleDue[] = {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xD3, 0x89, 0xCE, 0xE8, 0x31, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09,
                                   0xF6, 0x80, 0x97, 0x02, 0x00, 0x00, 0x04};
typedef uint32_t (*IdleDue)(uint32_t, uint32_t);
static IdleDue g_origDue;
static volatile LONG g_showIdle, g_dueSeen;
static uint32_t hkIdleDue(uint32_t a, uint32_t b) {
    const uint32_t r = g_origDue(a, b);
    if (!g_showIdle || g_off || g_pause || (LONG)GetTickCount() - g_lastTick > 500) return r;
    g_dueSeen = 1;
    return r | ((a & 0x60) == 0) | (b & 1);  // the function's own answer for when the flag is set
}
static int howLong(void) { const uint64_t a = 0; return (int)(uint32_t)call(AGO, 1, &a); }

static void idleCam(ULONGLONG now, int blocked) {
    static int wasOn, wasRest, shown, said;
    static ULONGLONG restAt, askedAt;
    if (!g_origDue) return;
    if (blocked || !g_restWant) {
        if (g_showIdle) say("idle camera: let go (%s)", blocked ? "loading, switching or a black screen" : "not resting any more");
        InterlockedExchange(&g_showIdle, 0);
        if (wasRest && wasOn && !blocked) wasOn = 0;
        wasRest = shown = said = 0;
        return;
    }
    const int ago = howLong(), on = flag(CINECAM);
    if (!wasRest) wasRest = 1, restAt = now;
    if (on != wasOn) wasOn = on, say("idle camera: %s, %.1f s into the rest, last input %d ms ago", on ? "ON" : "off", (now - restAt) / 1000.0, ago);
    if (g_showIdle) {
        if (ago < 150) { InterlockedExchange(&g_showIdle, 0), say("idle camera: the player did something"); return; }
        if (!on && !said && now - askedAt > 3000) said = 1, say("idle camera: asked for, but it doesn't come on (function used: %ld)", g_dueSeen);
        return;
    }
    const int back = g_restBySwitch ? cSwCamBack : cRestBack;
    if (now - restAt < (ULONGLONG)(g_restBySwitch ? 0 : cRestDelay) || (shown && !back) || ago < (shown ? back * 1000 : 250)) return;
    shown = 1, said = 0, askedAt = now, g_dueSeen = 0;
    InterlockedExchange(&g_showIdle, 1);
}
static void idleInstall(void) {
    uint8_t* t = g_base + IDLE_DUE;
    if (!readable(t, sizeof kIdleDue) || memcmp(t, kIdleDue, sizeof kIdleDue)) { say("idle camera: its function isn't where it should be, left alone"); return; }
    MH_STATUS s = MH_CreateHook(t, (void*)&hkIdleDue, (void**)&g_origDue);
    if (s == MH_OK) s = MH_EnableHook(t);
    if (s != MH_OK) g_origDue = NULL;
    say("idle camera: %s", MH_StatusToString(s));
}
