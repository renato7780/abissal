#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace
{
juce::String utf(const char* s) { return juce::String::fromUTF8(s); }

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

void addFloat(Layout& l, const char* id, const char* name, float lo, float hi, float def,
              const char* unit, int decimals = 0, float centre = 0)
{
    juce::NormalisableRange<float> range(lo, hi);
    if (centre > lo) range.setSkewForCentre(centre);
    const juce::String u(unit);
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, 1 }, utf(name), range, def,
        juce::AudioParameterFloatAttributes().withLabel(u)
            .withStringFromValueFunction([decimals](float v, int) { return juce::String(v, decimals); })
            .withValueFromStringFunction([](const juce::String& t) { return t.replaceCharacter(',', '.').getFloatValue(); })));
}

void addInt(Layout& l, const char* id, const char* name, int lo, int hi, int def)
{
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { id, 1 }, utf(name), lo, hi, def));
}

void addChoice(Layout& l, const char* id, const char* name, const char* options, int def)
{
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, 1 }, utf(name),
        juce::StringArray::fromTokens(utf(options), "|", ""), def));
}

Layout makeLayout()
{
    Layout l;
    const char* waves = "Seno|Triângulo|Quadrada|Serra|Pulso";
    addChoice(l, "wave1", "Onda 1", waves, 0);
    addInt   (l, "oct1", "Oitava 1", -2, 2, 0);
    addFloat (l, "level1", "Nível 1", 0, 100, 100, "%");
    addFloat (l, "clean", "Sub limpo", 0, 100, 0, "%");
    addChoice(l, "wave2", "Onda 2", waves, 3);
    addInt   (l, "oct2", "Oitava 2", -1, 3, 1);
    addFloat (l, "level2", "Nível 2", 0, 100, 0, "%");
    addFloat (l, "detune", "Desafinação", 0, 50, 0, "ct", 1);
    addFloat (l, "fm", "FM", 0, 100, 0, "%");
    addFloat (l, "pitchAmt", "Queda de tom", 0, 48, 0, "st", 1);
    addFloat (l, "pitchDecay", "Tempo da queda", 5, 500, 60, "ms", 0, 80);
    addFloat (l, "click", "Clique", 0, 100, 0, "%");
    addFloat (l, "glide", "Glide", 0, 1000, 60, "ms", 0, 150);
    addChoice(l, "legato", "Legato", "Retrigger|Legato", 1);
    addChoice(l, "driveType", "Tipo de saturação", "Suave|Válvula|Duro|Dobra", 0);
    addFloat (l, "drive", "Saturação", 0, 100, 0, "%");
    addFloat (l, "cutoff", "Corte", 30, 12000, 12000, "Hz", 0, 500);
    addFloat (l, "reso", "Ressonância", 0, 100, 0, "%");
    addFloat (l, "envAmt", "Envelope do filtro", 0, 100, 0, "%");
    addFloat (l, "envDecay", "Decay do filtro", 10, 3000, 300, "ms", 0, 300);
    addChoice(l, "lfoRate", "Ritmo", "1/1|1/2|1/4.|1/4|1/4T|1/8.|1/8|1/8T|1/16|1/16T|1/32", 3);
    addChoice(l, "lfoShape", "Forma do LFO", "Seno|Triângulo|Rampa|Quadrada", 0);
    addChoice(l, "lfoDest", "Destino do LFO", "Filtro|Volume|FM", 0);
    addFloat (l, "lfoDepth", "Profundidade", 0, 100, 0, "%");
    addFloat (l, "attack", "Attack", 1, 2000, 3, "ms", 0, 120);
    addFloat (l, "decay", "Decay", 20, 8000, 400, "ms", 0, 800);
    addFloat (l, "sustain", "Sustain", 0, 100, 100, "%");
    addFloat (l, "release", "Release", 5, 4000, 80, "ms", 0, 300);
    addFloat (l, "velSens", "Sensib. velocity", 0, 100, 30, "%");
    addFloat (l, "gain", "Volume", -36, 12, 0, "dB", 1, -6);
    return l;
}
}

