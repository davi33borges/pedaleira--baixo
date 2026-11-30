#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <set>

using namespace juce;

static const std::set<std::string> kDefaultOn = { "comp", "eq", "amp", "cab" };

SonarBassProcessor::SonarBassProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Entrada", AudioChannelSet::stereo(), true)
                         .withOutput(juce::String::fromUTF8("Saída"), AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SONARBASS", createLayout())
{
    for (auto& c : ccMap) c.store(NONE);
    for (auto& e : chain.effects) {
        rawOn.push_back(apvts.getRawParameterValue(onId(*e)));
        std::vector<std::atomic<float>*> r;
        for (auto& p : e->params) r.push_back(apvts.getRawParameterValue(paramId(*e, p)));
        raw.push_back(r);
    }
    rawInput = apvts.getRawParameterValue("input");
    rawInChannel = apvts.getRawParameterValue("inchannel");
    rawMaster = apvts.getRawParameterValue("master");
}

SonarBassProcessor::~SonarBassProcessor() { stopRecording(); }

AudioProcessorValueTreeState::ParameterLayout SonarBassProcessor::createLayout() {
    AudioProcessorValueTreeState::ParameterLayout layout;
    int version = 1;
    for (auto& e : chain.effects) {
        const String name(CharPointer_UTF8(e->name.c_str()));
        layout.add(std::make_unique<AudioParameterBool>(ParameterID { onId(*e), version }, name + " ligado",
                                                        kDefaultOn.count(e->id) > 0));
        for (auto& p : e->params) {
            const String pname = name + juce::String::fromUTF8(" · ") + String(CharPointer_UTF8(p.name.c_str()));
            const ParameterID id { paramId(*e, p), version };
            if (p.type == fx::CHOICE) {
                StringArray ch = StringArray::fromTokens(String(CharPointer_UTF8(p.choices.c_str())), "|", "");
                layout.add(std::make_unique<AudioParameterChoice>(id, pname, ch, (int)p.def));
            } else if (p.type == fx::TOGGLE) {
                layout.add(std::make_unique<AudioParameterBool>(id, pname, p.def > 0.5f));
            } else {
                NormalisableRange<float> range(p.min, p.max);
                if (p.log && p.min > 0) {
                    range = NormalisableRange<float>(p.min, p.max,
                        [](float s, float e2, float n) { return s * std::pow(e2 / s, n); },
                        [](float s, float e2, float v) { return std::log(v / s) / std::log(e2 / s); });
                }
                const String unit(CharPointer_UTF8(p.unit.c_str()));
                layout.add(std::make_unique<AudioParameterFloat>(id, pname, range, p.def,
                    AudioParameterFloatAttributes().withLabel(unit)));
            }
        }
    }
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { "input", version }, "Ganho de entrada",
        NormalisableRange<float>(-12.f, 24.f), 0.f, AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { "inchannel", version }, "Canal de entrada",
        StringArray { "Entrada 1", "Entrada 2", "1 + 2" }, 0));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { "master", version }, "Volume geral",
        NormalisableRange<float>(-40.f, 6.f), 0.f, AudioParameterFloatAttributes().withLabel("dB")));
    return layout;
}

bool SonarBassProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo())
        && (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo());
}

void SonarBassProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const bool rateChanged = std::abs(sampleRate - currentSampleRate) > 1;
    currentSampleRate = sampleRate;
    const size_t n = (size_t)std::max(samplesPerBlock, 4096);
    {
        std::lock_guard<std::mutex> g(chain.lock);
        mono.assign(n, 0.f); outL.assign(n, 0.f); outR.assign(n, 0.f);
        chain.prepare((float)sampleRate);
        for (auto& e : chain.effects) for (size_t p = 0; p < e->v.size(); ++p) e->v[p] = std::nanf("");   // força reaplicar tudo
    }
    if (rateChanged && irFile.existsAsFile()) loadIR(irFile);
}

