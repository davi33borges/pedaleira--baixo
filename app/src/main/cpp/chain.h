// Cadeia de efeitos do SonarBass, comum ao Android (Oboe) e ao Windows (JUCE).
// Entrada mono (o baixo) → efeitos na ordem escolhida → saída estéreo.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <sstream>
#include "dsp.h"

namespace fx {

class Chain {
public:
    static constexpr int kChunk = 1024;
    static constexpr int kTunerRing = 1 << 15;

    std::mutex lock;                         // protege ordem/parâmetros/IR contra a thread de áudio (que só tenta travar)
    std::vector<std::unique_ptr<Effect>> effects;
    std::vector<int> order;
    std::vector<bool> on;
    std::vector<float> ramp;                 // 0..1: transição suave ao ligar/desligar
    std::vector<float> fxMeters;
    float sampleRate = 48000.f;
    float master = 1.f;
    bool mute = false;                       // afinador com saída muda

    std::atomic<float> inPeak{0}, outPeakL{0}, outPeakR{0};
    float tuner[kTunerRing];
    std::atomic<uint32_t> tunerW{0};

    Chain() {
        effects.emplace_back(new Gate());
        effects.emplace_back(new Compressor());
        effects.emplace_back(new Octaver());
        effects.emplace_back(new Drive());
        effects.emplace_back(new Equalizer());
        effects.emplace_back(new Amp());
        effects.emplace_back(new Cabinet());
        effects.emplace_back(new Chorus());
        effects.emplace_back(new Delay());
        effects.emplace_back(new Reverb());
        for (size_t i = 0; i < effects.size(); ++i) { order.push_back((int)i); on.push_back(false); ramp.push_back(0.f); }
        fxMeters.assign(effects.size(), 0.f);
        std::memset(tuner, 0, sizeof(tuner));
        prepare(sampleRate);
    }

    void prepare(float sr) {
        sampleRate = sr;
        for (auto& e : effects) e->prepare(sr);
    }

    int indexOf(const std::string& id) const {
        for (size_t i = 0; i < effects.size(); ++i) if (effects[i]->id == id) return (int)i;
        return -1;
    }

    /** Muda um parâmetro (sem travar: chame com o lock na mão ou na própria thread de áudio). */
    void setParamUnlocked(int fxi, int p, float v) {
        if (fxi < 0 || fxi >= (int)effects.size()) return;
        auto& f = *effects[fxi];
        if (p < 0 || p >= (int)f.v.size()) return;
        float nv = std::clamp(v, f.params[p].min, f.params[p].max);
        if (nv == f.v[p]) return;
        f.v[p] = nv;
        f.update();
    }
    void setOnUnlocked(int fxi, bool o) {
        if (fxi < 0 || fxi >= (int)effects.size()) return;
        if (o && !on[fxi]) effects[fxi]->reset();
        on[fxi] = o;
    }

    void setBpm(float bpm) { for (auto& f : effects) if (auto* d = dynamic_cast<Delay*>(f.get())) d->bpm = bpm; }

    static void storeMax(std::atomic<float>& a, float v) { if (v > a.load(std::memory_order_relaxed)) a.store(v, std::memory_order_relaxed); }

    /**
     * Processa [n] amostras mono do baixo em L/R. Retorna false se não conseguiu travar (silêncio).
     * [locked] = true quando quem chama já garante exclusividade (plugin: tudo na thread de áudio).
     */
    bool process(const float* mono, float* outL, float* outR, int n, bool locked = false) {
        float ip = 0;
        const uint32_t tw = tunerW.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { ip = std::max(ip, std::fabs(mono[i])); tuner[(tw + i) & (kTunerRing - 1)] = mono[i]; }
        tunerW.store(tw + n, std::memory_order_release);
        storeMax(inPeak, ip);

        std::unique_lock<std::mutex> g(lock, std::defer_lock);
        if (!locked && !g.try_lock()) { std::memset(outL, 0, sizeof(float) * n); std::memset(outR, 0, sizeof(float) * n); return false; }

        float pl = 0, pr = 0;
        for (int done = 0; done < n; done += kChunk) {
            const int m = std::min(kChunk, n - done);
            float* L = outL + done; float* R = outR + done;
            std::memmove(L, mono + done, sizeof(float) * m);
            bool stereo = false;
            for (int idx : order) {
                Effect& e = *effects[idx];
                const float target = on[idx] ? 1.f : 0.f;
                float& rp = ramp[idx];
                if (rp <= 0.f && target == 0.f) continue;
                const bool fading = rp != target;
                if (fading) { std::memcpy(dL, L, sizeof(float) * m); std::memcpy(dR, stereo ? R : L, sizeof(float) * m); }
                if (e.stereoOut && !stereo) std::memcpy(R, L, sizeof(float) * m);
                e.process(L, R, m, stereo);
                const bool outStereo = stereo || e.stereoOut;
                const float lv = e.level();
                if (fading) {
                    const float step = 1.f / (0.01f * sampleRate);   // 10 ms
                    for (int i = 0; i < m; ++i) {
                        rp += target > rp ? step : -step;
                        rp = std::clamp(rp, 0.f, 1.f);
                        L[i] = L[i] * lv * rp + dL[i] * (1 - rp);
                        if (outStereo) R[i] = R[i] * lv * rp + dR[i] * (1 - rp);
                    }
                } else if (lv != 1.f) {
                    for (int i = 0; i < m; ++i) { L[i] *= lv; if (outStereo) R[i] *= lv; }
                }
                stereo = outStereo;
                fxMeters[idx] = e.meter;
            }
            if (!stereo) std::memcpy(R, L, sizeof(float) * m);
            const float g2 = mute ? 0.f : master;
            for (int i = 0; i < m; ++i) {
                float l = L[i] * g2, r = R[i] * g2;
                pl = std::max(pl, std::fabs(l)); pr = std::max(pr, std::fabs(r));
                if (std::fabs(l) > 0.9f) l = (l > 0 ? 1 : -1) * (0.9f + 0.1f * std::tanh((std::fabs(l) - 0.9f) / 0.1f));
                if (std::fabs(r) > 0.9f) r = (r > 0 ? 1 : -1) * (0.9f + 0.1f * std::tanh((std::fabs(r) - 0.9f) / 0.1f));
                L[i] = l; R[i] = r;
            }
        }
        storeMax(outPeakL, pl); storeMax(outPeakR, pr);
        return true;
    }

