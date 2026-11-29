// SonarBass: entrada da placa → cadeia de efeitos → saída, com o menor atraso possível (Oboe full-duplex).

#include <jni.h>
#include <cstring>
#include <oboe/Oboe.h>
#include <oboe/FullDuplexStream.h>
#include <oboe/OboeExtensions.h>
#include <android/log.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <sstream>
#include "dsp.h"

#define LOG_TAG "SonarBass"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

using namespace fx;

static constexpr int kChunk = 1024;
static constexpr int kTunerRing = 1 << 15;

class Engine : public oboe::FullDuplexStream, public oboe::AudioStreamErrorCallback {
public:
    std::mutex lock;
    std::vector<std::unique_ptr<Effect>> effects;
    std::vector<int> order;
    std::vector<bool> on;
    std::vector<float> ramp;            // 0..1: transição suave ao ligar/desligar
    std::shared_ptr<oboe::AudioStream> in, out;
    int inDevice = 0, outDevice = 0, bufferMul = 2, inChannels = 1, inChannelSel = 0;
    float sampleRate = 48000.f, inGain = 1.f, master = 1.f;
    bool tunerMute = false;
    float L[kChunk], R[kChunk], dL[kChunk], dR[kChunk], mono[kMaxBlock];

    std::atomic<float> inPeak{0}, outPeakL{0}, outPeakR{0}, loadPeak{0};
    std::vector<float> fxMeters;
    float tuner[kTunerRing];
    std::atomic<uint32_t> tunerW{0};
    std::atomic<bool> restarting{false};

    Engine() {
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
        for (auto& e : effects) e->prepare(sampleRate);
    }

    bool startAudio() {
        oboe::AudioStreamBuilder ob;
        ob.setDirection(oboe::Direction::Output)->setDeviceId(outDevice)
          ->setPerformanceMode(oboe::PerformanceMode::LowLatency)->setSharingMode(oboe::SharingMode::Exclusive)
          ->setFormat(oboe::AudioFormat::Float)->setChannelCount(oboe::ChannelCount::Stereo)
          ->setDataCallback(this)->setErrorCallback(this);
        oboe::Result r = ob.openStream(out);
        if (r != oboe::Result::OK && outDevice != 0) { ob.setDeviceId(0); r = ob.openStream(out); }
        if (r != oboe::Result::OK) { LOGE("saída: %s", oboe::convertToText(r)); return false; }
        sampleRate = (float)out->getSampleRate();

        oboe::AudioStreamBuilder ib;
        ib.setDirection(oboe::Direction::Input)->setDeviceId(inDevice)
          ->setPerformanceMode(oboe::PerformanceMode::LowLatency)->setSharingMode(oboe::SharingMode::Exclusive)
          ->setFormat(oboe::AudioFormat::Float)->setSampleRate(out->getSampleRate())
          ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium)
          ->setChannelCount(oboe::ChannelCount::Stereo)->setChannelConversionAllowed(true)
          ->setInputPreset(oboe::InputPreset::VoicePerformance)   // caminho de gravação para tocar ao vivo (menor atraso)
          ->setErrorCallback(this);
        r = ib.openStream(in);
        if (r != oboe::Result::OK) { ib.setInputPreset(oboe::InputPreset::Unprocessed); r = ib.openStream(in); }
        if (r != oboe::Result::OK) { ib.setChannelCount(oboe::ChannelCount::Mono); r = ib.openStream(in); }
        if (r != oboe::Result::OK && inDevice != 0) { ib.setDeviceId(0); r = ib.openStream(in); }
        if (r != oboe::Result::OK) { LOGE("entrada: %s", oboe::convertToText(r)); out->close(); out.reset(); return false; }
        inChannels = in->getChannelCount();