void SonarBassProcessor::syncParams() {
    for (size_t f = 0; f < chain.effects.size(); ++f) {
        auto& e = *chain.effects[f];
        bool changed = false;
        for (size_t p = 0; p < e.v.size(); ++p) {
            float v = raw[f][p]->load();
            if (!(v == e.v[p])) { e.v[p] = std::clamp(v, e.params[p].min, e.params[p].max); changed = true; }
        }
        if (changed) e.update();
        chain.setOnUnlocked((int)f, rawOn[f]->load() > 0.5f);
    }
    chain.master = fx::dbToGain(rawMaster->load());
}

void SonarBassProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    ScopedNoDenormals noDenormals;
    const auto t0 = Time::getHighResolutionTicks();
    const int n = buffer.getNumSamples();
    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels();

    // ---- MIDI: aprender e aplicar mapeamentos de CC ----
    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (!m.isController()) continue;
        const int key = (m.getChannel() - 1) * 128 + m.getControllerNumber();
        const int val = m.getControllerValue();
        const int lt = learnTarget.load();
        if (lt != NONE) {
            for (auto& c : ccMap) if (c.load() == lt) c.store(NONE);
            ccMap[(size_t)key].store(lt);
            learnTarget.store(NONE);
            continue;
        }
        const int t = ccMap[(size_t)key].load();
        if (t == NONE) continue;
        if (t >= 0) {
            if (auto* prm = getParameters()[t]) {
                const bool isBool = dynamic_cast<AudioParameterBool*>(prm) != nullptr;
                prm->setValueNotifyingHost(isBool ? (val >= 64 ? 1.f : 0.f) : val / 127.f);
            }
        } else if (val > 0) {
            if (t == PRESET_PREV) ++pendingPrev; else if (t == PRESET_NEXT) ++pendingNext;
            else if (t == TAP) ++pendingTap; else if (t == TUNER) ++pendingTuner; else if (t == RECORD) ++pendingRec;
        }
    }

    // ---- tempo: no DAW segue o andamento do projeto; no app, o TAP ----
    float useBpm = bpm.load();
    if (wrapperType != wrapperType_Standalone)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) useBpm = (float)*b;

    std::unique_lock<std::mutex> g(chain.lock, std::try_to_lock);
    if (!g.owns_lock() || mono.empty()) { buffer.clear(); return; }
    syncParams();
    if (useBpm != lastBpm) { chain.setBpm(useBpm); lastBpm = useBpm; }

    const float inGain = fx::dbToGain(rawInput->load());
    const int sel = (int)rawInChannel->load();
    for (int done = 0; done < n; done += (int)mono.size()) {
        const int m = std::min((int)mono.size(), n - done);
        const float* a = nIn > 0 ? buffer.getReadPointer(0, done) : nullptr;
        const float* b = nIn > 1 ? buffer.getReadPointer(1, done) : a;
        for (int i = 0; i < m; ++i) {
            float x = 0;
            if (a) x = sel == 0 ? a[i] : sel == 1 ? b[i] : (a[i] + b[i]) * 0.5f;
            mono[(size_t)i] = x * inGain;
        }
        chain.process(mono.data(), outL.data(), outR.data(), m, true);
        {
            const ScopedLock sl(writerLock);
            if (auto* w = activeWet.load()) {
                const float* ch[2] = { outL.data(), outR.data() };
                w->write(ch, m);
                if (auto* d = activeDi.load()) { const float* dch[1] = { mono.data() }; d->write(dch, m); }
                recFrames += m;
            }
        }
        if (nOut >= 2) {
            buffer.copyFrom(0, done, outL.data(), m);
            buffer.copyFrom(1, done, outR.data(), m);
        } else if (nOut == 1) {
            auto* o = buffer.getWritePointer(0, done);
            for (int i = 0; i < m; ++i) o[i] = (outL[(size_t)i] + outR[(size_t)i]) * 0.5f;
        }
    }
    for (int c = 2; c < nOut; ++c) buffer.clear(c, 0, n);

    const double used = Time::highResolutionTicksToSeconds(Time::getHighResolutionTicks() - t0);
    const float load = (float)(used / (n / currentSampleRate));
    if (load > cpuLoad.load()) cpuLoad.store(load);
}

// ------------------------------------------------------------------ pedaleira