AbissalProcessor::AbissalProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Abissal", makeLayout())
{
    #define GET(id) r.id = apvts.getRawParameterValue(#id);
    GET(wave1) GET(oct1) GET(level1) GET(wave2) GET(oct2) GET(level2) GET(detune) GET(fm) GET(clean)
    GET(pitchAmt) GET(pitchDecay) GET(click) GET(glide) GET(legato) GET(driveType) GET(drive) GET(cutoff)
    GET(reso) GET(envAmt) GET(envDecay) GET(lfoRate) GET(lfoShape) GET(lfoDest) GET(lfoDepth) GET(attack)
    GET(decay) GET(sustain) GET(release) GET(velSens) GET(gain)
    #undef GET
    loadPreset(0);
}

bool AbissalProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void AbissalProcessor::prepareToPlay(double sampleRate, int maxBlock)
{
    rate = sampleRate;
    const int size = juce::jmax(maxBlock, 16);
    oversampling.initProcessing((size_t) size);
    oversampling.reset();
    mono.setSize(1, size);
    synth.prepare(sampleRate * osFactor, osFactor);
}

sub::Params AbissalProcessor::readParams() const
{
    auto pc = [](const std::atomic<float>* v) { return v->load() * 0.01f; };
    auto ms = [](const std::atomic<float>* v) { return v->load() * 0.001f; };
    auto in = [](const std::atomic<float>* v) { return juce::roundToInt(v->load()); };
    sub::Params p;
    p.wave1 = in(r.wave1); p.oct1 = in(r.oct1); p.level1 = pc(r.level1);
    p.wave2 = in(r.wave2); p.oct2 = in(r.oct2); p.level2 = pc(r.level2);
    p.detune = r.detune->load(); p.fm = pc(r.fm); p.clean = pc(r.clean);
    p.pitchAmt = r.pitchAmt->load(); p.pitchDecay = ms(r.pitchDecay); p.click = pc(r.click);
    p.glide = ms(r.glide); p.legato = in(r.legato) == 1;
    p.driveType = in(r.driveType); p.drive = pc(r.drive);
    p.cutoff = r.cutoff->load(); p.reso = pc(r.reso);
    p.envAmt = pc(r.envAmt) * 7.0f; p.envDecay = ms(r.envDecay);
    p.lfoShape = in(r.lfoShape); p.lfoDest = in(r.lfoDest); p.lfoDepth = pc(r.lfoDepth);
    p.attack = ms(r.attack); p.decay = ms(r.decay); p.sustain = pc(r.sustain); p.release = ms(r.release);
    p.velSens = pc(r.velSens); p.gain = juce::Decibels::decibelsToGain(r.gain->load());
    return p;
}

