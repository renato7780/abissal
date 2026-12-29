#pragma once
#include "PluginProcessor.h"

struct AbissalLook : juce::LookAndFeel_V4
{
    AbissalLook();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;
};

class ScopeView : public juce::Component, private juce::Timer
{
public:
    explicit ScopeView(AbissalProcessor&);
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    AbissalProcessor& proc;
    std::array<float, AbissalProcessor::scopeSize> samples {};
    float level = 0;
};

// Conteudo em tamanho fixo; a janela so aplica escala.
class AbissalPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int w = 1040, h = 664;
    explicit AbissalPanel(AbissalProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Control
    {
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<APVTS::SliderAttachment> sliderLink;
        std::unique_ptr<APVTS::ComboBoxAttachment> comboLink;
        juce::String label;
        juce::Rectangle<int> labelArea;
    };
    struct Section { juce::String title; juce::Rectangle<int> area; std::vector<int> combos, knobs; };

    int addKnob(const char* id, const char* label);
    int addCombo(const char* id, const char* label);
    void step(int delta);
    void timerCallback() override;

    AbissalProcessor& proc;
    std::vector<Control> controls;
    std::vector<Section> sections;
    ScopeView scope;
    juce::ComboBox presets;
    juce::TextButton prev { "<" }, next { ">" }, dice { "Sortear" };
    juce::MidiKeyboardComponent keys;
};

class AbissalEditor : public juce::AudioProcessorEditor
{
public:
    explicit AbissalEditor(AbissalProcessor&);
    ~AbissalEditor() override;
    void resized() override;
private:
    AbissalLook look;
    AbissalPanel panel;
};
