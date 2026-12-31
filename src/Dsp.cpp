#include "Dsp.h"
using namespace juce;

void Biquad::set (Type t, double f, double q, double g, double sr)
{
    f = jlimit (5.0, sr * .48, f); const double w = MathConstants<double>::twoPi * f / sr, c = std::cos (w), s = std::sin (w), A = std::pow (10.0, g / 40);
    double B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
    if (t == lp || t == hp) { double al = s / (2 * std::pow (10.0, q / 20)); A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; if (t == lp) { B1 = 1 - c; B0 = B2 = B1 / 2; } else { B1 = -(1 + c); B0 = B2 = -B1 / 2; } }
    else if (t == bp) { double al = s / (2 * q); B0 = al; B2 = -al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; }
    else if (t == peak) { double al = s / (2 * q); B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; }
    else { double al = s / 2 * std::sqrt (2.0), k = 2 * std::sqrt (A) * al, m = t == lowShelf ? 1 : -1; B0 = A * ((A + 1) - m * (A - 1) * c + k); B1 = m * 2 * A * ((A - 1) - m * (A + 1) * c); B2 = A * ((A + 1) - m * (A - 1) * c - k); A0 = (A + 1) + m * (A - 1) * c + k; A1 = -m * 2 * ((A - 1) + m * (A + 1) * c); A2 = (A + 1) + m * (A - 1) * c - k; }
    b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
}

namespace
{
constexpr float kTwoPi = MathConstants<float>::twoPi;
inline float mtof (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12)); }
struct Noise { uint32 s = 22222; float operator()() { s = s * 196314165u + 907633515u; return (float) (int32) s * 4.6566129e-10f; } };
inline float blep (float t, float dt) { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; }
inline float wave (int w, float p, float dt)
{
    switch (w) { case 0: return std::sin (kTwoPi * p); case 1: return 4 * std::abs (p - .5f) - 1; case 2: return 2 * p - 1 - blep (p, dt); default: { float q = p + .5f; if (q >= 1) q -= 1; return (p < .5f ? 1.f : -1.f) + blep (p, dt) - blep (q, dt); } }
}
struct Env { float pk = 0, v = 0, mul = 0; int i = 0, at = 1, len = 0; void go (float peak, double dec, double sr, double a = .001) { pk = peak; at = jmax (1, (int) (a * sr)); int d = jmax (1, (int) (dec * sr)); len = at + d; mul = peak > 0 ? (float) std::pow (.0008 / peak, 1.0 / d) : 0; i = 0; v = 0; } float next() { if (i >= len) return 0; v = i < at ? pk * (float) i / (float) at : i == at ? pk : v * mul; ++i; return v; } bool done() const { return i >= len; } };
struct Sweep { float f = 0, m = 1, end = 0; int left = 0; void go (float a, float b, double t, double sr) { left = jmax (1, (int) (t * sr)); f = a; end = b; m = std::pow (b / a, 1.f / (float) left); } float next() { if (left > 0) { f *= m; --left; } else f = end; return f; } };
inline float drive (float x, float k) { float g = 1 + k * 24; return std::tanh (x * g) / std::tanh (g); }

struct Voice
{
    bool on = false, held = false; int note = 60; float vel = 0, rel = 1, relMul = 1; bool dying = false; int age = 0; uint32 order = 0;
    float ph[16] {}; Env e1, e2; Sweep sw; Biquad f1, f2; float s1[2] {}, s2[2] {}; float amp = 0, fe = 0, ie = 0, k0 = 0, freq = 0, target = 0; double pos = 0; std::vector<float> line; int N = 0, p = 0, life = 0; float prev = 0, ap = 0, apx = 0, g = 0, c = 0, norm = 1; Noise nz;
};