void AbissalProcessor::updateLfo()
{
    static constexpr double beats[] { 4, 2, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
    const double length = beats[juce::jlimit(0, 10, juce::roundToInt(r.lfoRate->load()))];
    double bpm = 120;
    bool locked = false;

    if (auto* host = getPlayHead())
        if (const auto pos = host->getPosition())
        {
            if (const auto b = pos->getBpm(); b && *b > 0)
                bpm = *b;
            if (const auto ppq = pos->getPpqPosition(); ppq && pos->getIsPlaying())
            {
                const double cycles = *ppq / length;
                synth.setLfoPhase((float) (cycles - std::floor(cycles)));
                locked = true;
            }
        }

    if (! locked)
        synth.setLfoFree();
    synth.setLfoIncrement((float) (bpm / 60.0 / length / (rate * osFactor)));
}

void AbissalProcessor::handleMidi(const juce::MidiMessage& m)
{
    if (m.isNoteOn())                synth.noteOn(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())          synth.noteOff(m.getNoteNumber());
    else if (m.isAllSoundOff())      synth.reset();
    else if (m.isAllNotesOff())      synth.allNotesOff();
    else if (m.isPitchWheel())       synth.setBend((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isControllerOfType(1)) synth.setModWheel((float) m.getControllerValue() / 127.0f);
}

void AbissalProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (total == 0 || mono.getNumSamples() == 0)
        return;

    keyboard.processNextMidiBuffer(midi, 0, total, true);
    synth.setParams(readParams());
    updateLfo();

    auto event = midi.begin();
    float top = 0;
    int writePos = scopePos.load(std::memory_order_relaxed);

    // Alguns hosts mandam blocos maiores que o combinado; processa em partes.
    for (int start = 0; start < total; start += mono.getNumSamples())
    {
        const int n = juce::jmin(mono.getNumSamples(), total - start);
        mono.clear();
        juce::dsp::AudioBlock<float> block(mono.getArrayOfWritePointers(), 1, (size_t) n);
        auto up = oversampling.processSamplesUp(block);
        auto* data = up.getChannelPointer(0);

        for (int i = 0; i < n; ++i)
        {
            for (; event != midi.end() && (*event).samplePosition <= start + i; ++event)
                handleMidi((*event).getMessage());
            for (int k = 0; k < osFactor; ++k)
                *data++ = synth.process();
        }

        oversampling.processSamplesDown(block);

        // O filtro de descida pode ultrapassar 1 em sinais muito quadrados: ultima protecao.
        juce::FloatVectorOperations::clip(mono.getWritePointer(0), mono.getReadPointer(0), -1.0f, 1.0f, n);

        const auto* src = mono.getReadPointer(0);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom(ch, start, src, n);

        for (int i = 0; i < n; ++i)
        {
            scope[(size_t) writePos].store(src[i], std::memory_order_relaxed);
            writePos = (writePos + 1) % scopeSize;
            top = juce::jmax(top, std::abs(src[i]));
        }
    }

    for (; event != midi.end(); ++event)
        handleMidi((*event).getMessage());

    scopePos.store(writePos, std::memory_order_release);
    if (top > peak.load()) peak.store(top);
    midi.clear();
}

void AbissalProcessor::setValue(const juce::String& id, float value)
{
    if (auto* param = apvts.getParameter(id))
    {
        const float target = param->convertTo0to1(value);
        if (juce::approximatelyEqual(target, param->getValue()))
            return;
        param->beginChangeGesture();
        param->setValueNotifyingHost(target);
        param->endChangeGesture();
    }
}

void AbissalProcessor::loadPreset(int index)
{
    const auto& presets = factoryPresets();
    if (! juce::isPositiveAndBelow(index, (int) presets.size()))
        return;

    std::map<juce::String, float> values;
    for (const auto& [id, v] : presets[(size_t) index].values)
        values[id] = v;

    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*>(p))
        {
            const auto it = values.find(param->paramID);
            setValue(param->paramID, it != values.end() ? it->second
                                                        : param->convertFrom0to1(param->getDefaultValue()));
        }
    apvts.state.setProperty("preset", index, nullptr);
}

int AbissalProcessor::getPresetIndex() const { return apvts.state.getProperty("preset", -1); }

void AbissalProcessor::randomise()
{
    auto& rng = juce::Random::getSystemRandom();
    auto range = [&rng](float a, float b) { return a + (b - a) * rng.nextFloat(); };
    auto chance = [&rng](float p) { return rng.nextFloat() < p; };

    // Parte de um preset e muda o resto dentro de faixas que ainda soam como sub.
    loadPreset(rng.nextInt((int) factoryPresets().size()));
    setValue("wave1", (float) rng.nextInt(5));
    setValue("wave2", (float) rng.nextInt(5));
    setValue("oct2", (float) rng.nextInt(3));
    setValue("level2", chance(0.6f) ? range(15, 70) : 0.0f);
    setValue("detune", chance(0.5f) ? range(4, 28) : 0.0f);
    setValue("fm", chance(0.35f) ? range(20, 65) : 0.0f);
    setValue("driveType", (float) rng.nextInt(4));
    setValue("drive", range(0, 60));
    setValue("cutoff", 120.0f * std::pow(18.0f, rng.nextFloat()));
    setValue("reso", range(0, 45));
    setValue("envAmt", chance(0.5f) ? range(10, 50) : 0.0f);
    setValue("clean", range(45, 70));    // garante o grave
    setValue("gain", -6.0f);
    apvts.state.setProperty("preset", -1, nullptr);
}

void AbissalProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    if (const auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, dest);
}

void AbissalProcessor::setStateInformation(const void* data, int size)
{
    if (const auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* AbissalProcessor::createEditor() { return new AbissalEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AbissalProcessor(); }
