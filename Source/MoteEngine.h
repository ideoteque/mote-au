// Mote — granular field unit. DSP engine, a direct port of the browser prototype.
// Engines: 0 Mosaic, 1 Haze, 2 Pattern, 3 Glide, 4 Tunnel, 5 Strum, 6 Arp. Variations 0-3 (A-D).
#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

struct MoteParams {
    int eng = 0, v = 0;
    float act = .5f, rep = .4f, shape = .5f, filt = 1.f, res = .2f, mix = .5f, vol = .62f, space = .3f, rt = .55f;
    int rm = 3;
    float bpm = 90.f;
    int sub = 2;
    float md = 0.f, mr = .3f;
    bool hold = false, rev = false, byp = false;
    float ll = .8f;
    int lsp = 2;
    bool lrev = false;
};

class MoteEngine {
public:
    MoteParams p;
    enum { CmdRecPlay = 0, CmdStop = 1, CmdErase = 2 };
    enum LoopState { Empty = 0, Rec = 1, Play = 2, Dub = 3, Stopped = 4 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        iL.assign (N, 0.f); iR.assign (N, 0.f); dL.assign (N, 0.f); dR.assign (N, 0.f);
        LN = (int) std::floor (sr * 60.0);
        lL.assign ((size_t) LN, 0.f); lR.assign ((size_t) LN, 0.f);
        w = dw = 0; ls = Empty; llen = 0; lpos = 0;
        for (auto& g : V) g = Voice();
        for (auto& m : M) m = Head();
        for (auto& m : G) m = Head();
        for (auto& m : T) m = THead();
        const double k = sr / 44100.0;
        const int apl[4] = { 142, 107, 379, 277 };
        for (int a = 0; a < 4; ++a) { ap[a].b.assign ((size_t) std::max (1, (int) std::lround (apl[a] * k)), 0.f); ap[a].i = 0; }
        for (auto& f : fd) { f.b.assign ((size_t) std::lround (sr * .2), 0.f); f.i = 0; f.lp = 0; }
        afc = 1.0 - std::exp (-1.0 / (.002 * sr)); asc = 1.0 - std::exp (-1.0 / (.12 * sr));
        refr = (int) std::floor (.08 * sr); pre = (int) std::floor (.004 * sr);
        lastRt = -1; lastRm = -1; lastEng = -1;
        lfo = spawn = fbL = fbR = 0; c1l = c2l = c1r = c2r = 0; t1l = t2l = t1r = t2r = 0;
        gp = 0; gT0 = gT1 = .5; tl = 0; tc = 0; onH = onN = 0; onc = 0; ef = es = 0; rf = 0; clk = 0; si = 0; cg = 0;
        setRev();
    }

    void cmd (int c)
    {
        const int s = ls;
        if (c == CmdRecPlay) {
            if (s == Empty) { ls = Rec; lpos = 0; llen = 0; }
            else if (s == Rec) { llen = std::max (1, (int) std::floor (lpos)); lpos = 0; ls = Play; }
            else if (s == Play) ls = Dub;
            else if (s == Dub) ls = Play;
            else if (s == Stopped) { lpos = 0; ls = Play; }
        } else if (c == CmdStop) {
            if (s == Rec) llen = std::max (1, (int) std::floor (lpos));
            if (llen > 0) { ls = Stopped; lpos = 0; }
        } else if (c == CmdErase) {
            ls = Empty; llen = 0; lpos = 0;
            std::fill (lL.begin(), lL.end(), 0.f); std::fill (lR.begin(), lR.end(), 0.f);
        }
    }

    int loopState() const { return ls; }