struct Builtin final : Node, BuiltinExtras
{
    int kind; int dk = 0; Voice v[24]; uint32 clock = 0; float lfo = 0, lastFreq = 0; Noise seed;
    Builtin (const TypeDef& d, int k, int drum) : Node (d), kind (k), dk (drum) {}
    void prepare (double s, int b) override { Node::prepare (s, b); for (auto& x : v) { x.on = false; if (kind == 3) x.line.assign ((size_t) (s / 8) + 16, 0.f); } }
    void reset() override { for (auto& x : v) x.on = false; lfo = 0; }
    float P (int i) const { return cur[i]; }
    static float coef (double t, double sr) { return (float) std::exp (-1.0 / jmax (1.0, t * sr)); }

    void kill (Voice& x, double t = .006) { if (x.on) { x.dying = true; x.held = false; x.relMul = coef (t, sr); } }
    void release (int note)
    {
        if ((kind == 0 && dk != 1) || (kind == 4 && P (4) < .5f)) return;
        float r = kind == 0 ? .06f : kind == 1 ? P (15) : kind == 2 ? P (7) : kind == 3 ? P (3) : P (6);
        for (auto& x : v) if (x.on && x.held && x.note == note) { x.held = false; x.dying = true; x.relMul = coef (r / 4, sr); }
    }
    void start (int note, float vel)
    {
        latch(); bool single = mono.load() || (kind == 0 && dk == 1);
        if (single) for (auto& x : v) if (x.on) kill (x);
        Voice* q = nullptr; for (auto& x : v) if (! x.on) { q = &x; break; } if (! q) { q = &v[0]; for (auto& x : v) if (x.order < q->order) q = &x; }
        auto& x = *q; x.on = x.held = true; x.dying = false; x.rel = x.relMul = 1; x.note = note; x.vel = vel; x.age = 0; x.order = ++clock; x.f1.clear(); x.f2.clear(); x.s1[0] = x.s1[1] = x.s2[0] = x.s2[1] = 0; x.nz.s = seed.s = seed.s * 1664525u + 1013904223u; x.life = std::numeric_limits<int>::max(); for (auto& p : x.ph) p = 0;
        if (kind == 0) drumStart (x);
        else if (kind == 1) { x.target = mtof (note); x.freq = P (19) > .001f && lastFreq > 0 ? lastFreq : x.target; lastFreq = x.target; x.amp = 0; x.fe = 1; if (P (5) > 1.5f) for (auto& p : x.ph) p = .5f + .5f * x.nz(); for (auto& p : x.ph) if (p >= 1) p = 0; }
        else if (kind == 2) { x.freq = mtof (note); x.amp = 0; x.ie = 1; }
        else if (kind == 3) pluckStart (x);
        else { auto* s = smp.load(); if (! s || s->buf.getNumSamples() < 2) { x.on = false; return; } x.pos = P (1) * s->buf.getNumSamples(); x.f1.set (Biquad::lp, P (7), 0, 0, sr); x.g = P (5); }
    }
    void drumStart (Voice& x)
    {
        const float r = std::pow (2.f, ((float) x.note - 60 + P (0)) / 12), D = P (1), T = P (2), vl = x.vel; auto& a = x.f1; auto& b = x.f2; const double S = sr;
        switch (dk)
        {
            case 0: x.e1.go (vl, .38 * D, S); x.sw.go ((150 + 160 * T) * r, 48 * r, .085, S); x.e2.go (vl * .5f * T, .018, S); a.set (Biquad::bp, 2800, 1, 0, S); break;
            case 1: { float f = mtof (x.note - 24 + P (0)); x.e1.go (vl * .95f, 1.1 * D, S, .003); x.sw.go (f * (2 + T * 2), f, .05, S); break; }
            case 2: x.e1.go (vl * .6f, .13 * D, S); x.sw.go (320 * r, 185 * r, .04, S); x.e2.go (vl * .75f, .2 * D, S); a.set (Biquad::hp, 900 + 2600 * T, 0, 0, S); break;
            case 3: x.e1.go (vl * 1.4f, .22 * D, S); a.set (Biquad::bp, (900 + 900 * T) * r, .9, 0, S); break;
            case 4: case 5: case 12: { float len = dk == 4 ? .055f : dk == 5 ? .36f : 1.7f; x.e1.go (vl * (dk == 12 ? .4f : .42f), len * D, S); a.set (Biquad::hp, (dk == 12 ? 3200 : 6000 + 3000 * T) * std::sqrt (r), 0, 0, S); break; }
            case 6: case 10: { float f = dk == 10 ? 95.f : 260.f; x.e1.go (vl * .8f, (dk == 10 ? .4 : .16) * D, S); x.sw.go (f * 1.8f * r, f * r, .06, S); x.e2.go (vl * .3f * T, .03, S); a.set (Biquad::bp, 1800, 1, 0, S); break; }
            case 7: x.e1.go (vl * .5f, .035 * D, S); break;
            case 8: x.e1.go (vl * 1.3f, .07 * D, S); a.set (Biquad::bp, (1700 + 1500 * T) * r, 3, 0, S); break;
            case 9: x.e1.go (vl * .4f, .07 * D, S, .022); a.set (Biquad::bp, (5000 + 4000 * T) * r, 1.2, 0, S); break;
            default: x.e1.go (vl * .55f, .32 * D, S); a.set (Biquad::bp, 1100 * r + 900 * T, 1.2, 0, S); break;
        }
        ignoreUnused (b); x.k0 = r; x.g = P (3);
    }
    float osc (Voice& x, int i, float f, int w) { float dt = jmin (.45f, f / (float) sr), y = wave (w, x.ph[i], dt); x.ph[i] += dt; if (x.ph[i] >= 1) x.ph[i] -= 1; return y; }
    float drumSample (Voice& x)
    {
        float y = 0, r = x.k0; const float t = (float) x.age / (float) sr;
        switch (dk)
        {
            case 0: y = osc (x, 0, x.sw.next(), 0) * x.e1.next() + x.f1.run (x.nz()) * x.e2.next(); break;
            case 1: y = osc (x, 0, x.sw.next(), 0) * x.e1.next(); break;
            case 2: y = osc (x, 0, x.sw.next(), 1) * x.e1.next() + x.f1.run (x.nz()) * x.e2.next(); break;
            case 3: { float g; if (t < .033f) { float u = std::fmod (t, .011f); g = u < .01f ? x.vel * 1.5f * std::pow (.1667f, u / .01f) : x.vel * .25f; } else g = x.e1.next(); y = x.f1.run (x.nz()) * g; break; }
            case 4: case 5: case 12: { float m = osc (x, 0, 2121 * r, 3) + osc (x, 1, 3333 * r, 3) + osc (x, 2, 4747 * r, 3) + osc (x, 3, 6161 * r, 3); y = x.f1.run (x.nz() + m * .11f) * x.e1.next(); break; }
            case 6: case 10: y = osc (x, 0, x.sw.next(), 0) * x.e1.next() + x.f1.run (x.nz()) * x.e2.next(); break;
            case 7: y = (osc (x, 0, 1650 * r, 1) + osc (x, 1, 480 * r, 3)) * x.e1.next(); break;
            case 8: case 9: y = x.f1.run (x.nz()) * x.e1.next(); break;
            default: y = x.f1.run (osc (x, 0, 562 * r, 3) + osc (x, 1, 845 * r, 3)) * x.e1.next(); break;
        }
        if (x.e1.done() && x.e2.done() && t > .04f) x.on = false;
        if (dk == 1) y = drive (y, .03f + x.g * .5f) * (1 - x.g * .3f); else if (x.g > 0) y = drive (y, x.g * .5f) * (1 - x.g * .3f);
        return y;
    }
    void pluckStart (Voice& x)
    {
        const float f = mtof (x.note); const double per = sr / f; x.N = jlimit (2, (int) x.line.size() - 1, (int) std::floor (per - .5)); double fr = jlimit (0.0, 1.0, per - .5 - x.N); x.c = (float) ((1 - fr) / (1 + fr));
        float lp = 0, mx = .001f; for (int i = 0; i < x.N; ++i) { lp += (x.nz() - lp) * P (1); x.line[(size_t) i] = lp; mx = jmax (mx, std::abs (lp)); }
        x.norm = .8f / mx * .75f; const float t60 = .25f + P (0) * 4; x.g = std::pow (.001f, 1 / (f * t60)); x.p = 0; x.prev = x.ap = x.apx = 0; x.life = (int) (sr * t60 * 1.2); x.f1.set (Biquad::peak, 210, 1, P (2) * 12, sr);
    }
    bool process (AudioBuffer<float>& b, int n, const std::vector<Ev>* evs, const PlayCtx&) override
    {
        latch(); b.clear (0, n); int at = 0; bool any = false; auto run = [&] (int to) { for (auto& x : v) if (x.on) { any = true; render (x, b, at, to - at); } if (kind == 1) { lfo += (float) (to - at) * P (16) / (float) sr; lfo -= std::floor (lfo); } at = to; };
        if (evs) for (auto& e : *evs)
        {
            int o = jlimit (0, n, e.off); if (o > at) run (o);
            if (e.type == evOn) start (e.note, e.vel); else if (e.type == evOff) release (e.note); else if (e.type == evChoke || e.type == evKill) for (auto& x : v) kill (x);
            else if (e.type == evRaw && (e.raw[0] & 0xf0) == 0xb0 && (e.raw[1] == 123 || e.raw[1] == 120)) for (auto& x : v) kill (x, .03);
        }
        if (at < n) run (n); return any;
    }
    void render (Voice& x, AudioBuffer<float>& b, int o, int n)
    {
        float *L = b.getWritePointer (0, o), *R = b.getWritePointer (1, o); const float fs = (float) sr;
        auto fin = [&] { if (x.dying) { x.rel *= x.relMul; if (x.rel < .0015f) { x.on = false; return false; } } ++x.age; return x.on; };
        if (kind == 0) { for (int i = 0; i < n; ++i) { float y = drumSample (x) * x.rel; L[i] += y; R[i] += y; if (! fin()) return; } }
        else if (kind == 1)
        {
            const int w1 = roundToInt (P (0)), w2 = roundToInt (P (1)), uni = jlimit (1, 7, roundToInt (P (5))); const float mix = P (2), semi = std::pow (2.f, std::round (P (3)) / 12), det = P (4), sub = P (6), noise = P (7) * .5f, k = 1 / std::pow (10.f, P (9) / 20), g1 = (1 - mix) / std::sqrt ((float) uni), g2 = mix / std::sqrt ((float) uni);
            const float pk = x.vel * .3f, atk = 1 / jmax (1.f, P (12) * fs), dec = coef (P (13) / 3, sr), sus = P (14), fdec = coef (P (11) / 3, sr), glide = P (19) > .001f ? 1 - coef (P (19) * .12, sr) : 1; const float top = jlimit (60.f, 19000.f, P (8) * std::pow (2.f, P (10) * 6));
            float r1[7], r2[7], pl[7], pr[7]; for (int u = 0; u < uni; ++u) { float s = uni > 1 ? (float) u / (float) (uni - 1) * 2 - 1 : 0; r1[u] = std::pow (2.f, s * det / 1200); r2[u] = std::pow (2.f, (s * det + (uni > 1 ? 4 : det)) / 1200) * semi; float a = (s * .8f + 1) * MathConstants<float>::pi / 4; pl[u] = uni > 1 ? std::cos (a) * 1.414f : 1; pr[u] = uni > 1 ? std::sin (a) * 1.414f : 1; }
            float a1 = 0, a2 = 0, a3 = 0, vib = 1; float lp = lfo;
            for (int i = 0; i < n; ++i)
            {
                if ((i & 15) == 0)
                {
                    float s = std::sin (kTwoPi * lp); lp += 16 * P (16) / fs; vib = P (18) > 0 ? std::pow (2.f, s * P (18) * 60 / 1200) : 1;
                    float fc = (P (8) + (top - P (8)) * x.fe) * (P (17) > 0 ? std::pow (2.f, s * P (17) * 2) : 1); float g = std::tan (MathConstants<float>::pi * jlimit (20.f, fs * .45f, fc) / fs); a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
                }
                x.freq += (x.target - x.freq) * glide; float f = x.freq * vib, l = 0, r = 0;
                for (int u = 0; u < uni; ++u) { float y = (g1 > .004f ? g1 * osc (x, u, f * r1[u], w1) : 0) + (g2 > .004f ? g2 * osc (x, 7 + u, f * r2[u], w2) : 0); l += y * pl[u]; r += y * pr[u]; }
                if (sub > 0) { float y = sub * osc (x, 14, f * .5f, 0); l += y; r += y; } if (noise > 0) { float y = noise * x.nz(); l += y; r += y; }
                float in[2] { l, r }; for (int c = 0; c < 2; ++c) { float v3 = in[c] - x.s2[c], v1 = a1 * x.s1[c] + a2 * v3, v2 = x.s2[c] + a2 * x.s1[c] + a3 * v3; x.s1[c] = 2 * v1 - x.s1[c]; x.s2[c] = 2 * v2 - x.s2[c]; in[c] = v2; }
                if ((float) x.age * atk < 1) x.amp = (float) x.age * atk; else x.amp = sus + (x.amp - sus) * dec; x.fe *= fdec; if (sus < .001f && (float) x.age * atk > 1 && x.amp < .0005f) { x.on = false; return; }
                float a = x.amp * pk * x.rel; L[i] += in[0] * a; R[i] += in[1] * a; if (! fin()) return;
            }
        }
        else if (kind == 2)
        {
            const float pk = x.vel * .42f, atk = 1 / jmax (1.f, P (4) * fs), dec = coef (P (5) / 3, sr), sus = P (6), id = coef (P (2) / 2, sr), I = x.freq * P (1) * (.4f + .6f * x.vel), fm = jmin (.45f, x.freq * P (0) / fs), trem = P (3) * .5f;
            for (int i = 0; i < n; ++i)
            {
                float m = std::sin (kTwoPi * x.ph[1]); x.ph[1] += fm; if (x.ph[1] >= 1) x.ph[1] -= 1; float y = std::sin (kTwoPi * x.ph[0]); x.ph[0] += (x.freq + m * I * (.12f + .88f * x.ie)) / fs; x.ph[0] -= std::floor (x.ph[0]); x.ie *= id;
                if ((float) x.age * atk < 1) x.amp = (float) x.age * atk; else x.amp = sus + (x.amp - sus) * dec; if (sus < .001f && (float) x.age * atk > 1 && x.amp < .0005f) { x.on = false; return; }
                float a = x.amp * pk * x.rel; if (trem > 0) a *= 1 + trem * std::sin (kTwoPi * 5.2f * (float) x.age / fs); y *= a; L[i] += y; R[i] += y; if (! fin()) return;
            }
        }
        else if (kind == 3)
        {
            for (int i = 0; i < n; ++i) { float s = x.line[(size_t) x.p], avg = (s + x.prev) * .5f * x.g; x.prev = s; x.ap = x.c * avg + x.apx - x.c * x.ap; x.apx = avg; x.line[(size_t) x.p] = x.ap; if (++x.p >= x.N) x.p = 0; float y = x.f1.run (s * x.norm * x.vel) * x.rel; L[i] += y; R[i] += y; if (x.age > x.life) { x.on = false; return; } if (! fin()) return; }
        }
        else
        {
            auto* s = smp.load(); if (! s) { x.on = false; return; } const int len = s->buf.getNumSamples(), chs = s->buf.getNumChannels(); const double a = P (1) * len, e = jmax (a + 8, (double) P (2) * len), step = std::pow (2.0, (x.note - 60 + P (0)) / 12.0) * s->sr / sr; const bool rev = P (3) >= .5f; const float atk = 1 / jmax (1.f, x.g * fs);
            for (int i = 0; i < n; ++i)
            {
                if (x.pos >= e || x.pos >= len) { x.on = false; return; } int k = (int) x.pos; float f = (float) (x.pos - k); float y[2]; for (int c = 0; c < 2; ++c) { auto* d = s->buf.getReadPointer (jmin (c, chs - 1)); auto g = [&] (int j) { j = jlimit (0, len - 1, j); return d[rev ? len - 1 - j : j]; }; float A = g (k - 1), B = g (k), C = g (k + 1), D = g (k + 2); y[c] = B + .5f * f * (C - A + f * (2 * A - 5 * B + 4 * C - D + f * (3 * (B - C) + D - A))); }
                float am = x.vel * x.rel * jmin (1.f, (float) x.age * atk) * jmin (1.f, (float) ((e - x.pos) / (step * fs * .004))); if (P (7) < 19000) { y[0] = x.f1.run (y[0], 0); y[1] = x.f1.run (y[1], 1); } L[i] += y[0] * am; R[i] += y[1] * am; x.pos += step; if (! fin()) return;
            }
        }
    }
};

