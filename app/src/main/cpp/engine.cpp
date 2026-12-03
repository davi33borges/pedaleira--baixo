// SonarBass: entrada da placa → cadeia de efeitos → saída, com o menor atraso possível (Oboe full-duplex).

#include <jni.h>
#include <cmath>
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
#include "chain.h"

#define LOG_TAG "SonarBass"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

using namespace fx;


class Engine : public oboe::FullDuplexStream, public oboe::AudioStreamErrorCallback {
public:
    Chain chain;
    std::shared_ptr<oboe::AudioStream> in, out;
    int inDevice = 0, outDevice = 0, bufferMul = 2, inChannels = 1, inChannelSel = 0;
    float inGain = 1.f;
    float mono[kMaxBlock], bufL[kMaxBlock], bufR[kMaxBlock];
    std::atomic<float> loadPeak{0};
    std::atomic<bool> restarting{false};
    bool compat = false;                     // modo compatível: compartilhado e sem preset de entrada especial
    std::atomic<int> beepLeft{0};            // amostras restantes do bip de teste
    double beepPhase = 0;

    bool startAudio() {
        oboe::AudioStreamBuilder ob;
        const auto sharing = compat ? oboe::SharingMode::Shared : oboe::SharingMode::Exclusive;
        ob.setDirection(oboe::Direction::Output)->setDeviceId(outDevice)
          ->setPerformanceMode(oboe::PerformanceMode::LowLatency)->setSharingMode(sharing)
          ->setFormat(oboe::AudioFormat::Float)->setChannelCount(oboe::ChannelCount::Stereo)
          ->setDataCallback(this)->setErrorCallback(this);
        oboe::Result r = ob.openStream(out);
        if (r != oboe::Result::OK && outDevice != 0) { ob.setDeviceId(0); r = ob.openStream(out); }
        if (r != oboe::Result::OK) { LOGE("saída: %s", oboe::convertToText(r)); return false; }

        oboe::AudioStreamBuilder ib;
        ib.setDirection(oboe::Direction::Input)->setDeviceId(inDevice)
          ->setPerformanceMode(oboe::PerformanceMode::LowLatency)->setSharingMode(sharing)
          ->setFormat(oboe::AudioFormat::Float)->setSampleRate(out->getSampleRate())
          ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium)
          ->setChannelCount(oboe::ChannelCount::Stereo)->setChannelConversionAllowed(true)
          ->setInputPreset(compat ? oboe::InputPreset::Unprocessed : oboe::InputPreset::VoicePerformance)   // caminho de gravação para tocar ao vivo (menor atraso)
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
            std::lock_guard<std::mutex> g(chain.lock);
            chain.prepare((float)out->getSampleRate());
        }
        r = FullDuplexStream::start();
        LOGI("áudio: %d Hz, burst %d, entrada %d canais, %s", out->getSampleRate(), out->getFramesPerBurst(), inChannels, oboe::convertToText(r));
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

    std::vector<float> recBuf = std::vector<float>(1 << 21);   // ~14 s de folga a 48 kHz
    std::atomic<uint32_t> recW{0}, recR{0}, recDropped{0};
    std::atomic<bool> recording{false};

    oboe::DataCallbackResult onBothStreamsReady(const void* inputData, int numIn, void* outputData, int numOut) override {
        const auto t0 = std::chrono::steady_clock::now();
        const float* inp = static_cast<const float*>(inputData);
        float* o = static_cast<float*>(outputData);
        const int n = std::min(numOut, kMaxBlock);
        // entrada: escolhe o canal da placa (1, 2 ou os dois) e aplica o ganho
        for (int i = 0; i < n; ++i) {
            float x = 0;
            if (i < numIn) {
                if (inChannels == 1) x = inp[i];
                else if (inChannelSel == 0) x = inp[i * inChannels];
                else if (inChannelSel == 1) x = inp[i * inChannels + 1];
                else x = (inp[i * inChannels] + inp[i * inChannels + 1]) * 0.5f;
            }
            mono[i] = x * inGain;
        }
        chain.process(mono, bufL, bufR, n);
        for (int i = 0; i < n; ++i) { o[i * 2] = bufL[i]; o[i * 2 + 1] = bufR[i]; }
        // bip de teste: confirma que a saída escolhida toca (sem depender da entrada)
        if (beepLeft.load(std::memory_order_relaxed) > 0) {
            int left = beepLeft.load();
            const double inc = 440.0 / chain.sampleRate;
            for (int i = 0; i < n && left > 0; ++i, --left) {
                const float env = std::min(1.f, std::min(left, 4800) / 4800.f);
                const float b = 0.25f * env * (float)std::sin(2 * 3.14159265358979 * beepPhase);
                beepPhase += inc; if (beepPhase >= 1) beepPhase -= 1;
                o[i * 2] += b; o[i * 2 + 1] += b;
            }
            beepLeft.store(left);
        }
        for (int i = n; i < numOut; ++i) { o[i * 2] = 0; o[i * 2 + 1] = 0; }
        if (recording.load(std::memory_order_relaxed)) {
            // fila sem trava para a thread de gravação: L, R (com efeitos) e o sinal limpo (DI), por amostra
            const uint32_t mask = (uint32_t)recBuf.size() - 1, need = (uint32_t)n * 3;
            const uint32_t w = recW.load(std::memory_order_relaxed), r = recR.load(std::memory_order_acquire);
            if (recBuf.size() - (w - r) >= need) {
                for (int i = 0; i < n; ++i) {
                    recBuf[(w + i * 3) & mask] = bufL[i];
                    recBuf[(w + i * 3 + 1) & mask] = bufR[i];
                    recBuf[(w + i * 3 + 2) & mask] = mono[i];
                }
                recW.store(w + need, std::memory_order_release);
            } else recDropped.fetch_add(1, std::memory_order_relaxed);
        }
        double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        Chain::storeMax(loadPeak, (float)(used / (numOut / chain.sampleRate)));
        return oboe::DataCallbackResult::Continue;
    }
};