    void process (const float* inL, const float* inR, float* oL, float* oR, int n)
    {
        if (p.rt != lastRt || p.rm != lastRm) setRev();
        if (p.eng != lastEng) {
            for (auto& m : M) m.init = false;
            for (auto& m : G) m.init = false;
            for (auto& m : T) m.init = false;
            for (auto& gv : V) gv.on = false;
            cg = 0; lastEng = p.eng;
        }
        const int eng = p.eng, v = std::clamp (p.v, 0, 3);
        const double act = p.act, sh = p.shape;
        const int dir = p.rev ? -1 : 1;
        const bool hold = p.hold, byp = p.byp;
        static const double SF[6] = { 4, 2, 1, .5, .25, .125 };
        const double u = 60.0 / std::max (20.f, p.bpm) * sr * SF[std::clamp (p.sub, 0, 5)];
        const double modInc = 6.2832 * .05 * std::pow (160.0, (double) p.mr) / sr, md = p.md;
        const bool fOn = p.filt < .985f;
        const double fc = std::min (80.0 * std::pow (2.0, p.filt * 8.2), sr * .45), g = std::tan (M_PI * fc / sr), kq = 2.0 - 1.92 * p.res,
                     a1 = 1.0 / (1.0 + g * (g + kq)), a2 = g * a1, a3 = g * a2;
        const double mixW = std::sin (p.mix * 1.5708), mixD = std::cos (p.mix * 1.5708), vol = p.vol * 1.6, sp = p.space;
        const int reps = 1 + (int) std::lround (p.rep * 7);
        // mosaic
        static const double RATES[4][4] = { { 1, 2, 1, 2 }, { 1, .5, 1, .5 }, { 2, 2, 2, 2 }, { .5, 1, 2, 4 } };
        const int K = 1 + (int) std::floor (act * 3.99);
        const double L = std::min (std::max (u * .5, .04 * sr), 2 * sr), gK = .75 / std::sqrt ((double) K);
        // glide
        static const double GR[4][2] = { { .5, 1 }, { 2, .5 }, { 1, 2 }, { .5, 2 } };
        const int GK = v == 3 ? 2 : 1, gS = sh < .34 ? 0 : sh < .67 ? 1 : 2;
        const double gRate = (.03 + act * act * 1.5) / sr, gG = .75 / std::sqrt ((double) GK);
        // tunnel
        tl += 6.2832 * .12 * n / sr; if (tl > 62.832) tl -= 62.832;
        tc *= std::exp (-n / (.5 * sr));
        double Lt = std::min (std::max (u / 8, .03 * sr), .3 * sr);
        if (v == 0) Lt *= 1 + act * .6 * std::sin (tl); else if (v == 3) Lt *= 1 - .75 * act * tc;
        const double TR = v == 1 ? .5 : 1, T60 = .4 * std::pow (50.0, (double) p.rep), dcy = std::pow (10.0, -3 * (Lt / TR) / (T60 * sr));
        const double tf = v == 1 ? 300 * std::pow (2.0, (.5 + .5 * std::sin (tl * .6)) * act * 3.5 + .5)
                                 : 320 * std::pow (2.0, 2.3 + act * 1.8 * std::sin (tl * .8));
        const double tgc = std::tan (M_PI * std::min (tf, sr * .45) / sr), tk = v == 1 ? 1.2 : .14,
                     b1 = 1 / (1 + tgc * (tgc + tk)), b2 = tgc * b1, b3 = tgc * b2;
        // haze / voices
        static const double AVG[4] = { .3, .07, .16, .16 };
        const double dens = (3 + act * 70) / sr, gH = .9 / std::sqrt (std::max (1.0, (3 + act * 70) * AVG[v])),
                     fbA = eng == 1 ? p.rep * .75 : 0, gV = eng == 1 ? gH : 1.7;
        // strum / arp
        st = eng == 5 ? u / (1 + std::floor (act * 3.99)) : u / 2;
        const double dk = .55 + p.rep * .44;
        // pattern
        static const double PT[4][8] = { { 1, 2, 3, 4, 5, 6, 7, 8 }, { .75, 1.5, 2.25, 3, 3.75, 4.5, 5.25, 6 },
                                         { .5, .75, 1.5, 2, 2.5, 3.25, 3.5, 4 }, { 1. / 3, 2. / 3, 1, 4. / 3, 2, 8. / 3, 3, 4 } };
        const int nT = 1 + (int) std::floor (act * 7.99);
        const double c = (sh - .5) * 2, gP = .85 / std::pow ((double) nT, .25);
        double taps[8], tg[8];
        for (int k = 0; k < nT; ++k) {
            taps[k] = std::min (std::max (PT[v][k] * u, 32.0), N - sr * .02);
            const double t = nT > 1 ? (double) k / (nT - 1) : 0;
            tg[k] = (c < 0 ? 1 + c * (.85 - .85 * t) : 1 - c * (.85 * t)) * gP;
        }
        const double P = taps[nT - 1], fbP = p.rep * .93;
        static const double LSP[5] = { .25, .5, 1, 2, 4 };
        const double lsp = LSP[std::clamp (p.lsp, 0, 4)] * (p.lrev ? -1 : 1);

        for (int i = 0; i < n; ++i) {
            const float xl = inL[i], xr = inR[i];
            const float el = byp ? 0.f : xl, er = byp ? 0.f : xr;
            lfo += modInc; if (lfo > 6.2832) lfo -= 6.2832;
            const double lf = std::sin (lfo), pm = 1 + md * lf * .035;
            const int wi = w; bool newOn = false;
            if (! hold) {
                iL[(size_t) wi] = (float) (el + fbL); iR[(size_t) wi] = (float) (er + fbR);
                const double a = std::fabs (el) + std::fabs (er);
                ef += (a - ef) * afc; es += (a - es) * asc;
                if (rf > 0) --rf;
                else if (ef > es * 1.7 + .012) {
                    rf = refr; on[onH] = (wi - pre) & MASK; onH = (onH + 1) & 15; if (onN < 16) ++onN; ++onc; newOn = true; tc = 1;
                }
            }
            al = ar = 0;
            if (eng == 0) {
                for (int j = 0; j < K; ++j) {
                    const double r = RATES[v][j] * pm, pan = K == 1 ? 0 : ((double) j / (K - 1) * 2 - 1) * .7;
                    for (int h = 0; h < 2; ++h) lh (M[j * 2 + h], L, r, wi, dir, sh, pan, gK, reps, h * .5 + (double) j / K * .5);
                }
            } else if (eng == 3) {
                gp += gRate; if (gp >= 1) { gp -= 1; gT0 = gT1; gT1 = rnd(); }
                const double f = gp, gv = gS == 0 ? f : gS == 1 ? 1 - std::fabs (2 * f - 1) : gT0 + (gT1 - gT0) * (.5 - .5 * std::cos (M_PI * f));
                for (int j = 0; j < GK; ++j) {
                    const double x = j ? 1 - gv : gv, r = GR[v][0] * std::pow (GR[v][1] / GR[v][0], x) * pm, pan = GK == 1 ? 0 : (j ? .6 : -.6);
                    for (int h = 0; h < 2; ++h) lh (G[j * 2 + h], L, r, wi, dir, .5, pan, gG, reps, h * .5 + j * .25);
                }
            } else if (eng == 4) {
                for (int h = 0; h < 2; ++h) {
                    auto& m = T[h];
                    if (! m.init) { m.init = true; m.start = wi - Lt; m.ph = h * .5 * Lt; m.amp = 1; m.on = onc; }
                    if (m.ph >= Lt) m.ph = std::fmod (m.ph, Lt);
                    const double e = win (m.ph / Lt, .5) * m.amp * .8, pos = dir > 0 ? m.start + m.ph : m.start + Lt - m.ph;
                    al += rd (iL, pos) * e; ar += rd (iR, pos) * e;
                    m.ph += TR * pm;
                    if (m.ph >= Lt) { m.ph -= Lt; m.amp *= dcy; if (m.amp < .06 || (! hold && m.on != onc)) { m.start = wi - Lt; m.amp = 1; m.on = onc; } }
                }
                if (v == 1 || v == 2) {
                    double v3 = al - t2l, v1 = b1 * t1l + b2 * v3, v2 = t2l + b2 * t1l + b3 * v3; t1l = 2 * v1 - t1l; t2l = 2 * v2 - t2l;
                    double u3 = ar - t2r, u1 = b1 * t1r + b2 * u3, u2 = t2r + b2 * t1r + b3 * u3; t1r = 2 * u1 - t1r; t2r = 2 * u2 - t2r;
                    if (v == 1) { al = v2; ar = u2; } else { al = v1 * 2.2; ar = u1 * 2.2; }
                }
            } else if (eng == 2) {
                const double wob = (1 + lf) * md * .002 * sr;
                for (int k = 0; k < nT; ++k) {
                    const double pos = dw - taps[k] - wob, pan = nT == 1 ? 0 : (k % 2 ? .6 : -.6);
                    al += rd (dL, pos) * tg[k] * (1 - pan); ar += rd (dR, pos) * tg[k] * (1 + pan);
                }
                const double fl = rd (dL, dw - P), fr = rd (dR, dw - P);
                dL[(size_t) dw] = (float) (hold ? fl : std::tanh (el + fbP * fl));
                dR[(size_t) dw] = (float) (hold ? fr : std::tanh (er + fbP * fr));
                dw = (dw + 1) & MASK;
            }
            if (eng == 1 || eng == 5 || eng == 6) {
                if (eng == 1) { spawn += dens; while (spawn >= 1) { spawn -= 1; spawnG (wi); } }
                else {
                    if (newOn) { cg = 1; clk = st; si = 0; }
                    if (--clk <= 0) { clk += st; if (onN && cg > .02) { fire (wi); if (! hold) cg *= dk; } ++si; }
                }
                for (auto& gv : V) {
                    if (! gv.on) continue;
                    const double e = win (gv.age / gv.len, sh) * gv.gn * gV;
                    double sl = rd (iL, gv.pos), sr2 = rd (iR, gv.pos);
                    if (gv.lp < 1) { gv.zl += (sl - gv.zl) * gv.lp; gv.zr += (sr2 - gv.zr) * gv.lp; sl = gv.zl; sr2 = gv.zr; }
                    if (gv.cr) { if (--gv.hc <= 0) { gv.hc = gv.cr; gv.hl = std::round (sl * 10) / 10; gv.hr = std::round (sr2 * 10) / 10; } sl = gv.hl; sr2 = gv.hr; }
                    al += sl * e * gv.gl; ar += sr2 * e * gv.gr;
                    gv.pos += gv.rate * pm; if (++gv.age >= gv.len) gv.on = false;
                }
            }
            double wl = al, wr = ar;
            fbL = fbA ? std::tanh (wl * fbA) : 0; fbR = fbA ? std::tanh (wr * fbA) : 0;
            if (! hold) w = (wi + 1) & MASK;
            wl *= vol; wr *= vol;
            if (fOn) {
                double v3 = wl - c2l, v1 = a1 * c1l + a2 * v3, v2 = c2l + a2 * c1l + a3 * v3; c1l = 2 * v1 - c1l; c2l = 2 * v2 - c2l; wl = v2;
                v3 = wr - c2r; v1 = a1 * c1r + a2 * v3; v2 = c2r + a2 * c1r + a3 * v3; c1r = 2 * v1 - c1r; c2r = 2 * v2 - c2r; wr = v2;
            }
            double ol = byp ? xl + wl * mixW : xl * mixD + wl * mixW, orr = byp ? xr + wr * mixW : xr * mixD + wr * mixW;
            double d = (ol + orr) * .5;
            for (auto& a : ap) d = apf (a, d);
            double o[8], rl = 0, rr = 0;
            for (int k = 0; k < 8; ++k) {
                auto& q = fd[k]; const int B = (int) q.b.size();
                int ri = q.i - q.len; if (ri < 0) ri += B;
                const double y = q.b[(size_t) ri];
                q.lp = y + (q.lp - y) * q.da; o[k] = q.lp * q.g;
                if (k & 1) rr += y; else rl += y;
            }
            for (int h = 1; h < 8; h <<= 1)
                for (int s = 0; s < 8; s += h << 1)
                    for (int j = s; j < s + h; ++j) { const double a = o[j], b = o[j + h]; o[j] = a + b; o[j + h] = a - b; }
            for (int k = 0; k < 8; ++k) {
                auto& q = fd[k];
                q.b[(size_t) q.i] = (float) (o[k] * .35355 + d * ((k & 2) ? -.45 : .45));
                if (++q.i >= (int) q.b.size()) q.i = 0;
            }
            ol = ol * (1 - .3 * sp) + rl * .5 * sp; orr = orr * (1 - .3 * sp) + rr * .5 * sp;
            double lo = 0, ro = 0;
            if (ls == Rec) {
                const int k = (int) lpos; lL[(size_t) k] = (float) ol; lR[(size_t) k] = (float) orr;
                if (++lpos >= LN) { llen = LN; lpos = 0; ls = Play; }
            } else if (ls == Play || ls == Dub) {
                const int nl = llen; const int k = (int) std::floor (lpos); const double fr = lpos - k; const int k2 = (k + 1) % nl;
                lo = lL[(size_t) k] + (lL[(size_t) k2] - lL[(size_t) k]) * fr; ro = lR[(size_t) k] + (lR[(size_t) k2] - lR[(size_t) k]) * fr;
                if (ls == Dub) { lL[(size_t) k] += (float) (ol * .9); lR[(size_t) k] += (float) (orr * .9); }
                lpos += lsp; if (lpos >= nl) lpos -= nl; if (lpos < 0) lpos += nl;
            }
            oL[i] = (float) std::tanh (ol + lo * p.ll);
            oR[i] = (float) std::tanh (orr + ro * p.ll);
        }
    }

private:
    static constexpr int N = 1 << 19, MASK = N - 1;
    struct Voice { bool on = false; double pos = 0, rate = 1, len = 1, age = 0, gl = 1, gr = 1, gn = 1, lp = 1, zl = 0, zr = 0, hl = 0, hr = 0; int cr = 0, hc = 0; };
    struct Head { double start = 0, ph = 0; int cyc = 0; bool init = false; uint32_t on = 0; };
    struct THead { double start = 0, ph = 0, amp = 1; bool init = false; uint32_t on = 0; };
    struct AP { std::vector<float> b; int i = 0; };
    struct FDL { std::vector<float> b; int i = 0, len = 100; double g = .5, lp = 0, da = .5; };