        out->setBufferSizeInFrames(out->getFramesPerBurst() * bufferMul);
        setSharedInputStream(in);
        setSharedOutputStream(out);
        setNumInputBurstsCushion(bufferMul <= 1 ? 0 : 1);   // no modo ultra, sem folga na entrada
        {
            std::lock_guard<std::mutex> g(lock);
            for (auto& e : effects) e->prepare(sampleRate);
        }
        r = FullDuplexStream::start();
        LOGI("áudio: %.0f Hz, burst %d, entrada %d canais, %s", sampleRate, out->getFramesPerBurst(), inChannels, oboe::convertToText(r));
        return r == oboe::Result::OK;
    }

    void stopAll() {
        if (out) { out->requestStop(); out->close(); }
        if (in) { in->requestStop(); in->close(); }
        out.reset(); in.reset();
    }

    // USB desconectado ou outra falha: reabre numa thread separada
    void onErrorAfterClose(oboe::AudioStream*, oboe::Result err) override {
        if (restarting.exchange(true)) return;
        LOGI("stream fechado (%s), reabrindo", oboe::convertToText(err));
        std::thread([this] {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            stopAll();
            startAudio();
            restarting = false;
        }).detach();
    }

    static void storeMax(std::atomic<float>& a, float v) {
        if (v > a.load(std::memory_order_relaxed)) a.store(v, std::memory_order_relaxed);
    }

    oboe::DataCallbackResult onBothStreamsReady(const void* inputData, int numIn, void* outputData, int numOut) override {
        const auto t0 = std::chrono::steady_clock::now();
        const float* inp = static_cast<const float*>(inputData);
        float* o = static_cast<float*>(outputData);
        const int n = std::min(numOut, kMaxBlock);

        // entrada: escolhe o canal da placa (1, 2 ou os dois) e aplica o ganho
        float ip = 0;
        const uint32_t tw = tunerW.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) {
            float x = 0;
            if (i < numIn) {
                if (inChannels == 1) x = inp[i];
                else if (inChannelSel == 0) x = inp[i * inChannels];
                else if (inChannelSel == 1) x = inp[i * inChannels + 1];
                else x = (inp[i * inChannels] + inp[i * inChannels + 1]) * 0.5f;
            }
            x *= inGain;
            mono[i] = x;
            ip = std::max(ip, std::fabs(x));
            tuner[(tw + i) & (kTunerRing - 1)] = x;
        }
        tunerW.store(tw + n, std::memory_order_release);
        storeMax(inPeak, ip);

        std::unique_lock<std::mutex> g(lock, std::try_to_lock);
        if (!g.owns_lock()) { std::memset(o, 0, sizeof(float) * numOut * 2); return oboe::DataCallbackResult::Continue; }

        float pl = 0, pr = 0;
        for (int done = 0; done < n; done += kChunk) {
            const int m = std::min(kChunk, n - done);
            std::memcpy(L, mono + done, sizeof(float) * m);
            bool stereo = false;
            for (int idx : order) {
                Effect& e = *effects[idx];
                const float target = on[idx] ? 1.f : 0.f;
                float& rp = ramp[idx];
                if (rp <= 0.f && target == 0.f) continue;
                const bool fading = rp != target;
                if (fading) {
                    std::memcpy(dL, L, sizeof(float) * m);
                    std::memcpy(dR, stereo ? R : L, sizeof(float) * m);
                }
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
            const float g2 = tunerMute ? 0.f : master;
            for (int i = 0; i < m; ++i) {
                float l = L[i] * g2, r = R[i] * g2;
                pl = std::max(pl, std::fabs(l)); pr = std::max(pr, std::fabs(r));
                // limitador suave na saída para nunca clipar seco
                if (std::fabs(l) > 0.9f) l = (l > 0 ? 1 : -1) * (0.9f + 0.1f * std::tanh((std::fabs(l) - 0.9f) / 0.1f));
                if (std::fabs(r) > 0.9f) r = (r > 0 ? 1 : -1) * (0.9f + 0.1f * std::tanh((std::fabs(r) - 0.9f) / 0.1f));
                o[(done + i) * 2] = l; o[(done + i) * 2 + 1] = r;
            }
        }
        for (int i = n; i < numOut; ++i) { o[i * 2] = 0; o[i * 2 + 1] = 0; }
        storeMax(outPeakL, pl); storeMax(outPeakR, pr);
        double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        storeMax(loadPeak, (float)(used / (numOut / sampleRate)));
        return oboe::DataCallbackResult::Continue;
    }

    /** Afinador (YIN) em cima das últimas amostras da entrada. Roda fora da thread de áudio. */
    float detectPitch() {
        const int N = 8192, D = 4, M = N / D;
        const uint32_t w = tunerW.load(std::memory_order_acquire);
        static float buf[8192 / 4];
        float energy = 0;
        for (int i = 0; i < M; ++i) {
            float s = 0;
            for (int k = 0; k < D; ++k) s += tuner[(w - N + i * D + k) & (kTunerRing - 1)];
            buf[i] = s / D; energy += buf[i] * buf[i];
        }
        if (std::sqrt(energy / M) < 0.002f) return 0.f;   // silêncio (~-54 dB)
        const float sr = sampleRate / D;
        const int tauMin = (int)(sr / 1000), tauMax = std::min((int)(sr / 27), M / 2);
        static float d[1024];
        d[0] = 1; float run = 0;
        int best = -1;
        for (int tau = 1; tau < tauMax; ++tau) {
            float s = 0;
            for (int i = 0; i < M / 2; ++i) { float df = buf[i] - buf[i + tau]; s += df * df; }
            run += s;
            d[tau] = run > 0 ? s * tau / run : 1;
            if (tau >= tauMin && best < 0 && d[tau] < 0.15f) {
                while (tau + 1 < tauMax) {   // vai até o fundo do vale
                    float s2 = 0; int t2 = tau + 1;
                    for (int i = 0; i < M / 2; ++i) { float df = buf[i] - buf[i + t2]; s2 += df * df; }
                    run += s2; d[t2] = s2 * t2 / run;
                    if (d[t2] >= d[tau]) break;
                    tau = t2;
                }
                best = tau; break;
            }
        }
        if (best < 2 || best + 1 >= tauMax) return 0.f;
        float a = d[best - 1], b = d[best], c = d[best + 1];
        float den = a + c - 2 * b;
        float shift = std::fabs(den) > 1e-9f ? 0.5f * (a - c) / den : 0.f;
        return sr / (best + shift);
    }

    std::string describe() {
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
};