bool SonarBassProcessor::isOn(int fx) const { return rawOn[(size_t)fx]->load() > 0.5f; }

void SonarBassProcessor::setOn(int fx, bool on) {
    if (auto* p = apvts.getParameter(onId(*chain.effects[(size_t)fx]))) p->setValueNotifyingHost(on ? 1.f : 0.f);
}

float SonarBassProcessor::getValue(int fx, int p) const { return raw[(size_t)fx][(size_t)p]->load(); }

void SonarBassProcessor::setValue(int fx, int p, float v) {
    auto& e = *chain.effects[(size_t)fx];
    if (auto* prm = apvts.getParameter(paramId(e, e.params[(size_t)p])))
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
}

std::vector<int> SonarBassProcessor::getOrder() { std::lock_guard<std::mutex> g(chain.lock); return chain.order; }

void SonarBassProcessor::move(int fx, int dir) {
    std::lock_guard<std::mutex> g(chain.lock);
    auto& o = chain.order;
    auto it = std::find(o.begin(), o.end(), fx);
    if (it == o.end()) return;
    const int pos = (int)(it - o.begin()), to = pos + dir;
    if (to < 0 || to >= (int)o.size()) return;
    std::swap(o[(size_t)pos], o[(size_t)to]);
}

void SonarBassProcessor::resetFx(int fx) {
    auto& e = *chain.effects[(size_t)fx];
    for (auto& p : e.params)
        if (auto* prm = apvts.getParameter(paramId(e, p))) prm->setValueNotifyingHost(prm->getDefaultValue());
}

int SonarBassProcessor::paramIndex(int fx, int p) const {
    auto& e = *chain.effects[(size_t)fx];
    if (auto* prm = dynamic_cast<AudioProcessorParameterWithID*>(apvts.getParameter(paramId(e, e.params[(size_t)p]))))
        return prm->getParameterIndex();
    return NONE;
}

int SonarBassProcessor::onIndex(int fx) const {
    if (auto* prm = dynamic_cast<AudioProcessorParameterWithID*>(apvts.getParameter(onId(*chain.effects[(size_t)fx]))))
        return prm->getParameterIndex();
    return NONE;
}

juce::String SonarBassProcessor::mappingLabel(int target) const {
    for (size_t k = 0; k < ccMap.size(); ++k)
        if (ccMap[k].load() == target) {
            const int ch = (int)k / 128 + 1, cc = (int)k % 128;
            return "CC " + String(cc) + (ch != 1 ? " c" + String(ch) : String());
        }
    return {};
}

void SonarBassProcessor::clearMapping(int target) { for (auto& c : ccMap) if (c.load() == target) c.store(NONE); }

void SonarBassProcessor::tap() {
    const int64_t now = Time::currentTimeMillis();
    if (!taps.empty() && now - taps.back() > 2000) taps.clear();
    taps.push_back(now);
    if (taps.size() > 5) taps.erase(taps.begin());
    if (taps.size() >= 2) {
        const float avg = (float)(taps.back() - taps.front()) / (float)(taps.size() - 1);
        bpm.store(jlimit(30.f, 300.f, 60000.f / avg));
    }
}

// ------------------------------------------------------------------ gravação

File SonarBassProcessor::recordingsFolder() const {
    auto d = File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("SonarBass")
                 .getChildFile(String::fromUTF8("Gravações"));
    d.createDirectory();
    return d;
}

static std::unique_ptr<AudioFormatWriter::ThreadedWriter> makeWriter(const File& f, double sr, int ch, TimeSliceThread& t) {
    f.deleteFile();
    auto* os = f.createOutputStream().release();
    if (!os) return nullptr;
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w(wav.createWriterFor(os, sr, (unsigned int)ch, 24, {}, 0));
    if (!w) { delete os; return nullptr; }
    return std::make_unique<AudioFormatWriter::ThreadedWriter>(w.release(), t, 48000 * 4);
}

