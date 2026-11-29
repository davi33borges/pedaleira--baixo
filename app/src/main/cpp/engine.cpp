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

    bool startAudio() {
        oboe::AudioStreamBuilder ob;
        ob.setDirection(oboe::Direction::Output)->setDeviceId(outDevice)
          ->setPerformanceMode(oboe::PerformanceMode::LowLatency)->setSharingMode(oboe::SharingMode::Exclusive)
          ->setFormat(oboe::AudioFormat::Float)->setChannelCount(oboe::ChannelCount::Stereo)
          ->setDataCallback(this)->setErrorCallback(this);
        oboe::Result r = ob.openStream(out);
        if (r != oboe::Result::OK && outDevice != 0) { ob.setDeviceId(0); r = ob.openStream(out); }
        if (r != oboe::Result::OK) { LOGE("saída: %s", oboe::convertToText(r)); return false; }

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
        for (int i = n; i < numOut; ++i) { o[i * 2] = 0; o[i * 2 + 1] = 0; }
        double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        Chain::storeMax(loadPeak, (float)(used / (numOut / chain.sampleRate)));
        return oboe::DataCallbackResult::Continue;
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
