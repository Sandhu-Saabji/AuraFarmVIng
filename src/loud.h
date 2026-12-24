// ---- how loud a song is (ITU-R BS.1770: K-weighting, 400 ms blocks every 100 ms, gated at -70 LUFS and -10 LU) ----
// The idea, and the level of the game's own radio, come from GTA VI Spotify Radio by c4k3ss (MIT).
#define RADIO_LUFS (-23.0)  // about where the game's radio stations come out, at its default volume settings
#define CEILING 0.891       // -1 dB: a song is never raised past this at its highest peak
enum { BINS = 800 };
typedef struct { double b0, b1, b2, a1, a2, z1[2], z2[2]; } Biquad;
static double biquad(Biquad* f, int c, double x) {
    const double y = f->b0 * x + f->z1[c];
    f->z1[c] = f->b1 * x - f->a1 * y + f->z2[c];
    f->z2[c] = f->b2 * x - f->a2 * y;
    return y;
}
typedef struct { Biquad shelf, pass; uint32_t hop, n, nh; double acc, hops[4], peak; uint32_t hist[BINS]; } Meter;
static void meterInit(Meter* m, double rate) {
    memset(m, 0, sizeof *m);
    double k = tan(3.14159265358979324 * 1681.974450955533 / rate), q = 0.7071752369554196;
    const double vh = pow(10, 3.999843853973347 / 20), vb = pow(vh, 0.4996667741545416);
    double a = 1 + k / q + k * k;
    m->shelf = (Biquad){(vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a, {0}, {0}};
    k = tan(3.14159265358979324 * 38.13547087602444 / rate), q = 0.5003270373238773, a = 1 + k / q + k * k;
    m->pass = (Biquad){1, -2, 1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a, {0}, {0}};
    m->hop = (uint32_t)(rate / 10 + 0.5);
}
static void meterPush(Meter* m, const float* s, uint64_t frames) {  // interleaved stereo
    for (uint64_t i = 0; i < frames; i++) {
        for (int c = 0; c < 2; c++) {
            const double x = s[i * 2 + c], y = biquad(&m->pass, c, biquad(&m->shelf, c, x + 1e-20));
            if (fabs(x) > m->peak) m->peak = fabs(x);
            m->acc += y * y;
        }
        if (++m->n < m->hop) continue;
        m->hops[m->nh++ % 4] = m->acc, m->acc = 0, m->n = 0;
        if (m->nh < 4) continue;
        const double z = (m->hops[0] + m->hops[1] + m->hops[2] + m->hops[3]) / (4.0 * m->hop);
        const double l = z > 0 ? -0.691 + 10 * log10(z) : -100;
        if (l > -70) m->hist[(int)((l + 70) * 10) < BINS ? (int)((l + 70) * 10) : BINS - 1]++;
    }
}
static double above(const Meter* m, double gate) {
    double s = 0, n = 0;
    for (int i = 0; i < BINS; i++) {
        const double l = -70 + (i + 0.5) / 10;
        if (m->hist[i] && l > gate) s += m->hist[i] * pow(10, (l + 0.691) / 10), n += m->hist[i];
    }
    return n ? -0.691 + 10 * log10(s / n) : -100;
}
static double meterLufs(const Meter* m) { const double a = above(m, -70); return a <= -70 ? -100 : above(m, a - 10); }
typedef struct { double lufs, peak; } Loud;
// The gain for a song that is to play db louder than the game's radio
static double wanted(const Loud* l, double db) { return pow(10, (RADIO_LUFS + db - l->lufs) / 20); }
static int heldBack(const Loud* l, double db) { return l->lufs > -70 && wanted(l, db) > 1 && wanted(l, db) * l->peak > CEILING; }
static float gainFor(const Loud* l, double db) {
    if (l->lufs <= -70) return 1;
    if (heldBack(l, db)) return (float)(CEILING / l->peak > 1 ? CEILING / l->peak : 1);
    return (float)wanted(l, db);
}
