#include "PluginProcessor.h"
#include "Presets.h"
#include <iostream>

// Uso: AbissalTests [pasta]  -> com pasta, grava WAVs de demonstracao e uma imagem da interface.
static int failures = 0;
static void check(bool ok, const juce::String& what)
{
    if (! ok) { ++failures; std::cout << "FALHOU: " << what << "\n"; }
}

struct Note { double on, off; int pitch; };

static juce::AudioBuffer<float> render(AbissalProcessor& p, const std::vector<Note>& notes, double seconds,
                                       double rate = 48000, int block = 256)
{
    p.setPlayConfigDetails(0, 2, rate, block);
    p.prepareToPlay(rate, block);
    const int total = (int) (seconds * rate);
    juce::AudioBuffer<float> out(2, total);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin(block, total - pos);
        juce::MidiBuffer midi;
        for (const auto& note : notes)
        {
            const int on = (int) (note.on * rate) - pos, off = (int) (note.off * rate) - pos;
            if (off >= 0 && off < n) midi.addEvent(juce::MidiMessage::noteOff(1, note.pitch), off);
            if (on >= 0 && on < n)   midi.addEvent(juce::MidiMessage::noteOn(1, note.pitch, 1.0f), on);
        }
        float* ch[] { out.getWritePointer(0, pos), out.getWritePointer(1, pos) };
        juce::AudioBuffer<float> view(ch, 2, n);
        p.processBlock(view, midi);
    }
    return out;
}

static double tone(const juce::AudioBuffer<float>& b, double hz, double rate, int start, int len)
{
    double re = 0, im = 0, sum = 0;
    for (int i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * i / len);
        const double a = juce::MathConstants<double>::twoPi * hz * i / rate;
        re += w * b.getSample(0, start + i) * std::cos(a);
        im += w * b.getSample(0, start + i) * std::sin(a);
        sum += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / sum;
}

static double lufsish(const juce::AudioBuffer<float>& b, int start, int len) { return juce::Decibels::gainToDecibels((double) b.getRMSLevel(0, start, len), -120.0); }

static void set(AbissalProcessor& p, const char* id, float v)
{
    auto* a = p.apvts.getParameter(id);
    a->setValueNotifyingHost(a->convertTo0to1(v));
}