static Engine* gEngine = nullptr;
static Engine& E() { if (!gEngine) gEngine = new Engine(); return *gEngine; }

extern "C" {

#define JNI(ret, name) JNIEXPORT ret JNICALL Java_com_rarodoce_sonarbass_Engine_##name

JNI(jboolean, nativeStart)(JNIEnv*, jobject, jint inId, jint outId, jint bufMul) {
    auto& e = E();
    e.stopAll();
    e.inDevice = inId; e.outDevice = outId; e.bufferMul = std::clamp((int)bufMul, 1, 16);
    return e.startAudio();
}

JNI(void, nativeStop)(JNIEnv*, jobject) { if (gEngine) gEngine->stopAll(); }

JNI(jstring, nativeDescribe)(JNIEnv* env, jobject) { return env->NewStringUTF(E().describe().c_str()); }

JNI(void, nativeSetParam)(JNIEnv*, jobject, jint fxi, jint p, jfloat v) {
    auto& e = E();
    if (fxi < 0 || fxi >= (int)e.effects.size()) return;
    auto& f = *e.effects[fxi];
    if (p < 0 || p >= (int)f.v.size()) return;
    std::lock_guard<std::mutex> g(e.lock);
    f.v[p] = std::clamp((float)v, f.params[p].min, f.params[p].max);
    f.update();
}

JNI(void, nativeSetOn)(JNIEnv*, jobject, jint fxi, jboolean on) {
    auto& e = E();
    if (fxi < 0 || fxi >= (int)e.effects.size()) return;
    std::lock_guard<std::mutex> g(e.lock);
    if (on && !e.on[fxi]) e.effects[fxi]->reset();
    e.on[fxi] = on;
}

JNI(void, nativeSetOrder)(JNIEnv* env, jobject, jintArray arr) {
    auto& e = E();
    int n = env->GetArrayLength(arr);
    std::vector<int> o(n);
    env->GetIntArrayRegion(arr, 0, n, o.data());
    std::lock_guard<std::mutex> g(e.lock);
    e.order = o;
}

JNI(void, nativeSetInput)(JNIEnv*, jobject, jfloat gainDb, jint channel) {
    auto& e = E();
    std::lock_guard<std::mutex> g(e.lock);
    e.inGain = dbToGain(gainDb); e.inChannelSel = std::clamp((int)channel, 0, 2);
}

JNI(void, nativeSetMaster)(JNIEnv*, jobject, jfloat db) { auto& e = E(); std::lock_guard<std::mutex> g(e.lock); e.master = dbToGain(db); }
JNI(void, nativeSetTunerMute)(JNIEnv*, jobject, jboolean m) { E().tunerMute = m; }

JNI(void, nativeSetBpm)(JNIEnv*, jobject, jfloat bpm) {
    auto& e = E();
    std::lock_guard<std::mutex> g(e.lock);
    for (auto& f : e.effects) if (auto* d = dynamic_cast<Delay*>(f.get())) d->bpm = bpm;
}

/** [entrada, saída L, saída R, carga da CPU, medidor de cada efeito...] — lê e zera os picos. */
JNI(void, nativeReadMeters)(JNIEnv* env, jobject, jfloatArray out) {
    auto& e = E();
    std::vector<float> v = { e.inPeak.exchange(0), e.outPeakL.exchange(0), e.outPeakR.exchange(0), e.loadPeak.exchange(0) };
    for (float m : e.fxMeters) v.push_back(m);
    env->SetFloatArrayRegion(out, 0, std::min((int)v.size(), (int)env->GetArrayLength(out)), v.data());
}

JNI(jfloat, nativeTuner)(JNIEnv*, jobject) { return E().detectPitch(); }

/** IR da caixa: áudio mono já decodificado. Ajusta a taxa, corta em 0,5 s e normaliza. */
JNI(void, nativeLoadIR)(JNIEnv* env, jobject, jfloatArray data, jint rate) {
    auto& e = E();
    int n = env->GetArrayLength(data);
    std::vector<float> src(n);
    env->GetFloatArrayRegion(data, 0, n, src.data());
    const float ratio = (float)rate / e.sampleRate;
    int outLen = std::min((int)(n / ratio), (int)(e.sampleRate * 0.5f));
    std::vector<float> ir(std::max(outLen, 1));
    for (int i = 0; i < outLen; ++i) {
        float p = i * ratio; int i0 = (int)p; float f = p - i0;
        float a = src[std::min(i0, n - 1)], b = src[std::min(i0 + 1, n - 1)];
        ir[i] = a + (b - a) * f;
    }
    int fade = std::min(outLen, (int)(e.sampleRate * 0.01f));
    for (int i = 0; i < fade; ++i) ir[outLen - 1 - i] *= (float)i / fade;
    double en = 0; for (float x : ir) en += x * x;
    float k = en > 0 ? (float)(0.6 / std::sqrt(en)) : 1.f;
    for (float& x : ir) x *= k;
    Convolver c; c.setIR(ir);
    for (auto& f : e.effects) if (auto* cab = dynamic_cast<Cabinet*>(f.get())) {
        std::lock_guard<std::mutex> g(e.lock);
        std::swap(cab->conv, c);
    }
}

/** [taxa, burst, buffer, canais de entrada, id saída, id entrada, latência total (décimos de ms),
 *   saída exclusiva, entrada exclusiva, saída MMAP, entrada MMAP, latência entrada, latência saída (décimos), burst entrada] */
JNI(jintArray, nativeStreamInfo)(JNIEnv* env, jobject) {
    auto& e = E();
    jint v[14] = {0};
    if (e.out && e.in) {
        v[0] = e.out->getSampleRate(); v[1] = e.out->getFramesPerBurst(); v[2] = e.out->getBufferSizeInFrames();
        v[3] = e.inChannels; v[4] = e.out->getDeviceId(); v[5] = e.in->getDeviceId();
        auto lo = e.out->calculateLatencyMillis();
        auto li = e.in->calculateLatencyMillis();
        double mo = lo ? lo.value() : 1000.0 * v[2] / std::max(1, v[0]);
        double mi = li ? li.value() : 1000.0 * e.in->getFramesPerBurst() * 2 / std::max(1, v[0]);
        v[6] = (jint)((mo + mi) * 10);
        v[7] = e.out->getSharingMode() == oboe::SharingMode::Exclusive;
        v[8] = e.in->getSharingMode() == oboe::SharingMode::Exclusive;
        v[9] = oboe::OboeExtensions::isMMapUsed(e.out.get());
        v[10] = oboe::OboeExtensions::isMMapUsed(e.in.get());
        v[11] = (jint)(mi * 10); v[12] = (jint)(mo * 10);
        v[13] = e.in->getFramesPerBurst();
    }
    jintArray a = env->NewIntArray(14);
    env->SetIntArrayRegion(a, 0, 14, v);
    return a;
}

}