    double sr = 48000;
    std::vector<float> iL, iR, dL, dR, lL, lR;
    int w = 0, dw = 0, LN = 0, ls = Empty, llen = 0; double lpos = 0;
    Voice V[48]; Head M[8], G[4]; THead T[2];
    AP ap[4]; FDL fd[8];
    double lfo = 0, spawn = 0, fbL = 0, fbR = 0, c1l = 0, c2l = 0, c1r = 0, c2r = 0, al = 0, ar = 0;
    double gp = 0, gT0 = .5, gT1 = .5, tl = 0, tc = 0, t1l = 0, t2l = 0, t1r = 0, t2r = 0;
    int on[16] {}; int onH = 0, onN = 0; uint32_t onc = 0; double ef = 0, es = 0; int rf = 0;
    double afc = 0, asc = 0; int refr = 0, pre = 0;
    double clk = 0, cg = 0, st = 24000; int si = 0;
    float lastRt = -1; int lastRm = -1, lastEng = -1;
    uint32_t rs = 0x9E3779B9u;

    double rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) * (1.0 / 16777216.0); }

    void setRev()
    {
        static const double MD[4][2] = { { .55, 9000 }, { 1, 2800 }, { 1.8, 6000 }, { 2.6, 4200 } };
        static const double base[8] = { 29.7, 37.1, 41.1, 43.7, 53.9, 59.3, 67.1, 73.3 };
        const int rm = std::clamp (p.rm, 0, 3);
        const double T60r = .3 * std::pow (60.0, (double) p.rt);
        for (int k = 0; k < 8; ++k) {
            auto& f = fd[k];
            if (f.b.empty()) continue;
            f.len = std::min ((int) std::lround (base[k] * MD[rm][0] * sr / 1000), (int) f.b.size() - 1);
            f.g = std::pow (10.0, -3.0 * f.len / (T60r * sr));
            f.da = std::exp (-6.2832 * MD[rm][1] / sr);
        }
        lastRt = p.rt; lastRm = p.rm;
    }

    inline double rd (const std::vector<float>& b, double x) const
    {
        const double fl = std::floor (x); const double f = x - fl;
        const int i = (int) ((int64_t) fl & MASK);
        const float a = b[(size_t) i];
        return a + (b[(size_t) ((i + 1) & MASK)] - a) * f;
    }

    static inline double win (double x, double s)
    {
        if (x <= 0 || x >= 1) return 0;
        const double pk = .9 - .8 * s;
        const double t = x < pk ? std::sin (1.5708 * x / pk) : std::cos (1.5708 * (x - pk) / (1 - pk));
        return t * t;
    }

    static inline double apf (AP& a, double x)
    {
        const double d = a.b[(size_t) a.i], y = d - .6 * x;
        a.b[(size_t) a.i] = (float) (x + .6 * y);
        if (++a.i >= (int) a.b.size()) a.i = 0;
        return y;
    }

    void lh (Head& m, double L, double r, int wi, int dir, double s, double pan, double g, int reps, double ph0)
    {
        if (! m.init) { m.init = true; m.start = wi - L; m.ph = ph0 * L; m.cyc = 0; m.on = onc; }
        if (m.ph >= L) m.ph = std::fmod (m.ph, L);
        const double e = win (m.ph / L, s), pos = dir > 0 ? m.start + m.ph : m.start + L - m.ph;
        al += rd (iL, pos) * e * (1 - pan) * g; ar += rd (iR, pos) * e * (1 + pan) * g;
        m.ph += r;
        if (m.ph >= L) { m.ph -= L; if (++m.cyc >= reps || (! p.hold && m.on != onc)) { m.cyc = 0; m.start = wi - L; m.on = onc; } }
    }

    Voice* pick()
    {
        Voice* g = nullptr; double old = -1;
        for (auto& q : V) { if (! q.on) return &q; const double r = q.age / q.len; if (r > old) { old = r; g = &q; } }
        return g;
    }

    void spawnG (int wi)
    {
        Voice* g = nullptr;
        for (auto& q : V) if (! q.on) { g = &q; break; }
        if (! g) return;
        const int v = p.v; const double a = p.act; double len, rate, spread;
        if (v == 0) { len = (.18 + rnd() * .25) * sr; spread = .25 + a * .5; rate = 1 + (rnd() - .5) * .006; }
        else if (v == 1) { len = (.025 + rnd() * .09) * sr; spread = .3 + a * 2.5; rate = 1 + (rnd() - .5) * .02; }
        else { len = (.06 + rnd() * .2) * sr; spread = .2 + a * 1.2; rate = rnd() < .5 ? 1 : (v == 2 ? 2 : .5); }
        g->on = true; g->len = len; g->age = 0; g->gn = 1; g->lp = 1; g->cr = 0;
        if (p.rev) { g->rate = -rate; g->pos = wi - 64 - rnd() * spread * sr; }
        else { g->rate = rate; g->pos = wi - (len * std::max (rate, 1.0) + rnd() * spread * sr + 64); }
        const double pan = (rnd() * 2 - 1) * (.3 + .6 * a); g->gl = 1 - pan; g->gr = 1 + pan;
    }

    void trig (int wi, int pos, double len, double rate, double pan, double gain, double lp, int cr)
    {
        const int age = (wi - pos + N) & MASK; const double mx = (age - 64) / std::max (rate, 1.0);
        len = std::min (len, mx); if (len < .015 * sr) return;
        Voice* g = pick();
        g->on = true; g->len = len; g->age = 0; g->gn = gain; g->gl = 1 - pan; g->gr = 1 + pan; g->lp = lp;
        g->zl = g->zr = 0; g->cr = cr; g->hc = 0; g->hl = g->hr = 0;
        if (p.rev) { g->rate = -rate; g->pos = pos + len * rate; } else { g->rate = rate; g->pos = pos; }
    }

    int onset (int k) const { return on[(onH - 1 - k) & 15]; }

    void fire (int wi)
    {
        const int v = p.v;
        if (p.eng == 5) {
            const double len = std::min (st * (v > 1 ? 1.5 : 1.05), .5 * sr);
            if (v == 0) trig (wi, onset (0), len, 1, 0, cg, 1, 0);
            else if (v == 1) { trig (wi, onset (0), len, 1, -.55, cg * .75, 1, 0); trig (wi, onset (0) - (int) std::floor (.007 * sr), len, 1.004, .55, cg * .75, 1, 0); }
            else {
                const int n = std::min (onN, 2 + (int) std::floor (p.act * 5)), k = si % n;
                trig (wi, onset (k), len, 1, k % 2 ? .5 : -.5, cg, 1, 0);
                if (v == 3 && si % 2) trig (wi, onset (k), len * .6, 2, k % 2 ? -.6 : .6, cg * .6, 1, 0);
            }
        } else {
            static const double RB[8] = { 1, 2, 1, .5, 1.5, 2, 1, .75 };
            const int n = 2 + (int) std::floor (p.act * 6.99), k = si % n, src = onset (k % onN);
            const double len = std::min (st * .92, .6 * sr), pan = k % 2 ? .45 : -.45;
            if (v == 0) trig (wi, src, len, 1, pan, cg, 1, 0);
            else if (v == 1) trig (wi, src, len, RB[k], pan, cg, 1, 0);
            else if (v == 2) trig (wi, src, len, 1, pan, cg * 1.2, 1 - std::exp (-6.2832 * 250 * std::pow (2.0, rnd() * 5) / sr), 0);
            else trig (wi, src, len, k % 4 == 2 ? 2 : 1, pan, cg, 1, 3 + (int) std::floor (rnd() * 6));
        }
    }
};