static void writeWav(const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> s = f.createOutputStream();
    juce::WavAudioFormat fmt;
    auto w = fmt.createWriterFor(s, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    if (w) w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;
    juce::File dir;
    if (argc > 1 && argv[1][0] != '-') { dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]); dir.createDirectory(); }

    // Calcula o ganho que nivela cada preset: pico ate -2 dB e RMS (400 ms) ate -6 dB
    if (argc > 1 && juce::String(argv[1]) == "--calibrar")
    {
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            AbissalProcessor p;
            p.loadPreset(i);
            set(p, "gain", -18.0f);
            double peak = -120, rms = -120;
            for (int note : { 28, 33, 40 })
            {
                const auto b = render(p, { { 0, 2.0, note } }, 2.0);
                peak = juce::jmax(peak, (double) juce::Decibels::gainToDecibels(b.getMagnitude(0, b.getNumSamples())));
                for (int st = 0; st + 19200 <= b.getNumSamples(); st += 4800) rms = juce::jmax(rms, lufsish(b, st, 19200));
            }
            std::cout << juce::String(juce::jlimit(-30.0, 6.0, -18.0 + juce::jmin(-2.0 - peak, -6.0 - rms)), 1) << "\n";
        }
        return 0;
    }

    // Ids e valores dos presets existem e estao dentro da faixa
    {
        AbissalProcessor p;
        for (const auto& preset : factoryPresets())
            for (const auto& [id, v] : preset.values)
            {
                auto* a = p.apvts.getParameter(id);
                check(a != nullptr, juce::String("parametro ") + id);
                if (a) check(std::abs(a->convertFrom0to1(a->convertTo0to1(v)) - v) < 0.02f * juce::jmax(1.0f, std::abs(v)),
                             juce::String(preset.name) + " " + id);
            }
    }

    // Todo preset: sem NaN, sem estouro, com fundamental forte e silencio no fim
    juce::AudioBuffer<float> demo(2, 0);
    int index = 0;
    for (const auto& preset : factoryPresets())
    {
        AbissalProcessor p;
        p.loadPreset(index++);
        const auto b = render(p, { { 0, 1.5, 33 } }, 5.0);
        bool finite = true;
        for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite(b.getSample(0, i));
        const float peak = b.getMagnitude(0, 0, b.getNumSamples());
        // No ataque ou logo depois: ha presets muito curtos e outros de ataque lento
        const double f0 = juce::jmax(tone(b, 55.0, sr, 480, 4800), tone(b, 55.0, sr, 2400, 9600));
        const juce::String name(juce::String::fromUTF8(preset.name));
        std::cout << name.paddedRight(' ', 22) << " pico " << juce::String(juce::Decibels::gainToDecibels(peak), 1).paddedLeft(' ', 6)
                  << " dB   RMS " << juce::String(lufsish(b, 4800, 24000), 1).paddedLeft(' ', 6)
                  << " dB   fund. " << juce::String(juce::Decibels::gainToDecibels(f0), 1).paddedLeft(' ', 6) << " dB\n";
        check(finite, name + " NaN");
        check(peak < 0.9f && peak > 0.2f, name + " pico");
        check(f0 > 0.15, name + " fundamental fraca");
        check(b.getMagnitude(0, b.getNumSamples() - 2400, 2400) < 0.001f, name + " nao silencia");

        if (dir != juce::File())
        {
            // Frase curta: A0, A0, C1->G0 ligadas (mostra o glide)
            const auto phrase = render(p, { { 0, 0.7, 33 }, { 0.75, 1.0, 33 }, { 1.0, 1.55, 36 }, { 1.5, 2.3, 31 } }, 2.8);
            const int old = demo.getNumSamples();
            demo.setSize(2, old + phrase.getNumSamples(), true);
            for (int ch = 0; ch < 2; ++ch) demo.copyFrom(ch, old, phrase, ch, 0, phrase.getNumSamples());
        }
    }

    // Afinacao e pureza do seno, em varias taxas e tamanhos de bloco
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 32, 333, 1024 })
        {
            AbissalProcessor p;
            const auto b = render(p, { { 0, 2, 33 } }, 2, rate, block);
            const int st = (int) (0.5 * rate), len = (int) rate;
            const double f = tone(b, 55, rate, st, len);
            check(f > 0.6, "nivel do seno");
            for (double other : { 60.0, 50.0, 110.0, 165.0, 1000.0 })
                check(tone(b, other, rate, st, len) < f * 0.001, "pureza " + juce::String(other));
        }

    // Aliasing: serra saturada em nota aguda; energia entre harmonicos deve ser minima
    {
        AbissalProcessor p;
        set(p, "wave1", 3); set(p, "drive", 100); set(p, "driveType", 2);
        const auto b = render(p, { { 0, 2, 81 } }, 2);
        const double f = tone(b, 880, sr, 24000, 48000);
        double worst = 0;
        for (double hz = 110; hz < 20000; hz += 110)
            if (std::fmod(hz, 880.0) > 1) worst = juce::jmax(worst, tone(b, hz, sr, 24000, 48000));
        std::cout << "Aliasing (pior caso): " << juce::Decibels::gainToDecibels(worst / f) << " dB\n";
        check(worst < f * 0.003, "aliasing");
    }

    // Extremos: valores aleatorios em todos os parametros
    {
        juce::Random rng(42);
        for (int t = 0; t < 150; ++t)
        {
            AbissalProcessor p;
            for (auto* a : p.getParameters())
                a->setValueNotifyingHost(rng.nextInt(4) == 0 ? (float) rng.nextInt(2) : rng.nextFloat());
            const auto b = render(p, { { 0, 0.3, rng.nextInt(128) }, { 0.2, 0.5, rng.nextInt(128) }, { 0.5, 0.6, 33 } }, 0.8);
            const float m = b.getMagnitude(0, b.getNumSamples());
            check(std::isfinite(m) && m <= 1.0f, "extremo " + juce::String(t) + " = " + juce::String(m));
        }
    }

    // Botao Sortear sempre mantem o grave
    for (int t = 0; t < 60; ++t)
    {
        AbissalProcessor p;
        p.randomise();
        const auto b = render(p, { { 0, 1, 33 } }, 1);
        check(b.getMagnitude(0, 0, 24000) > 0.1f && b.getMagnitude(0, b.getNumSamples()) <= 1.0f, "sortear");
    }

    // Salvar e reabrir o projeto do Live devolve o mesmo som
    {
        AbissalProcessor a, c;
        a.loadPreset(9); set(a, "cutoff", 777);
        juce::MemoryBlock m;
        a.getStateInformation(m);
        c.setStateInformation(m.getData(), (int) m.getSize());
        check(c.getPresetIndex() == 9, "estado: preset");
        for (int i = 0; i < a.getParameters().size(); ++i)
            check(std::abs(a.getParameters()[i]->getValue() - c.getParameters()[i]->getValue()) < 1e-4f, "estado");
    }

    // Custo de CPU
    {
        AbissalProcessor p;
        p.loadPreset((int) factoryPresets().size() - 1);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        render(p, { { 0, 19, 33 } }, 20);
        std::cout << "CPU: " << (juce::Time::getMillisecondCounterHiRes() - t0) / 200.0 << "% de um nucleo\n";
    }

    if (dir != juce::File())
    {
        writeWav(dir.getChildFile("abissal-demo.wav"), demo, sr);
        AbissalProcessor p;
        p.loadPreset(17);
        render(p, { { 0, 5, 33 } }, 1.0);
        std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
        juce::Thread::sleep(200);
        juce::Timer::callPendingTimersSynchronously();
        const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
        const auto file = dir.getChildFile("interface.png");
        file.deleteFile();
        juce::FileOutputStream os(file);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }

    std::cout << (failures ? juce::String(failures) + " falha(s)\n" : juce::String("Tudo certo\n"));
    return failures ? 1 : 0;
}
