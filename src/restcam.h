// ---- the resting camera: the game's own, early, when the player rests ([rest_camera]) or after a switch ([switch_camera]) ----
static volatile int cRest = 1, cRestWho = 0, cRestDelay = 0, cRestBack = 10;
static volatile int cSwCam = 1, cSwCamDelay = 5000, cSwCamBack = 10;
static volatile LONG g_restWant;  // the player has put him in the rest state
static ULONGLONG g_arrived;       // when the last switch ended, until its camera has come or he left the pose
static int g_restBySwitch;        // the rest is the pose he was switched to
static uint32_t g_tick;           // frames looked at

// Whether the player himself put the character in the rest state: he was in play with the normal camera, and then the
// rest began. After a load, a death or a switch he is posed before that.
static void restWatch(ULONGLONG now, uint32_t who, int blocked) {
    static ULONGLONG playSince;
    static int runs;
    if (!cRest && !cSwCam) { playSince = 0, runs = 0, g_arrived = 0; InterlockedExchange(&g_restWant, 0); return; }
    const Look l = look();
    if (blocked || !l.ok || l.car || (!ours(who) && !(who == LUCIA && cRestWho))) { playSince = 0, runs = 0, g_arrived = 0; InterlockedExchange(&g_restWant, 0); return; }
    if (!l.scenario) {
        runs = 0;
        if (g_arrived && now - g_arrived > 1000) g_arrived = 0;
        InterlockedExchange(&g_restWant, 0);
        if (!flag(GAMECAM)) playSince = 0;
        else if (!playSince) playSince = now;
        return;
    }
    if (g_restWant) {
        if (!(g_restBySwitch ? cSwCam : cRest)) InterlockedExchange(&g_restWant, 0), playSince = 0;  // turned off meanwhile
        return;
    }
    if (g_arrived && cSwCam) {
        if (now - g_arrived < (ULONGLONG)cSwCamDelay) return;
        say("posing since the switch, %.1f s ago", (now - g_arrived) / 1000.0);
        g_arrived = 0, g_restBySwitch = 1;
        InterlockedExchange(&g_restWant, 1);
        return;
    }
    if (!cRest) return;
    if (!playSince || now - playSince < 1500) { playSince = 0; return; }
    if (++runs < 2) return;
    const uint64_t id = call(PED_ID, 0, NULL), e[2] = {id, R[1]};
    say("he was put in the rest state (%08X)", (uint32_t)ped(SCN_TYPE, e, 0));
    g_restBySwitch = 0;
    InterlockedExchange(&g_restWant, 1);
}