//==============================================================================  Эффекты
struct Fxb : Node
{
    int k; Biquad f[4]; AudioBuffer<float> d1, d2; int w = 0; float ph = 0, env = 1, tm = 0, last = -1; static constexpr int L8 = 8; std::vector<float> ln[L8]; int lp[L8] {}; float ls[L8] {}; int pre = 0;
    Fxb (const TypeDef& d, int kk) : Node (d), k (kk) {}
    void prepare (double s, int b) override
    {
        Node::prepare (s, b); if (k == 3) d1.setSize (2, (int) (s * 4) + 8); if (k == 6) d1.setSize (2, (int) (s * .1) + 8); if (k == 9) d1.setSize (2, la() + 1);
        if (k == 2) { static const float ms[] { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.7f }; for (int i = 0; i < L8; ++i) ln[i].assign ((size_t) (ms[i] * s / 1000), 0.f); } reset();
    }
    int la() const { return (int) (sr * .002); }
    int latency() const override { return k == 9 ? la() : 0; }
    void reset() override { for (auto& x : f) x.clear(); d1.clear(); d2.clear(); w = 0; env = 1; tm = k == 9 ? 1.f : 0.f; for (int i = 0; i < L8; ++i) { std::fill (ln[i].begin(), ln[i].end(), 0.f); lp[i] = 0; ls[i] = 0; } }
    static float dryG (float m) { return jmin (1.f, 2 - 2 * m); } static float wetG (float m) { return jmin (1.f, 2 * m); }
    float rd (int c, float back) const { int N = d1.getNumSamples(); float p = (float) w - back; while (p < 0) p += (float) N; int i = (int) p; float fr = p - (float) i; auto* d = d1.getReadPointer (c); return d[i % N] + (d[(i + 1) % N] - d[i % N]) * fr; }
    bool process (AudioBuffer<float>& b, int n, const std::vector<Ev>*, const PlayCtx& cx) override
    {
        latch(); auto P = [this] (int i) { return cur[i]; }; float* a[2] { b.getWritePointer (0), b.getWritePointer (1) }; const float fs = (float) sr;
        switch (k)
        {
            case 0: f[0].set (Biquad::lowShelf, 120, 0, P (0), sr); f[1].set (Biquad::peak, P (2), .9, P (1), sr); f[2].set (Biquad::highShelf, 6000, 0, P (3), sr); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) a[c][i] = f[2].run (f[1].run (f[0].run (a[c][i], c), c), c); break;
            case 1:
            {
                const float T = P (0), R = 1 - 1 / P (1), at = 1 - std::exp (-1 / (P (2) * fs)), rl = 1 - std::exp (-1 / (P (3) * fs)), mk = std::pow (10.f, (P (4) - T * R * .45f) / 20);
                for (int i = 0; i < n; ++i) { float x = jmax (std::abs (a[0][i]), std::abs (a[1][i])), db = 20 * std::log10 (x + 1e-6f), o = db - T, red = o <= -6 ? 0 : o < 6 ? (o + 6) * (o + 6) / 24 * R : o * R; tm += (red - tm) * (red > tm ? at : rl); float g = std::pow (10.f, -tm / 20) * mk; a[0][i] *= g; a[1][i] *= g; } break;
            }
            case 2:
            {
                f[0].set (Biquad::hp, P (1), 0, 0, sr); float fb[L8]; for (int j = 0; j < L8; ++j) fb[j] = std::pow (.001f, (float) ln[j].size() / (P (0) * fs)); const float dg = dryG (P (2)), wg = wetG (P (2)) * .5f / std::sqrt (.4f + P (0) * .6f), damp = .35f;
                for (int i = 0; i < n; ++i)
                {
                    float l = f[0].run (a[0][i], 0), r = f[0].run (a[1][i], 1), o[L8], s = 0; for (int j = 0; j < L8; ++j) { float y = ln[j][(size_t) lp[j]]; ls[j] += (y - ls[j]) * (1 - damp); o[j] = ls[j] * fb[j]; s += o[j]; } s *= 2.f / L8;
                    float wl = 0, wr = 0; for (int j = 0; j < L8; ++j) { ln[j][(size_t) lp[j]] = (j & 1 ? r : l) + o[j] - s + 1e-20f; if (++lp[j] >= (int) ln[j].size()) lp[j] = 0; float y = o[j] * (j & 2 ? -1.f : 1.f); (j & 1 ? wr : wl) += y; }
                    a[0][i] = a[0][i] * dg + wl * wg * 1.6f; a[1][i] = a[1][i] * dg + wr * wg * 1.6f;
                } break;
            }
            case 3:
            {
                float t = jmin (3.9f * fs, (float) (std::round (P (0)) * cx.sps)); if (last < 0) last = t; f[0].set (Biquad::lp, P (2), 0, 0, sr); const float dg = dryG (P (3)), wg = wetG (P (3)); int N = d1.getNumSamples();
                for (int i = 0; i < n; ++i) { last += (t - last) * .0005f; float l = rd (0, last), r = rd (1, last), in = (a[0][i] + a[1][i]) * .5f; d1.setSample (0, w, in + r * P (1)); d1.setSample (1, w, f[0].run (l)); if (++w >= N) w = 0; a[0][i] = a[0][i] * dg + l * wg; a[1][i] = a[1][i] * dg + r * wg; } break;
            }
            case 4:
            {
                f[0].set (Biquad::lp, P (1), 0, 0, sr); const float q = 1 / std::sqrt (1 + P (0) * 24), dg = dryG (P (2)), wg = wetG (P (2)), g = 1 + P (0) * 24, nm = 1 / std::tanh (g);
                for (int c = 0; c < 2; ++c) { float pv = ls[c]; for (int i = 0; i < n; ++i) { float x = a[c][i], y = .5f * (std::tanh ((x + pv) * .5f * g) + std::tanh (x * g)) * nm; pv = x; a[c][i] = x * dg + f[0].run (y, c) * q * wg; } ls[c] = pv; } break;
            }
            case 5:
                for (int i = 0; i < n; i += 16) { ph += 16 * P (3) / fs; ph -= std::floor (ph); double fc = P (1) * std::pow (2.0, std::sin (kTwoPi * ph) * P (4) * 2); int t = roundToInt (P (0)); f[0].set (t == 0 ? Biquad::lp : t == 1 ? Biquad::hp : Biquad::bp, fc, t == 2 ? jmax (.3f, P (2)) : P (2), 0, sr); for (int c = 0; c < 2; ++c) for (int j = i; j < jmin (n, i + 16); ++j) a[c][j] = f[0].run (a[c][j], c); } break;
            case 6:
            {
                const float dg = dryG (P (2)), wg = wetG (P (2)); int N = d1.getNumSamples();
                for (int i = 0; i < n; ++i) { float in = (a[0][i] + a[1][i]) * .5f; d1.setSample (0, w, in); d1.setSample (1, w, in); ph += P (0) / fs; if (ph >= 1) ph -= 1; float l = rd (0, fs * (.018f + P (1) * .007f * std::sin (kTwoPi * ph))), r = rd (1, fs * (.024f - P (1) * .007f * std::sin (kTwoPi * ph * 1.f + 1.3f))); if (++w >= N) w = 0; a[0][i] = a[0][i] * dg + l * wg; a[1][i] = a[1][i] * dg + r * wg; } break;
            }
            case 7: { const float q = std::pow (2.f, std::round (P (0)) - 1), dg = dryG (P (2)), wg = wetG (P (2)); f[0].set (Biquad::lp, P (1), 0, 0, sr); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) a[c][i] = a[c][i] * dg + f[0].run (std::round (a[c][i] * q) / q, c) * wg; break; }
            case 8:
                for (int i = 0; i < n; ++i) { float g = 1; if (cx.playing) { double p = std::fmod (cx.pos + i / cx.sps, 4.0) / (3.9 * P (1)); g = p < 1 ? 1 - P (0) * (1 - (float) p) : 1; } env += (g - env) * (1 - std::exp (-1 / (.002f * fs))); a[0][i] *= env; a[1][i] *= env; } break;
            case 9:
            {
                const float g = std::pow (10.f, P (0) / 20), ce = std::pow (10.f, P (1) / 20), rl = 1 - std::exp (-1 / (P (2) * fs)), at = 1 - std::exp (-4.f / (float) la()); int N = la();
                for (int i = 0; i < n; ++i) { float l = a[0][i] * g, r = a[1][i] * g, pk = jmax (std::abs (l), std::abs (r)), t = pk > ce ? ce / pk : 1; if (t <= tm) { tm = t; pre = N; } else if (--pre <= 0) tm = t; env += (tm - env) * (tm < env ? at : rl); float ol = d1.getSample (0, w), orr = d1.getSample (1, w); d1.setSample (0, w, l); d1.setSample (1, w, r); if (++w >= N) w = 0; a[0][i] = jlimit (-ce, ce, ol * env); a[1][i] = jlimit (-ce, ce, orr * env); } break;
            }
            case 10: { f[0].set (Biquad::hp, P (1), 0, 0, sr); for (int i = 0; i < n; ++i) { float m = (a[0][i] + a[1][i]) * .5f, s = f[0].run ((a[0][i] - a[1][i]) * .5f) * P (0); a[0][i] = m + s; a[1][i] = m - s; } break; }
            default: break;
        }
        return true;
    }
};
}
Node::Ptr makeInstrument (const String& type, const String& kind)
{
    auto& t = instTypes(); for (int i = 0; i < 5; ++i) if (type == t[(size_t) i].id) return new Builtin (t[(size_t) i], i, jmax (0, drumIndex (kind))); return nullptr;
}
Node::Ptr makeEffect (const String& type) { auto& t = fxTypes(); for (int i = 0; i < 11; ++i) if (type == t[(size_t) i].id) return new Fxb (t[(size_t) i], i); return nullptr; }
