// Efeitos da pedaleira de contrabaixo. Tudo em float, sem alocação na thread de áudio.
#pragma once
#include <cmath>
#include <cstring>
#include <vector>
#include <complex>
#include <algorithm>
#include <string>

namespace fx {

constexpr float kPi = 3.14159265358979f;
constexpr int kMaxBlock = 4096;

inline float dbToGain(float db) { return std::pow(10.f, db / 20.f); }
inline float gainToDb(float g) { return 20.f * std::log10(std::max(g, 1e-9f)); }
/** Saturação suave só acima de 0.7 (deixa o sinal normal intacto). */
inline float softSat(float x) {
    const float a = std::fabs(x);
    if (a <= 0.7f) return x;
    const float y = 0.7f + 0.5f * std::tanh((a - 0.7f) / 0.5f);
    return x < 0 ? -y : y;
}
inline float msCoef(float ms, float sr) { return std::exp(-1.f / std::max(ms * 0.001f * sr, 1.f)); }

// ------------------------------------------------------------------ biquad

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    bool active = true;
    void set(float nb0, float nb1, float nb2, float a0, float na1, float na2) {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0; active = true;
    }
    void bypass() { b0 = 1; b1 = b2 = a1 = a2 = 0; active = false; }
    void lowPass(float sr, float f, float q = 0.7071f) {
        f = std::min(f, sr * 0.45f);
        float w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass(float sr, float f, float q = 0.7071f) {
        f = std::min(f, sr * 0.45f);
        float w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak(float sr, float f, float q, float db) {
        if (std::fabs(db) < 0.05f) { bypass(); return; }
        f = std::min(f, sr * 0.45f);
        float A = std::pow(10.f, db / 40.f), w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf(float sr, float f, float db) {
        if (std::fabs(db) < 0.05f) { bypass(); return; }
        float A = std::pow(10.f, db / 40.f), w = 2 * kPi * f / sr, c = std::cos(w), s = std::sin(w);
        float sa = 2 * std::sqrt(A) * s / 2 * std::sqrt(2.f);
        set(A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
            (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void highShelf(float sr, float f, float db) {
        if (std::fabs(db) < 0.05f) { bypass(); return; }
        f = std::min(f, sr * 0.45f);
        float A = std::pow(10.f, db / 40.f), w = 2 * kPi * f / sr, c = std::cos(w), s = std::sin(w);
        float sa = 2 * std::sqrt(A) * s / 2 * std::sqrt(2.f);
        set(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
            (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
    inline float run(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// ------------------------------------------------------------------ descrição dos parâmetros

enum ParamType { KNOB = 0, CHOICE = 1, TOGGLE = 2 };

struct Param {
    std::string key, name, unit;
    float min, max, def;
    ParamType type = KNOB;
    std::string choices;   // separadas por "|"
    bool log = false;
};

inline Param P(const char* k, const char* n, float mn, float mx, float d, const char* u, bool lg = false) {
    Param p; p.key = k; p.name = n; p.min = mn; p.max = mx; p.def = d; p.unit = u; p.log = lg; return p;
}
inline Param C(const char* k, const char* n, const char* choices, int d) {
    Param p; p.key = k; p.name = n; p.unit = ""; p.choices = choices; p.type = CHOICE; p.min = 0;
    p.max = (float)std::count(choices, choices + std::strlen(choices), '|'); p.def = (float)d; return p;
}
inline Param T(const char* k, const char* n, bool d) {
    Param p; p.key = k; p.name = n; p.unit = ""; p.type = TOGGLE; p.min = 0; p.max = 1; p.def = d ? 1.f : 0.f; return p;
}

// ------------------------------------------------------------------ base

struct Effect {
    virtual ~Effect() = default;
    std::string id, name;
    std::vector<Param> params;     // "level" (volume do efeito) fica em levelIdx; extras vêm depois
    std::vector<float> v;
    bool stereoOut = false;        // chorus, delay e reverb geram estéreo
    float sr = 48000.f;
    float meter = 0.f;             // medidor do efeito (redução do comp, gate fechado...)

    size_t levelIdx = 0;
    void finishParams() {
        levelIdx = params.size();
        params.push_back(P("level", "Volume", -24, 12, 0, "dB"));
        v.clear();
        for (auto& p : params) v.push_back(p.def);
    }
    /** Controles novos entram depois do Volume, para os presets antigos (lista por posição) continuarem certos. */
    void extra(const Param& p) { params.push_back(p); v.push_back(p.def); }
    float level() const { return dbToGain(v[levelIdx]); }
    virtual void prepare(float rate) { sr = rate; update(); }
    virtual void update() = 0;
    /** L e R; se !stereo, só L tem sinal (mono). Efeitos mono processam R também quando já é estéreo. */
    virtual void process(float* L, float* R, int n, bool stereo) = 0;
    virtual void reset() {}
};

// ------------------------------------------------------------------ noise gate

struct Gate : Effect {
    float env = 0, gain = 1, holdLeft = 0;
    bool open = false;
    float att = 0, rel = 0, envRel = 0, thr = 0, rangeG = 0, holdS = 0;
    Gate() {
        id = "gate"; name = "Noise Gate";
        params = { P("thresh", "Limiar", -90, -20, -60, "dB"), P("range", "Redução", -80, 0, -60, "dB"),
                   P("attack", "Ataque", 0.1f, 20, 1, "ms", true), P("hold", "Hold", 0, 500, 50, "ms"),
                   P("release", "Release", 5, 1000, 120, "ms", true) };
        finishParams();
    }
    void update() override {
        thr = dbToGain(v[0]); rangeG = dbToGain(v[1]);
        att = msCoef(v[2], sr); holdS = v[3] * 0.001f * sr; rel = msCoef(v[4], sr); envRel = msCoef(40, sr);
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const float close = thr * 0.63f;   // ~4 dB de histerese
        for (int i = 0; i < n; ++i) {
            float a = std::fabs(L[i]);
            if (stereo) a = std::max(a, std::fabs(R[i]));
            env = a > env ? a : env * envRel + a * (1 - envRel);
            if (env > thr) { open = true; holdLeft = holdS; }
            else if (env < close) { if (holdLeft > 0) holdLeft -= 1; else open = false; }
            float target = open ? 1.f : rangeG;
            float c = target > gain ? att : rel;
            gain = target + (gain - target) * c;
            L[i] *= gain; if (stereo) R[i] *= gain;
        }
        meter = 1.f - gain;   // 0 = aberto, 1 = fechado
    }
};

// ------------------------------------------------------------------ compressor

struct Compressor : Effect {
    Biquad det[2];
    float env = 0, gr = 0, rms = 0;
    float att = 0, rel = 0, thrDb = 0, ratio = 1, knee = 0, makeup = 1, blend = 1;
    Compressor() {
        id = "comp"; name = "Compressor";
        params = { C("type", "Tipo", "Limpo|Óptico|FET", 0),
                   P("thresh", "Limiar", -60, 0, -18, "dB"), P("ratio", "Razão", 1, 20, 4, ":1", true),
                   P("attack", "Ataque", 0.1f, 100, 10, "ms", true), P("release", "Release", 10, 2000, 120, "ms", true),
                   P("knee", "Knee", 0, 12, 6, "dB"), P("makeup", "Makeup", 0, 24, 4, "dB"),
                   P("blend", "Blend", 0, 100, 100, "%"), P("hpf", "Filtro detector", 20, 300, 80, "Hz", true) };
        finishParams();
    }
    void update() override {
        thrDb = v[1]; ratio = v[2]; knee = v[5]; makeup = dbToGain(v[6]); blend = v[7] / 100.f;
        att = msCoef(v[3], sr); rel = msCoef(v[4], sr);
        det[0].highPass(sr, v[8]); det[1].highPass(sr, v[8]);
    }
    inline float computeGr(float lvlDb) const {
        float over = lvlDb - thrDb;
        float slope = 1.f - 1.f / ratio;
        if (knee > 0.01f && std::fabs(over) <= knee / 2) { float t = over + knee / 2; return slope * t * t / (2 * knee); }
        return over > 0 ? slope * over : 0.f;
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const int type = (int)v[0];
        float maxGr = 0;
        for (int i = 0; i < n; ++i) {
            float dl = det[0].run(L[i]);
            float d = std::fabs(dl);
            if (stereo) d = std::max(d, std::fabs(det[1].run(R[i])));
            float lvl;
            if (type == 1) {        // óptico: média (RMS), mais suave
                rms = rms * 0.999f + d * d * 0.001f;
                lvl = std::sqrt(rms) * 1.41f;
            } else lvl = d;
            float target = computeGr(gainToDb(lvl));
            float r = rel;
            if (type == 1) r = std::pow(rel, 1.f / (1.f + gr * 0.15f));   // release mais lento com mais compressão
            gr = target > gr ? target + (gr - target) * att : target + (gr - target) * r;
            float g = dbToGain(-gr) * makeup;
            float wl = L[i] * g, wr = stereo ? R[i] * g : 0;
            if (type == 2) { wl = std::tanh(wl * 1.2f) / 1.2f; wr = std::tanh(wr * 1.2f) / 1.2f; }   // FET: cor leve
            L[i] = wl * blend + L[i] * (1 - blend);
            if (stereo) R[i] = wr * blend + R[i] * (1 - blend);
            maxGr = std::max(maxGr, gr);
        }
        meter = maxGr;   // dB de redução
    }
};

// ------------------------------------------------------------------ octaver

struct Octaver : Effect {
    Biquad pre, s1a, s1b, s2a, s2b, upHp, upLp;
    float env = 0, ff1 = 1, ff2 = 1; bool high = false;
    Octaver() {
        id = "oct"; name = "Octaver";
        params = { P("sub1", "Oitava abaixo", 0, 200, 70, "%"), P("sub2", "2 oitavas abaixo", 0, 200, 0, "%"),
                   P("up", "Oitava acima", 0, 200, 0, "%"), P("dry", "Sinal original", 0, 100, 100, "%"),
                   P("subtone", "Tom do sub", 60, 1000, 250, "Hz", true), P("track", "Tracking", 80, 1000, 300, "Hz", true) };
        finishParams();
    }
    void update() override {
        pre.lowPass(sr, v[5], 0.9f);
        s1a.lowPass(sr, v[4]); s1b.lowPass(sr, v[4]); s2a.lowPass(sr, v[4] * 0.6f); s2b.lowPass(sr, v[4] * 0.6f);
        upHp.highPass(sr, 40); upLp.lowPass(sr, 3000);
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const float g1 = v[0] / 100.f * 1.6f, g2 = v[1] / 100.f * 1.6f, gu = v[2] / 100.f * 1.5f, gd = v[3] / 100.f;
        const float eAtt = msCoef(2, sr), eRel = msCoef(60, sr);
        for (int i = 0; i < n; ++i) {
            float x = stereo ? (L[i] + R[i]) * 0.5f : L[i];
            float p = pre.run(x);
            float a = std::fabs(x);
            env = a > env ? a + (env - a) * eAtt : a + (env - a) * eRel;
            float hyst = env * 0.12f + 1e-4f;
            if (!high && p > hyst) { high = true; ff1 = -ff1; if (ff1 > 0) ff2 = -ff2; }
            else if (high && p < -hyst) high = false;
            float s1 = s1b.run(s1a.run(ff1 * env));
            float s2 = s2b.run(s2a.run(ff2 * env));
            float u = upLp.run(upHp.run(std::fabs(p) * 2.f));
            float wet = s1 * g1 + s2 * g2 + u * gu;
            L[i] = L[i] * gd + wet;
            if (stereo) R[i] = R[i] * gd + wet;
        }
    }
};

// ------------------------------------------------------------------ overdrive / bass drive / fuzz

struct Drive : Effect {
    Biquad lowcut[2], tone[2], tone2[2];
    Drive() {
        id = "drive"; name = "Overdrive";
        params = { C("type", "Tipo", "Overdrive|Bass Drive|Fuzz", 0),
                   P("gain", "Ganho", 0, 150, 40, "%"), P("tone", "Tom", 500, 8000, 3000, "Hz", true),
                   P("blend", "Blend", 0, 100, 60, "%"), P("lowcut", "Graves limpos", 20, 500, 150, "Hz", true) };
        finishParams();
    }
    void update() override {
        for (int c = 0; c < 2; ++c) { lowcut[c].highPass(sr, v[4]); tone[c].lowPass(sr, v[2]); tone2[c].lowPass(sr, v[2] * 1.5f); }
    }
    inline float shape(float x, int type, float k) const {
        switch (type) {
            case 0: return std::tanh(k * x);
            case 1: return x > 0 ? std::tanh(k * x) : std::tanh(k * 0.75f * x) * 1.15f;   // assimétrico, mais "valvulado"
            default: { float y = k * 2.5f * x + 0.08f; y = y / (1 + std::fabs(y)); return std::clamp(y * 1.6f, -0.9f, 0.9f); }
        }
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const int type = (int)v[0];
        const float k = 1.f + std::pow(v[1] / 100.f, 2.f) * 60.f;   // 150% ≈ 136x
        const float bl = v[3] / 100.f;
        const float wetGain = 0.7f;
        for (int c = 0; c < (stereo ? 2 : 1); ++c) {
            float* b = c ? R : L;
            for (int i = 0; i < n; ++i) {
                float x = b[i];
                float d = tone2[c].run(tone[c].run(shape(lowcut[c].run(x), type, k))) * wetGain;
                b[i] = x * (1 - bl) + d * bl;
            }
        }
    }
};

// ------------------------------------------------------------------ EQ paramétrico de 5 bandas

struct Equalizer : Effect {
    Biquad band[2][5], hp[2], lp[2];
    Equalizer() {
        id = "eq"; name = "Equalizador";
        const float fd[5] = {60, 250, 800, 2500, 6000};
        const char* nm[5] = {"Grave", "Médio-grave", "Médio", "Médio-agudo", "Agudo"};
        for (int b = 0; b < 5; ++b) {
            std::string k = "b" + std::to_string(b + 1);
            params.push_back(P((k + "f").c_str(), (std::string(nm[b]) + " freq").c_str(), 30, 12000, fd[b], "Hz", true));
            params.push_back(P((k + "g").c_str(), (std::string(nm[b]) + " ganho").c_str(), -15, 15, 0, "dB"));
            params.push_back(P((k + "q").c_str(), (std::string(nm[b]) + " largura").c_str(), 0.3f, 4, 0.8f, "Q", true));
        }
        params.push_back(P("hpf", "Corte de graves", 20, 300, 20, "Hz", true));
        params.push_back(P("lpf", "Corte de agudos", 2000, 20000, 20000, "Hz", true));
        finishParams();
    }
    void update() override {
        for (int c = 0; c < 2; ++c) {
            band[c][0].lowShelf(sr, v[0], v[1]);
            for (int b = 1; b < 4; ++b) band[c][b].peak(sr, v[b * 3], v[b * 3 + 2], v[b * 3 + 1]);
            band[c][4].highShelf(sr, v[12], v[13]);
            if (v[15] > 21) hp[c].highPass(sr, v[15]); else hp[c].bypass();
            if (v[16] < 19900) lp[c].lowPass(sr, v[16]); else lp[c].bypass();
        }
    }
    void process(float* L, float* R, int n, bool stereo) override {
        for (int c = 0; c < (stereo ? 2 : 1); ++c) {
            float* b = c ? R : L;
            for (int i = 0; i < n; ++i) {
                float x = b[i];
                if (hp[c].active) x = hp[c].run(x);
                for (auto& f : band[c]) if (f.active) x = f.run(x);
                if (lp[c].active) x = lp[c].run(x);
                b[i] = x;
            }
        }
    }
};

// ------------------------------------------------------------------ preamp / amplificador

struct Amp : Effect {
    Biquad voice[2][3], bass[2], mid[2], treble[2], presence[2];
    Amp() {
        id = "amp"; name = "Preamp / Amp";
        params = { C("model", "Modelo", "Vintage|Moderno|Valvulado", 0),
                   P("gain", "Ganho", 0, 100, 30, "%"), P("bass", "Grave", -12, 12, 0, "dB"),
                   P("mid", "Médio", -12, 12, 0, "dB"), P("midf", "Freq. do médio", 200, 2000, 500, "Hz", true),
                   P("treble", "Agudo", -12, 12, 0, "dB"), P("presence", "Presença", -12, 12, 0, "dB") };
        finishParams();
    }
    void update() override {
        const int m = (int)v[0];
        for (int c = 0; c < 2; ++c) {
            if (m == 0) { voice[c][0].peak(sr, 700, 0.7f, 2.5f); voice[c][1].lowPass(sr, 6000); voice[c][2].lowShelf(sr, 90, 1.5f); }
            else if (m == 1) { voice[c][0].peak(sr, 500, 0.6f, -3.5f); voice[c][1].highShelf(sr, 3000, 3.f); voice[c][2].lowShelf(sr, 70, 2.f); }
            else { voice[c][0].peak(sr, 1200, 0.8f, 1.5f); voice[c][1].lowPass(sr, 4800); voice[c][2].lowShelf(sr, 120, 2.5f); }
            bass[c].lowShelf(sr, 100, v[2]);
            mid[c].peak(sr, v[4], 0.7f, v[3]);
            treble[c].highShelf(sr, 2500, v[5]);
            presence[c].peak(sr, 5000, 1.f, v[6]);
        }
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const int m = (int)v[0];
        const float k = 1.f + std::pow(v[1] / 100.f, 2.f) * (m == 1 ? 20.f : 12.f);
        const float norm = 1.f / std::tanh(k * 0.5f) * 0.5f;
        for (int c = 0; c < (stereo ? 2 : 1); ++c) {
            float* b = c ? R : L;
            for (int i = 0; i < n; ++i) {
                float x = b[i];
                for (auto& f : voice[c]) if (f.active) x = f.run(x);
                float y;
                if (m == 2) { float t = k * x + 0.1f; y = (t / (1 + std::fabs(t)) - 0.0909f) * 1.2f; }   // valvulado: assimétrico
                else y = std::tanh(k * x) * norm;
                if (bass[c].active) y = bass[c].run(y);
                if (mid[c].active) y = mid[c].run(y);
                if (treble[c].active) y = treble[c].run(y);
                if (presence[c].active) y = presence[c].run(y);
                b[i] = y;
            }
        }
    }
};

// ------------------------------------------------------------------ convolução (IR) por partições

struct FFT128 {
    static constexpr int N = 128;
    std::complex<float> tw[N / 2];
    int rev[N];
    FFT128() {
        for (int i = 0; i < N / 2; ++i) tw[i] = std::polar(1.f, -2 * kPi * i / N);
        for (int i = 0; i < N; ++i) { int r = 0; for (int b = 0; b < 7; ++b) if (i & (1 << b)) r |= 1 << (6 - b); rev[i] = r; }
    }
    void run(std::complex<float>* a, bool inverse) const {
        for (int i = 0; i < N; ++i) if (i < rev[i]) std::swap(a[i], a[rev[i]]);
        for (int len = 2; len <= N; len <<= 1) {
            int step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < len / 2; ++j) {
                    std::complex<float> w = inverse ? std::conj(tw[j * step]) : tw[j * step];
                    std::complex<float> u = a[i + j], t = w * a[i + j + len / 2];
                    a[i + j] = u + t; a[i + j + len / 2] = u - t;
                }
        }
        if (inverse) for (int i = 0; i < N; ++i) a[i] /= (float)N;
    }
};

/** Overlap-save com blocos de 64 amostras (latência extra de 64 amostras só quando o IR está ligado). */
struct Convolver {
    static constexpr int B = 64, N = 128;
    FFT128 fft;
    std::vector<std::vector<std::complex<float>>> H;   // espectro de cada partição
    std::vector<std::vector<std::complex<float>>> X;   // linha de atraso no domínio da frequência
    int parts = 0, pos = 0, fill = 0;
    float in[N] = {0}, outBlock[B] = {0};
    std::complex<float> acc[N];

    void setIR(const std::vector<float>& ir) {
        parts = std::max(1, (int)((ir.size() + B - 1) / B));
        H.assign(parts, std::vector<std::complex<float>>(N));
        X.assign(parts, std::vector<std::complex<float>>(N));
        for (int p = 0; p < parts; ++p) {
            std::complex<float> t[N];
            for (int i = 0; i < N; ++i) { size_t idx = (size_t)p * B + i; t[i] = (i < B && idx < ir.size()) ? ir[idx] : 0.f; }
            fft.run(t, false);
            std::copy(t, t + N, H[p].begin());
        }
        pos = 0; fill = 0;
        std::memset(in, 0, sizeof(in)); std::memset(outBlock, 0, sizeof(outBlock));
    }
    bool ready() const { return !H.empty(); }
    inline float run(float x) {
        float y = outBlock[fill];
        in[B + fill] = x;
        if (++fill == B) {
            fill = 0;
            std::complex<float> t[N];
            for (int i = 0; i < N; ++i) t[i] = in[i];
            fft.run(t, false);
            pos = (pos + parts - 1) % parts;
            std::copy(t, t + N, X[pos].begin());
            std::fill(acc, acc + N, std::complex<float>(0, 0));
            for (int p = 0; p < parts; ++p) {
                const auto& xs = X[(pos + p) % parts];
                const auto& hs = H[p];
                for (int k = 0; k < N; ++k) acc[k] += xs[k] * hs[k];
            }
            fft.run(acc, true);
            for (int i = 0; i < B; ++i) outBlock[i] = acc[B + i].real();
            std::memmove(in, in + B, sizeof(float) * B);
        }
        return y;
    }
};

// ------------------------------------------------------------------ caixa (simulação ou IR)

struct Cabinet : Effect {
    Biquad shape[2][5], low[2], high[2];
    Convolver conv;                       // só canal L: caixa é mono
    std::vector<float> pendingIR; bool hasIR = false;
    Cabinet() {
        id = "cab"; name = "Caixa / IR";
        params = { C("type", "Caixa", "1x15|4x10|8x10|2x10|IR carregado", 1), C("mic", "Microfone", "Dinâmico|Condensador", 0),
                   P("dist", "Distância do mic", 0, 100, 30, "%"), P("lowcut", "Corte de graves", 20, 200, 40, "Hz", true),
                   P("highcut", "Corte de agudos", 2000, 12000, 5000, "Hz", true), P("mix", "Mix (caixa/direto)", 0, 100, 100, "%") };
        finishParams();
    }
    void update() override {
        const int t = (int)v[0];
        const float dist = v[2] / 100.f;
        for (int c = 0; c < 2; ++c) {
            auto* s = shape[c];
            switch (t) {
                case 0: s[0].peak(sr, 80, 1.2f, 4); s[1].peak(sr, 400, 1.f, -3); s[2].lowPass(sr, 3000 * (1 - dist * 0.3f)); break;
                case 1: s[0].peak(sr, 100, 1.f, 3); s[1].peak(sr, 1200, 1.2f, 2); s[2].lowPass(sr, 5000 * (1 - dist * 0.3f)); break;
                case 2: s[0].peak(sr, 70, 1.f, 5); s[1].peak(sr, 500, 1.f, -2); s[2].lowPass(sr, 4000 * (1 - dist * 0.3f)); break;
                case 3: s[0].peak(sr, 120, 1.f, 2); s[1].peak(sr, 1500, 1.f, 1.5f); s[2].lowPass(sr, 6000 * (1 - dist * 0.3f)); break;
                default: s[0].bypass(); s[1].bypass(); s[2].bypass(); break;
            }
            if (t < 4) s[3].lowPass(sr, 7000 * (1 - dist * 0.4f)); else s[3].bypass();
            if ((int)v[1] == 1) s[4].highShelf(sr, 4000, 3.f); else s[4].peak(sr, 2500, 1.f, 2.f);
            low[c].highPass(sr, v[3]);
            high[c].lowPass(sr, v[4]);
        }
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const bool ir = (int)v[0] == 4 && conv.ready();
        const float mix = v[5] / 100.f;
        for (int c = 0; c < (stereo ? 2 : 1); ++c) {
            float* b = c ? R : L;
            for (int i = 0; i < n; ++i) {
                float x = b[i], y = x;
                if (ir && c == 0) y = conv.run(x);
                else if (ir) y = x;
                for (auto& f : shape[c]) if (f.active) y = f.run(y);
                y = high[c].run(low[c].run(y));
                b[i] = y * mix + x * (1 - mix);
            }
        }
        if (ir && stereo) std::memcpy(R, L, sizeof(float) * n);
    }
};

// ------------------------------------------------------------------ chorus

struct Chorus : Effect {
    std::vector<float> buf[2]; int w = 0, len = 0;
    float phase = 0;
    Biquad split[2];
    Chorus() {
        id = "chorus"; name = "Chorus"; stereoOut = true;
        params = { P("rate", "Velocidade", 0.05f, 5, 0.8f, "Hz", true), P("depth", "Profundidade", 0, 200, 50, "%"),
                   P("delay", "Atraso", 2, 20, 7, "ms"), P("fb", "Realimentação", 0, 90, 0, "%"),
                   P("mix", "Mix", 0, 150, 50, "%"), P("lowkeep", "Graves sem chorus", 40, 400, 120, "Hz", true) };
        finishParams();
    }
    void prepare(float rate) override {
        sr = rate; len = (int)(sr * 0.08f);
        buf[0].assign(len, 0.f); buf[1].assign(len, 0.f); w = 0;
        update();
    }
    void update() override { split[0].lowPass(sr, v[5]); split[1].lowPass(sr, v[5]); }
    inline float read(int c, float d) const {
        float rp = (float)w - d; while (rp < 0) rp += len;
        int i0 = (int)rp; float f = rp - i0; int i1 = (i0 + 1) % len;
        return buf[c][i0] + (buf[c][i1] - buf[c][i0]) * f;
    }
    void process(float* L, float* R, int n, bool stereo) override {
        if (len == 0) return;
        const float inc = v[0] / sr, base = v[2] * 0.001f * sr, dep = v[1] / 100.f * 0.004f * sr;
        const float fb = v[3] / 100.f, mix = v[4] / 100.f;
        for (int i = 0; i < n; ++i) {
            float xl = L[i], xr = stereo ? R[i] : L[i];
            float lowL = split[0].run(xl), lowR = split[1].run(xr);
            float hiL = xl - lowL, hiR = xr - lowR;
            float dl = base + dep * (0.5f + 0.5f * std::sin(2 * kPi * phase));
            float dr = base + dep * (0.5f + 0.5f * std::sin(2 * kPi * phase + kPi / 2));
            float wl = read(0, dl), wr = read(1, dr);
            buf[0][w] = hiL + wl * fb; buf[1][w] = hiR + wr * fb;
            if (++w >= len) w = 0;
            phase += inc; if (phase >= 1) phase -= 1;
            const float dryHi = std::max(0.f, 1 - mix * 0.5f);
            L[i] = lowL + hiL * dryHi + wl * mix;
            R[i] = lowR + hiR * dryHi + wr * mix;
        }
    }
};

// ------------------------------------------------------------------ delay

struct Delay : Effect {
    std::vector<float> buf[2]; int w = 0, len = 0;
    Biquad hp[2], lp[2];
    float bpm = 120, cur = 0, phase = 0;
    Delay() {
        id = "delay"; name = "Delay"; stereoOut = true;
        params = { P("time", "Tempo", 20, 2000, 400, "ms", true), T("sync", "Seguir o TAP", false),
                   C("div", "Divisão", "1/4|1/8|1/8 pontuado|1/4 tercina|1/16", 0),
                   P("fb", "Repetições", 0, 110, 35, "%"), P("mix", "Mix", 0, 150, 25, "%"),
                   P("hpf", "Graves nas repetições", 20, 1000, 150, "Hz", true),
                   P("lpf", "Agudos nas repetições", 1000, 12000, 5000, "Hz", true),
                   P("modrate", "Modulação (vel.)", 0, 3, 0.3f, "Hz"), P("moddepth", "Modulação (prof.)", 0, 100, 10, "%") };
        finishParams();
        extra(P("dry", "Sinal original", 0, 100, 100, "%"));
    }
    void prepare(float rate) override {
        sr = rate; len = (int)(sr * 2.6f);
        buf[0].assign(len, 0.f); buf[1].assign(len, 0.f); w = 0;
        update(); cur = targetSamples();
    }
    float targetSamples() const {
        float ms = v[0];
        if (v[1] > 0.5f) {
            static const float f[5] = {1.f, 0.5f, 0.75f, 2.f / 3.f, 0.25f};
            ms = 60000.f / std::max(bpm, 20.f) * f[std::clamp((int)v[2], 0, 4)];
        }
        return std::clamp(ms, 20.f, 2500.f) * 0.001f * sr;
    }
    void update() override { for (int c = 0; c < 2; ++c) { hp[c].highPass(sr, v[5]); lp[c].lowPass(sr, v[6]); } }
    void process(float* L, float* R, int n, bool stereo) override {
        if (len == 0) return;
        const float target = targetSamples(), fb = v[3] / 100.f, mix = v[4] / 100.f;
        const float minc = v[7] / sr, mdep = v[8] / 100.f * 0.003f * sr, dryG = v[10] / 100.f;
        for (int i = 0; i < n; ++i) {
            cur += (target - cur) * 0.0005f;
            float d = cur + mdep * std::sin(2 * kPi * phase);
            phase += minc; if (phase >= 1) phase -= 1;
            float rp = (float)w - d; while (rp < 0) rp += len;
            int i0 = (int)rp; float f = rp - i0; int i1 = (i0 + 1) % len;
            float xl = L[i], xr = stereo ? R[i] : L[i];
            float wl = buf[0][i0] + (buf[0][i1] - buf[0][i0]) * f;
            float wr = buf[1][i0] + (buf[1][i1] - buf[1][i0]) * f;
            // ping-pong leve; acima de ~90% satura suave (repetições que crescem sem explodir)
            buf[0][w] = softSat(xl + lp[0].run(hp[0].run(wr)) * fb);
            buf[1][w] = softSat(xr + lp[1].run(hp[1].run(wl)) * fb);
            if (++w >= len) w = 0;
            L[i] = xl * dryG + wl * mix;
            R[i] = xr * dryG + wr * mix;
        }
    }
};

// ------------------------------------------------------------------ reverb (FDN de 8 linhas)

struct Reverb : Effect {
    static constexpr float kWet = 1.6f;   // era 0.5: reverb ~10 dB mais forte
    static constexpr int NL = 8;
    std::vector<float> line[NL]; int w[NL] = {0}; int dl[NL] = {0};
    float g[NL] = {0}, damp[NL] = {0}, lpState[NL] = {0};
    std::vector<float> pre; int pw = 0, preLen = 1;
    struct AP { std::vector<float> b; int i = 0; float k = 0.6f; inline float run(float x) { float d = b[i]; float y = -k * x + d; b[i] = x + k * y; if (++i >= (int)b.size()) i = 0; return y; } };
    AP diff[4];
    Biquad lowcut[2], springBand;
    Reverb() {
        id = "reverb"; name = "Reverb"; stereoOut = true;
        params = { C("type", "Tipo", "Sala|Hall|Plate|Spring", 0), P("size", "Tamanho", 0, 100, 50, "%"),
                   P("predelay", "Pre-delay", 0, 200, 20, "ms"), P("decay", "Decaimento", 0.2f, 20, 2.5f, "s", true),
                   P("tone", "Tom", 0, 100, 50, "%"), P("lowcut", "Graves no reverb", 20, 800, 100, "Hz", true),
                   P("mix", "Mix", 0, 150, 35, "%") };
        finishParams();
        extra(P("dry", "Sinal original", 0, 100, 100, "%"));
        extra(T("freeze", "Infinito (congelar)", false));
    }
    void prepare(float rate) override {
        sr = rate;
        for (int i = 0; i < NL; ++i) { line[i].assign((size_t)(sr * 0.25f), 0.f); w[i] = 0; lpState[i] = 0; }
        pre.assign((size_t)(sr * 0.21f), 0.f); pw = 0;
        const int apl[4] = {142, 107, 379, 277};
        for (int i = 0; i < 4; ++i) { diff[i].b.assign((size_t)(apl[i] * sr / 44100.f), 0.f); diff[i].i = 0; }
        update();
    }
    void update() override {
        static const int base[4][NL] = {
            {601, 683, 757, 829, 907, 977, 1051, 1123},        // sala
            {1471, 1621, 1777, 1913, 2063, 2207, 2351, 2503},  // hall
            {877, 1019, 1171, 1297, 1427, 1559, 1693, 1811},   // plate
            {431, 499, 557, 613, 677, 733, 797, 853} };        // spring
        const int t = std::clamp((int)v[0], 0, 3);
        const float scale = (0.5f + v[1] / 100.f) * sr / 44100.f;
        const float t60 = v[3];
        const float tone = v[4] / 100.f;
        for (int i = 0; i < NL; ++i) {
            dl[i] = std::clamp((int)(base[t][i] * scale), 16, (int)line[i].size() - 1);
            g[i] = v[9] > 0.5f ? 0.9998f : std::pow(10.f, -3.f * dl[i] / (sr * t60));
            damp[i] = v[9] > 0.5f ? 0.02f : 0.05f + (1.f - tone) * 0.6f;
        }
        for (auto& a : diff) a.k = t == 2 ? 0.7f : (t == 3 ? 0.75f : 0.6f);
        preLen = std::max(1, (int)(v[2] * 0.001f * sr));
        lowcut[0].highPass(sr, v[5]); lowcut[1].highPass(sr, v[5]);
        if (t == 3) springBand.lowPass(sr, 4000); else springBand.bypass();
    }
    void process(float* L, float* R, int n, bool stereo) override {
        const float mix = v[6] / 100.f, dryG = v[8] / 100.f;
        const float inG = v[9] > 0.5f ? 0.f : 0.35f;   // congelado: não entra som novo
        const bool spring = (int)v[0] == 3;
        for (int s = 0; s < n; ++s) {
            float xl = L[s], xr = stereo ? R[s] : L[s];
            float in = (xl + xr) * 0.5f;
            int rp = pw - preLen; if (rp < 0) rp += (int)pre.size();
            float x = pre[rp]; pre[pw] = in; if (++pw >= (int)pre.size()) pw = 0;
            for (auto& a : diff) x = a.run(x);
            if (spring) x = springBand.run(x);
            float o[NL], sum = 0;
            for (int i = 0; i < NL; ++i) {
                int r = w[i] - dl[i]; if (r < 0) r += (int)line[i].size();
                float y = line[i][r];
                lpState[i] = y + (lpState[i] - y) * damp[i];
                o[i] = lpState[i] * g[i];
                sum += o[i];
            }
            const float h = sum * (2.f / NL);   // matriz de Householder
            float outL = 0, outR = 0;
            for (int i = 0; i < NL; ++i) {
                line[i][w[i]] = x * inG + (o[i] - h);
                if (++w[i] >= (int)line[i].size()) w[i] = 0;
                if (i & 1) outR += o[i]; else outL += o[i];
            }
            outL = lowcut[0].run(outL) * kWet; outR = lowcut[1].run(outR) * kWet;
            L[s] = xl * dryG + outL * mix;
            R[s] = xr * dryG + outR * mix;
        }
    }
};

}  // namespace fx
