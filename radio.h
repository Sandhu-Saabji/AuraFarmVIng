// ---- is a radio playing? ([radio] stay_silent) ----
// The game's radio object says which station the player is on and whether his radio is on: the car he is in, or his
// headphones. A car he got out of isn't his radio any more for the game, so that one is remembered and asked while it is
// near. Only read. The addresses come from GTA VI Spotify Radio by c4k3ss (MIT).
#define RADIO       0x0AB5CDF8u  // -> the radio object
#define RADIO_VT    0x061DA110u  // its functions: a check that it is the right thing
#define VEH_EMITTER 0x00643E10u  // (vehicle, 1, 0) -> that vehicle's radio
enum { R_STATION = 0xF60, R_VEHICLE = 0xF90, R_ON = 0x1000, V_ID = 0x9C, E_STATION = 0x1C0, E_STATE = 0x38C };
static volatile int cSilent = 1;
static volatile double cCarNear = 2;  // metres
static volatile LONG g_radioBad;
static struct { uint8_t* veh; uint32_t id; uint64_t ent[2]; int says; ULONGLONG offAt, looked; int on; } Q;
typedef struct { uint8_t *station, *veh; int on; uint32_t state; uint8_t* carStation; } RadioNow;
static uint8_t* q8(const uint8_t* p) { return *(uint8_t* const volatile*)p; }
__attribute__((noinline)) static int radioRaw(RadioNow* r, uint8_t* old, uint32_t oldId) {
    uint8_t* o = q8(g_base + RADIO);
    if (!o || q8(o) != g_base + RADIO_VT) return 0;
    r->station = q8(o + R_STATION), r->veh = q8(o + R_VEHICLE), r->on = *(volatile uint8_t*)(o + R_ON) == 1;
    uint8_t* v = r->veh ? r->veh : old;
    if (v && (r->veh || *(volatile uint32_t*)(v + V_ID) == oldId)) {
        uint8_t* e = ((uint8_t* (*)(uint8_t*, uint32_t, uint32_t))(g_base + VEH_EMITTER))(v, 1, 0);
        if (e) r->state = *(volatile uint32_t*)(e + E_STATE), r->carStation = q8(e + E_STATION);
    }
    return 1;
}
static int (*volatile p_radio)(RadioNow*, uint8_t*, uint32_t) = radioRaw;
__attribute__((noinline)) static uint32_t idRaw(const uint8_t* v) { return *(const volatile uint32_t*)(v + V_ID); }
static uint32_t (*volatile p_id)(const uint8_t*) = idRaw;

static int isNear(const uint64_t a[2], const uint64_t b[2]) {  // to the middle of the car
    float p[3], q[3];
    const uint64_t x[3] = {a[0], a[1], 0}, y[3] = {b[0], b[1], 0};
    call(PED_AT, 3, x), memcpy(p, R, 12);
    call(PED_AT, 3, y), memcpy(q, R, 12);
    const double dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    return dx * dx + dy * dy + dz * dz <= cCarNear * cCarNear;
}
// 0 no, 1 his own radio, 2 the car he left
static int radioLook(const uint64_t ped[2]) {
    if (g_radioBad) return 0;
    RadioNow r = {0};
    int old = 0;
    if (Q.veh) old = pedFlag(EXISTS, Q.ent, 0) && isNear(ped, Q.ent);
    __try {
        if (!p_radio(&r, old ? Q.veh : NULL, Q.id)) return 0;
        if (r.veh && r.veh != Q.veh) Q.veh = NULL;
        if (r.veh && !Q.veh) {
            Q.id = p_id(r.veh);
            Q.ent[0] = call(LAST_CAR, 0, NULL), Q.ent[1] = R[1];
            if (Q.ent[0] || Q.ent[1]) Q.veh = r.veh;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_radioBad = 1, say("radio: it can't be read, so the songs no longer wait for it");
        return 0;
    }
    if (r.veh) return r.state == 2 && r.carStation;
    if (r.on && r.station) return 1;
    return old && r.state && r.carStation ? 2 : 0;
}
#include "world.h"
// Whether a song has to stay silent. A radio counts for another second after it went off: between two stations it is off
// for a moment.
static int radioOn(ULONGLONG now, const uint64_t ped[2]) {
    static const char* const what[] = {"no radio", "his radio is on", "the car he left has its radio on", "a car radio is close", "a radio is close", "music is playing in here"};
    if (!cSilent) return 0;
    if (now - Q.looked >= 100) {
        Q.looked = now;
        int is = radioLook(ped);
        const int near5 = worldRadio(ped);
        if (!is) is = near5;
        if (is != Q.says) Q.says = is, say("radio: %s (nearest: car %.1f m, other %.1f m)", what[is], g_nearCar, g_nearOther);
        if (is) Q.on = 1, Q.offAt = now;
        else if (now - Q.offAt > 1000) Q.on = 0;
    }
    return Q.on;
}