    /** Afinador (YIN) nas últimas amostras da entrada. Roda fora da thread de áudio. */
    float detectPitch() {
        const int D = std::max(1, (int)(sampleRate / 12000.f));
        const int M = 2048, N = M * D;
        const uint32_t w = tunerW.load(std::memory_order_acquire);
        float energy = 0;
        for (int i = 0; i < M; ++i) {
            float s = 0;
            for (int k = 0; k < D; ++k) s += tuner[(w - N + i * D + k) & (kTunerRing - 1)];
            pbuf[i] = s / D; energy += pbuf[i] * pbuf[i];
        }
        if (std::sqrt(energy / M) < 0.002f) return 0.f;
        const float sr = sampleRate / D;
        const int tauMin = (int)(sr / 1000), tauMax = std::min((int)(sr / 27), M / 2);
        float run = 0; int best = -1;
        pd[0] = 1;
        auto diff = [&](int tau) { float s = 0; for (int i = 0; i < M / 2; ++i) { float df = pbuf[i] - pbuf[i + tau]; s += df * df; } return s; };
        for (int tau = 1; tau < tauMax; ++tau) {
            float s = diff(tau);
            run += s;
            pd[tau] = run > 0 ? s * tau / run : 1;
            if (tau >= tauMin && pd[tau] < 0.15f) {
                while (tau + 1 < tauMax) {
                    float s2 = diff(tau + 1); run += s2; pd[tau + 1] = s2 * (tau + 1) / run;
                    if (pd[tau + 1] >= pd[tau]) break;
                    ++tau;
                }
                best = tau; break;
            }
        }
        if (best < 2 || best + 1 >= tauMax) return 0.f;
        float a = pd[best - 1], b = pd[best], c = pd[best + 1], den = a + c - 2 * b;
        return sr / (best + (std::fabs(den) > 1e-9f ? 0.5f * (a - c) / den : 0.f));
    }

    /** Carrega um IR (mono, qualquer taxa): ajusta a taxa, corta em 0,5 s, normaliza e troca sem parar o áudio. */
    void loadIR(const float* src, int n, float rate) {
        const float ratio = rate / sampleRate;
        int outLen = std::max(1, std::min((int)(n / ratio), (int)(sampleRate * 0.5f)));
        std::vector<float> ir(outLen);
        for (int i = 0; i < outLen; ++i) {
            float p = i * ratio; int i0 = (int)p; float f = p - i0;
            float a = src[std::min(i0, n - 1)], b = src[std::min(i0 + 1, n - 1)];
            ir[i] = a + (b - a) * f;
        }
        int fade = std::min(outLen, (int)(sampleRate * 0.01f));
        for (int i = 0; i < fade; ++i) ir[outLen - 1 - i] *= (float)i / fade;
        double en = 0; for (float x : ir) en += x * x;
        float k = en > 0 ? (float)(0.6 / std::sqrt(en)) : 1.f;
        for (float& x : ir) x *= k;
        Convolver c; c.setIR(ir);
        for (auto& f : effects) if (auto* cab = dynamic_cast<Cabinet*>(f.get())) {
            std::lock_guard<std::mutex> g(lock);
            std::swap(cab->conv, c);
        }
    }

    std::string describe() const {
        std::ostringstream s;
        auto esc = [](const std::string& t) { std::string r; for (char c : t) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r; };
        s << "[";
        for (size_t e = 0; e < effects.size(); ++e) {
            auto& f = *effects[e];
            s << (e ? "," : "") << "{\"id\":\"" << f.id << "\",\"name\":\"" << esc(f.name) << "\",\"stereo\":" << (f.stereoOut ? "true" : "false") << ",\"params\":[";
            for (size_t p = 0; p < f.params.size(); ++p) {
                auto& q = f.params[p];
                s << (p ? "," : "") << "{\"key\":\"" << q.key << "\",\"name\":\"" << esc(q.name) << "\",\"unit\":\"" << esc(q.unit)
                  << "\",\"min\":" << q.min << ",\"max\":" << q.max << ",\"def\":" << q.def << ",\"type\":" << q.type
                  << ",\"log\":" << (q.log ? "true" : "false") << ",\"choices\":\"" << esc(q.choices) << "\"}";
            }
            s << "]}";
        }
        s << "]";
        return s.str();
    }

private:
    float dL[kChunk], dR[kChunk];
    float pbuf[2048], pd[1024];
};

}  // namespace fx