static Engine* gEngine = nullptr;
static Engine& E() { if (!gEngine) gEngine = new Engine(); return *gEngine; }

extern "C" {

#define JNI(ret, name) JNIEXPORT ret JNICALL Java_com_rarodoce_sonarbass_Engine_##name

JNI(jboolean, nativeStart)(JNIEnv*, jobject, jint inId, jint outId, jint bufMul, jboolean compat) {
    auto& e = E();
    e.stopAll();
    e.inDevice = inId; e.outDevice = outId; e.bufferMul = std::clamp((int)bufMul, 1, 16); e.compat = compat;
    return e.startAudio();
}

JNI(void, nativeStop)(JNIEnv*, jobject) { if (gEngine) gEngine->stopAll(); }

/** Bip de 440 Hz por 1 segundo na saída. */
JNI(void, nativeBeep)(JNIEnv*, jobject) { auto& e = E(); e.beepLeft.store((int)e.chain.sampleRate); }

JNI(jstring, nativeDescribe)(JNIEnv* env, jobject) { return env->NewStringUTF(E().chain.describe().c_str()); }

JNI(void, nativeSetParam)(JNIEnv*, jobject, jint fxi, jint p, jfloat v) {
    auto& c = E().chain;
    std::lock_guard<std::mutex> g(c.lock);
    c.setParamUnlocked(fxi, p, v);
}

JNI(void, nativeSetOn)(JNIEnv*, jobject, jint fxi, jboolean on) {
    auto& c = E().chain;
    std::lock_guard<std::mutex> g(c.lock);
    c.setOnUnlocked(fxi, on);
}

JNI(void, nativeSetOrder)(JNIEnv* env, jobject, jintArray arr) {
    auto& c = E().chain;
    int n = env->GetArrayLength(arr);
    std::vector<int> o(n);
    env->GetIntArrayRegion(arr, 0, n, o.data());
    std::lock_guard<std::mutex> g(c.lock);
    c.order = o;
}

JNI(void, nativeSetInput)(JNIEnv*, jobject, jfloat gainDb, jint channel) {
    auto& e = E();
    e.inGain = dbToGain(gainDb); e.inChannelSel = std::clamp((int)channel, 0, 2);
}

JNI(void, nativeSetMaster)(JNIEnv*, jobject, jfloat db) { auto& c = E().chain; std::lock_guard<std::mutex> g(c.lock); c.master = dbToGain(db); }
JNI(void, nativeSetTunerMute)(JNIEnv*, jobject, jboolean m) { E().chain.mute = m; }

JNI(void, nativeSetBpm)(JNIEnv*, jobject, jfloat bpm) {
    auto& c = E().chain;
    std::lock_guard<std::mutex> g(c.lock);
    c.setBpm(bpm);
}

/** [entrada, saída L, saída R, carga da CPU, medidor de cada efeito...] — lê e zera os picos. */
JNI(void, nativeReadMeters)(JNIEnv* env, jobject, jfloatArray out) {
    auto& e = E();
    std::vector<float> v = { e.chain.inPeak.exchange(0), e.chain.outPeakL.exchange(0), e.chain.outPeakR.exchange(0), e.loadPeak.exchange(0) };
    for (float m : e.chain.fxMeters) v.push_back(m);
    env->SetFloatArrayRegion(out, 0, std::min((int)v.size(), (int)env->GetArrayLength(out)), v.data());
}

JNI(jfloat, nativeTuner)(JNIEnv*, jobject) { return E().chain.detectPitch(); }

/** IR da caixa: áudio mono já decodificado. Ajusta a taxa, corta em 0,5 s e normaliza. */
JNI(void, nativeLoadIR)(JNIEnv* env, jobject, jfloatArray data, jint rate) {
    int n = env->GetArrayLength(data);
    std::vector<float> src(n);
    env->GetFloatArrayRegion(data, 0, n, src.data());
    if (n > 0) E().chain.loadIR(src.data(), n, (float)rate);
}

/** [taxa, burst, buffer, canais de entrada, id saída, id entrada, latência total (décimos de ms),
 *   saída exclusiva, entrada exclusiva, saída MMAP, entrada MMAP, latência entrada, latência saída (décimos), burst entrada] */
/** Liga/desliga a gravação (zera a fila ao ligar). */
JNI(void, nativeRecord)(JNIEnv*, jobject, jboolean on) {
    auto& e = E();
    if (on) { e.recR.store(e.recW.load()); e.recDropped.store(0); }
    e.recording.store(on);
}

/** Copia o que foi gravado desde a última leitura: trincas L, R, DI. Retorna quantos floats (múltiplo de 3). */
JNI(jint, nativeRecRead)(JNIEnv* env, jobject, jfloatArray out) {
    auto& e = E();
    const uint32_t mask = (uint32_t)e.recBuf.size() - 1;
    const uint32_t r = e.recR.load(std::memory_order_relaxed), w = e.recW.load(std::memory_order_acquire);
    uint32_t n = std::min<uint32_t>(w - r, (uint32_t)env->GetArrayLength(out));
    n -= n % 3;
    const uint32_t first = std::min<uint32_t>(n, (uint32_t)e.recBuf.size() - (r & mask));
    env->SetFloatArrayRegion(out, 0, (jsize)first, e.recBuf.data() + (r & mask));
    if (n > first) env->SetFloatArrayRegion(out, (jsize)first, (jsize)(n - first), e.recBuf.data());
    e.recR.store(r + n, std::memory_order_release);
    return (jint)n;
}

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