bool SonarBassProcessor::startRecording() {
    stopRecording();
    recThread.startThread();
    const String stamp = Time::getCurrentTime().formatted("%Y-%m-%d_%H-%M-%S");
    auto wetFile = recordingsFolder().getChildFile("SonarBass_" + stamp + ".wav");
    wetWriter = makeWriter(wetFile, currentSampleRate, 2, recThread);
    if (!wetWriter) return false;
    if (recordDi) diWriter = makeWriter(recordingsFolder().getChildFile("SonarBass_" + stamp + "_DI.wav"), currentSampleRate, 1, recThread);
    lastRecording = wetFile;
    recFrames = 0;
    const ScopedLock sl(writerLock);
    activeDi = diWriter.get();
    activeWet = wetWriter.get();
    return true;
}

void SonarBassProcessor::stopRecording() {
    {
        const ScopedLock sl(writerLock);
        activeWet = nullptr; activeDi = nullptr;
    }
    wetWriter.reset(); diWriter.reset();   // termina de gravar no disco e fecha os arquivos
}

double SonarBassProcessor::recordingSeconds() const { return recFrames.load() / currentSampleRate; }

// ------------------------------------------------------------------ IR

bool SonarBassProcessor::loadIR(const File& f) {
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r(fm.createReaderFor(f));
    if (!r || r->lengthInSamples <= 0) return false;
    const int len = (int)std::min<int64>(r->lengthInSamples, (int64)(r->sampleRate * 2));
    AudioBuffer<float> b((int)r->numChannels, len);
    r->read(&b, 0, len, 0, true, true);
    std::vector<float> m((size_t)len, 0.f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < len; ++i) m[(size_t)i] += b.getSample(c, i) / (float)b.getNumChannels();
    chain.loadIR(m.data(), len, (float)r->sampleRate);
    irFile = f;
    const int cab = chain.indexOf("cab");
    if (cab >= 0) setValue(cab, 0, 4.f);   // "IR carregado"
    return true;
}

// ------------------------------------------------------------------ presets

File SonarBassProcessor::presetsFolder() const {
    auto d = File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("SonarBass").getChildFile("Presets");
    d.createDirectory();
    return d;
}

Array<File> SonarBassProcessor::listPresets() const {
    auto files = presetsFolder().findChildFiles(File::findFiles, false, "*.json");
    files.sort();
    return files;
}

var SonarBassProcessor::toJson() {
    auto* root = new DynamicObject();
    root->setProperty("name", presetName);
    Array<var> ord;
    for (int i : getOrder()) ord.add(String(chain.effects[(size_t)i]->id));
    root->setProperty("order", ord);
    auto* fxo = new DynamicObject();
    for (size_t f = 0; f < chain.effects.size(); ++f) {
        auto* s = new DynamicObject();
        s->setProperty("on", isOn((int)f));
        Array<var> v;
        for (size_t p = 0; p < chain.effects[f]->params.size(); ++p) v.add(getValue((int)f, (int)p));
        s->setProperty("v", v);
        fxo->setProperty(Identifier(String(chain.effects[f]->id)), var(s));
    }
    root->setProperty("fx", var(fxo));
    return var(root);
}

void SonarBassProcessor::fromJson(const var& v) {
    presetName = v.getProperty("name", "Preset").toString();
    std::vector<int> ord;
    if (auto* a = v.getProperty("order", var()).getArray())
        for (auto& id : *a) { int i = chain.indexOf(id.toString().toStdString()); if (i >= 0) ord.push_back(i); }
    for (int i = 0; i < (int)chain.effects.size(); ++i) if (std::find(ord.begin(), ord.end(), i) == ord.end()) ord.push_back(i);
    { std::lock_guard<std::mutex> g(chain.lock); chain.order = ord; }
    const var fxo = v.getProperty("fx", var());
    for (size_t f = 0; f < chain.effects.size(); ++f) {
        auto& e = *chain.effects[f];
        const var s = fxo.getProperty(Identifier(String(e.id)), var());
        setOn((int)f, s.isVoid() ? kDefaultOn.count(e.id) > 0 : (bool)s.getProperty("on", false));
        const auto* vals = s.getProperty("v", var()).getArray();
        for (size_t p = 0; p < e.params.size(); ++p)
            setValue((int)f, (int)p, vals && (int)p < vals->size() ? (float)(double)(*vals)[(int)p] : e.params[p].def);
    }
}

void SonarBassProcessor::savePreset(const String& name) {
    presetName = name.trim().isEmpty() ? String("Preset") : name.trim();
    auto file = presetsFolder().getChildFile(File::createLegalFileName(presetName) + ".json");
    file.replaceWithText(JSON::toString(toJson()));
    presetIndex = listPresets().indexOf(file);
}

bool SonarBassProcessor::loadPreset(const File& f) {
    auto v = JSON::parse(f);
    if (!v.isObject()) return false;
    fromJson(v);
    presetIndex = listPresets().indexOf(f);
    return true;
}

void SonarBassProcessor::stepPreset(int dir) {
    auto all = listPresets();
    if (all.isEmpty()) return;
    int i = presetIndex < 0 ? (dir > 0 ? 0 : all.size() - 1) : (presetIndex + dir + all.size()) % all.size();
    loadPreset(all[i]);
}

void SonarBassProcessor::newPreset() {
    auto* root = new DynamicObject();
    root->setProperty("name", "Novo");
    fromJson(var(root));
    presetIndex = -1;
}

// ------------------------------------------------------------------ estado (projeto do DAW / reabrir o app)

void SonarBassProcessor::getStateInformation(MemoryBlock& dest) {
    auto state = apvts.copyState();
    std::unique_ptr<XmlElement> xml(state.createXml());
    StringArray ord;
    for (int i : getOrder()) ord.add(String(chain.effects[(size_t)i]->id));
    xml->setAttribute("order", ord.joinIntoString(","));
    xml->setAttribute("preset", presetName);
    xml->setAttribute("ir", irFile.getFullPathName());
    xml->setAttribute("bpm", (double)bpm.load());
    xml->setAttribute("refA", (double)refA);
    xml->setAttribute("tunerMute", tunerMute);
    xml->setAttribute("recordDi", recordDi);
    StringArray maps;
    for (size_t k = 0; k < ccMap.size(); ++k) if (ccMap[k].load() != NONE) maps.add(String((int)k) + ":" + String(ccMap[k].load()));
    xml->setAttribute("midi", maps.joinIntoString(";"));
    copyXmlToBinary(*xml, dest);
}

void SonarBassProcessor::setStateInformation(const void* data, int size) {
    std::unique_ptr<XmlElement> xml(getXmlFromBinary(data, size));
    if (!xml) return;
    apvts.replaceState(ValueTree::fromXml(*xml));
    std::vector<int> ord;
    for (auto& id : StringArray::fromTokens(xml->getStringAttribute("order"), ",", "")) {
        int i = chain.indexOf(id.toStdString()); if (i >= 0) ord.push_back(i);
    }
    for (int i = 0; i < (int)chain.effects.size(); ++i) if (std::find(ord.begin(), ord.end(), i) == ord.end()) ord.push_back(i);
    { std::lock_guard<std::mutex> g(chain.lock); chain.order = ord; }
    presetName = xml->getStringAttribute("preset", "Novo");
    bpm.store((float)xml->getDoubleAttribute("bpm", 120));
    refA = (float)xml->getDoubleAttribute("refA", 440);
    tunerMute = xml->getBoolAttribute("tunerMute", true);
    recordDi = xml->getBoolAttribute("recordDi", false);
    for (auto& c : ccMap) c.store(NONE);
    for (auto& m : StringArray::fromTokens(xml->getStringAttribute("midi"), ";", "")) {
        const int k = m.upToFirstOccurrenceOf(":", false, false).getIntValue();
        if (k >= 0 && k < (int)ccMap.size()) ccMap[(size_t)k].store(m.fromFirstOccurrenceOf(":", false, false).getIntValue());
    }
    File ir(xml->getStringAttribute("ir"));
    if (ir.existsAsFile()) loadIR(ir);
    presetIndex = -1;
    auto all = listPresets();
    for (int i = 0; i < all.size(); ++i) if (all[i].getFileNameWithoutExtension() == File::createLegalFileName(presetName)) presetIndex = i;
}

AudioProcessorEditor* SonarBassProcessor::createEditor() { return new SonarBassEditor(*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SonarBassProcessor(); }
