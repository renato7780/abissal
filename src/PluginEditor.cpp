#include "PluginEditor.h"
#include "Presets.h"

namespace
{
const juce::Colour ink { 0xff0a1216 }, card { 0xff121f25 }, line { 0xff24383f }, field { 0xff0d181d },
                   text { 0xffe6efec }, soft { 0xff8fa5a6 }, glow { 0xffffa24a };
juce::Font font(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}
juce::String utf(const char* s) { return juce::String::fromUTF8(s); }
}

AbissalLook::AbissalLook()
{
    setColour(juce::ResizableWindow::backgroundColourId, ink);
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::ComboBox::arrowColourId, soft);
    setColour(juce::PopupMenu::backgroundColourId, card);
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::headerTextColourId, glow);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, line);
    setColour(juce::PopupMenu::highlightedTextColourId, text);
    setColour(juce::Slider::textBoxTextColourId, soft);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxHighlightColourId, line);
    setColour(juce::TextEditor::focusedOutlineColourId, glow);
    setColour(juce::TextEditor::backgroundColourId, field);
    setColour(juce::TextButton::textColourOffId, text);
    setColour(juce::CaretComponent::caretColourId, glow);
}

juce::Font AbissalLook::getComboBoxFont(juce::ComboBox&) { return font(14.0f); }
juce::Font AbissalLook::getTextButtonFont(juce::TextButton&, int) { return font(14.0f); }

void AbissalLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                                   float start, float end, juce::Slider& s)
{
    const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 3.0f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);

    juce::Path track, value;
    track.addCentredArc(c.x, c.y, radius, radius, 0, start, end, true);
    value.addCentredArc(c.x, c.y, radius, radius, 0, start, angle, true);
    const juce::PathStrokeType stroke(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour(line);
    g.strokePath(track, stroke);
    g.setColour(glow);
    if (pos > 0.001f) g.strokePath(value, stroke);

    const float body = radius - 6.0f;
    g.setColour(s.isMouseOverOrDragging() ? juce::Colour(0xff2c434b) : juce::Colour(0xff21343b));
    g.fillEllipse(juce::Rectangle<float>(body * 2, body * 2).withCentre(c));
    g.setColour(text);
    g.drawLine({ c.getPointOnCircumference(body * 0.4f, angle), c.getPointOnCircumference(body - 2.0f, angle) }, 2.2f);
}

void AbissalLook::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto b = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    g.setColour(field);
    g.fillRoundedRectangle(b, 4);
    g.setColour(box.isMouseOver(true) ? soft : line);
    g.drawRoundedRectangle(b, 4, 1);
    juce::Path p;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    p.startNewSubPath(cx - 4, cy - 2); p.lineTo(cx, cy + 2); p.lineTo(cx + 4, cy - 2);
    g.setColour(soft);
    g.strokePath(p, juce::PathStrokeType(1.5f));
}

void AbissalLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(down ? line : field);
    g.fillRoundedRectangle(r, 4);
    g.setColour(over ? soft : line);
    g.drawRoundedRectangle(r, 4, 1);
}

//==============================================================================
ScopeView::ScopeView(AbissalProcessor& p) : proc(p) { setInterceptsMouseClicks(false, false); startTimerHz(30); }

void ScopeView::timerCallback()
{
    const int pos = proc.scopePos.load(std::memory_order_acquire);
    for (int i = 0; i < AbissalProcessor::scopeSize; ++i)
        samples[(size_t) i] = proc.scope[(size_t) ((pos + i) % AbissalProcessor::scopeSize)].load(std::memory_order_relaxed);
    level = juce::jmax(proc.peak.exchange(0.0f), level * 0.86f);
    repaint();
}

void ScopeView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(field);
    g.fillRoundedRectangle(area, 6);
    auto meter = area.removeFromRight(24).reduced(8, 10);
    area.reduce(12, 8);

    g.setColour(line);
    g.drawHorizontalLine(juce::roundToInt(area.getCentreY()), area.getX(), area.getRight());

    // Comeca num cruzamento por zero para a onda ficar parada na tela
    constexpr int size = AbissalProcessor::scopeSize;
    const int span = juce::jmin(size / 2, juce::roundToInt(proc.getSampleRate() * 0.08));
    if (span < 16) return;
    int start = size - span;
    for (int i = start; i > 1; --i)
        if (samples[(size_t) i - 1] < 0 && samples[(size_t) i] >= 0) { start = i; break; }

    juce::Path wave;
    const int points = juce::roundToInt(area.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const float v = samples[(size_t) juce::jmin(size - 1, start + i * (span - 1) / points)];
        const float x = area.getX() + (float) i, y = area.getCentreY() - v * area.getHeight() * 0.5f;
        if (i == 0) wave.startNewSubPath(x, y); else wave.lineTo(x, y);
    }
    g.setColour(glow);
    g.strokePath(wave, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved));

    g.setColour(line);
    g.fillRoundedRectangle(meter, 3);
    const float db = juce::Decibels::gainToDecibels(level, -48.0f);
    g.setColour(level > 0.8f ? juce::Colour(0xffff6a4a) : glow);
    g.fillRoundedRectangle(meter.removeFromBottom(meter.getHeight() * juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f)), 3);
}

//==============================================================================
AbissalPanel::AbissalPanel(AbissalProcessor& p)
    : proc(p), scope(p), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    controls.reserve(40);
    auto K = [this](const char* id, const char* l) { return addKnob(id, l); };
    auto C = [this](const char* id, const char* l) { return addCombo(id, l); };

    sections.push_back({ "Oscilador 1", {}, { C("wave1", "Onda") }, { K("oct1", "Oitava"), K("level1", "Nível"), K("clean", "Sub limpo") } });
    sections.push_back({ "Oscilador 2", {}, { C("wave2", "Onda") }, { K("oct2", "Oitava"), K("level2", "Nível"), K("detune", "Desafinar"), K("fm", "FM") } });
    sections.push_back({ "Ataque e tom", {}, { C("legato", "Legato") }, { K("pitchAmt", "Queda"), K("pitchDecay", "Tempo"), K("click", "Clique"), K("glide", "Glide") } });
    sections.push_back({ utf("Saturação"), {}, { C("driveType", "Tipo") }, { K("drive", "Drive") } });
    sections.push_back({ "Filtro", {}, {}, { K("cutoff", "Corte"), K("reso", "Resson."), K("envAmt", "Envelope"), K("envDecay", "Decay") } });
    sections.push_back({ "Wobble", {}, { C("lfoRate", "Ritmo"), C("lfoShape", "Forma"), C("lfoDest", "Destino") }, { K("lfoDepth", "Profund.") } });
    sections.push_back({ "Volume", {}, {}, { K("attack", "Attack"), K("decay", "Decay"), K("sustain", "Sustain"), K("release", "Release") } });
    sections.push_back({ utf("Saída"), {}, {}, { K("velSens", "Velocity"), K("gain", "Volume") } });

    addAndMakeVisible(scope);

    juce::String category;
    int id = 1;
    for (const auto& preset : factoryPresets())
    {
        if (category != utf(preset.category))
        {
            category = utf(preset.category);
            presets.addSectionHeading(category);
        }
        presets.addItem(utf(preset.name), id++);
    }
    presets.setTextWhenNothingSelected("Som sorteado");
    presets.onChange = [this]
    {
        const int index = presets.getSelectedId() - 1;
        if (index >= 0 && index != proc.getPresetIndex()) proc.loadPreset(index);
    };
    addAndMakeVisible(presets);
    prev.setTitle("Preset anterior");
    next.setTitle(utf("Próximo preset"));
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    dice.onClick = [this] { proc.randomise(); timerCallback(); };
    for (auto* b : { &prev, &next, &dice })
    {
        b->setWantsKeyboardFocus(false);
        addAndMakeVisible(b);
    }

    keys.setAvailableRange(12, 72);
    keys.setLowestVisibleKey(12);
    keys.setOctaveForMiddleC(3);           // mesma numeracao do Ableton Live
    keys.setWantsKeyboardFocus(false);     // nao rouba os atalhos do host
    keys.setScrollButtonsVisible(false);
    keys.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour(0xffd5dedb));
    keys.setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff16242a));
    keys.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, glow);
    keys.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, glow.withAlpha(0.4f));
    keys.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour(0xff8c9b9a));
    addAndMakeVisible(keys);

    setSize(w, h);
    timerCallback();
    startTimerHz(8);
}

int AbissalPanel::addKnob(const char* id, const char* label)
{
    Control c;
    c.label = utf(label);
    c.slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    c.slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 66, 18);
    c.sliderLink = std::make_unique<APVTS::SliderAttachment>(proc.apvts, id, *c.slider);
    auto* param = proc.apvts.getParameter(id);
    if (param->getLabel().isNotEmpty())
        c.slider->setTextValueSuffix(" " + param->getLabel());
    c.slider->setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
    c.slider->setTitle(param->getName(64));
    c.slider->setTooltip(param->getName(64));
    addAndMakeVisible(*c.slider);
    controls.push_back(std::move(c));
    return (int) controls.size() - 1;
}

int AbissalPanel::addCombo(const char* id, const char* label)
{
    Control c;
    c.label = utf(label);
    c.combo = std::make_unique<juce::ComboBox>();
    auto* param = proc.apvts.getParameter(id);
    c.combo->addItemList(param->getAllValueStrings(), 1);
    c.combo->setTitle(param->getName(64));
    c.comboLink = std::make_unique<APVTS::ComboBoxAttachment>(proc.apvts, id, *c.combo);
    addAndMakeVisible(*c.combo);
    controls.push_back(std::move(c));
    return (int) controls.size() - 1;
}

void AbissalPanel::step(int delta)
{
    const int n = (int) factoryPresets().size();
    const int current = proc.getPresetIndex();
    proc.loadPreset(current < 0 ? 0 : (current + delta + n) % n);
    timerCallback();
}

void AbissalPanel::timerCallback()
{
    const int id = proc.getPresetIndex() + 1;
    if (presets.getSelectedId() != id)
        presets.setSelectedId(id, juce::dontSendNotification);
}

void AbissalPanel::resized()
{
    auto area = getLocalBounds().reduced(16);
    auto header = area.removeFromTop(34);
    header.removeFromLeft(270);
    dice.setBounds(header.removeFromRight(90));
    header.removeFromRight(8);
    next.setBounds(header.removeFromRight(36));
    header.removeFromRight(4);
    prev.setBounds(header.removeFromRight(36));
    header.removeFromRight(8);
    presets.setBounds(header.removeFromRight(280));

    area.removeFromTop(12);
    scope.setBounds(area.removeFromTop(104));
    area.removeFromTop(10);
    keys.setBounds(area.removeFromBottom(78));
    keys.setKeyWidth((float) keys.getWidth() / 36.0f);
    area.removeFromBottom(10);

    constexpr int gap = 10, knobW = 72;
    const int rowH = (area.getHeight() - gap) / 2;
    size_t s = 0;
    for (int row = 0; row < 2; ++row)
    {
        auto rowArea = area.removeFromTop(rowH);
        area.removeFromTop(gap);
        // Largura proporcional ao numero de knobs de cada secao
        static constexpr int widths[2][4] { { 236, 310, 310, 0 }, { 310, 236, 310, 0 } };
        for (int col = 0; col < 4; ++col, ++s)
        {
            auto& sec = sections[s];
            sec.area = col == 3 ? rowArea : rowArea.removeFromLeft(widths[row][col]);
            rowArea.removeFromLeft(gap);
            auto inner = sec.area.reduced(10, 10);
            inner.removeFromTop(24);

            if (sec.combos.size() == 3)             // Wobble: menus empilhados + um knob
            {
                auto left = inner.removeFromLeft(136);
                for (int c : sec.combos)
                {
                    auto r = left.removeFromTop(28);
                    left.removeFromTop(8);
                    controls[(size_t) c].labelArea = r.removeFromLeft(50);
                    controls[(size_t) c].combo->setBounds(r);
                }
            }
            else if (sec.combos.size() == 1 && sec.area.getWidth() < 200)
            {
                // Secao estreita: menu abaixo do titulo
                controls[(size_t) sec.combos[0]].combo->setBounds(inner.removeFromTop(26));
                inner.removeFromTop(4);
            }
            else if (sec.combos.size() == 1)
            {
                // Na linha do titulo
                controls[(size_t) sec.combos[0]].combo->setBounds(sec.area.getRight() - 122, sec.area.getY() + 8, 112, 26);
            }

            const int n = (int) sec.knobs.size();
            auto strip = inner.withSizeKeepingCentre(juce::jmin(inner.getWidth(), n * knobW), 104);
            const int each = strip.getWidth() / n;
            for (int k : sec.knobs)
            {
                auto cell = strip.removeFromLeft(each);
                controls[(size_t) k].labelArea = cell.removeFromTop(20);
                controls[(size_t) k].slider->setBounds(cell);
            }
        }
    }
}

void AbissalPanel::paint(juce::Graphics& g)
{
    g.fillAll(ink);
    g.setColour(text);
    g.setFont(font(30.0f, true));
    g.drawText("Abissal", 16, 14, 130, 36, juce::Justification::centredLeft);
    g.setColour(soft);
    g.setFont(font(14.0f));
    g.drawText("sintetizador de sub-bass", 134, 18, 170, 34, juce::Justification::centredLeft);

    for (const auto& s : sections)
    {
        g.setColour(card);
        g.fillRoundedRectangle(s.area.toFloat(), 6);
        g.setColour(text);
        g.setFont(font(16.0f, true));
        g.drawText(s.title, s.area.getX() + 12, s.area.getY() + 8, 150, 26, juce::Justification::centredLeft);
    }
    g.setFont(font(13.5f));
    g.setColour(soft);
    for (const auto& c : controls)
        if (! c.labelArea.isEmpty())
            g.drawText(c.label, c.labelArea, c.slider ? juce::Justification::centred : juce::Justification::centredLeft);
}

//==============================================================================
AbissalEditor::AbissalEditor(AbissalProcessor& p) : AudioProcessorEditor(p), panel(p)
{
    addAndMakeVisible(panel);
    setLookAndFeel(&look);   // depois do painel, para os knobs ja criados receberem as cores
    setResizable(true, true);
    setResizeLimits(AbissalPanel::w * 7 / 10, AbissalPanel::h * 7 / 10, AbissalPanel::w * 2, AbissalPanel::h * 2);
    getConstrainer()->setFixedAspectRatio((double) AbissalPanel::w / AbissalPanel::h);
    setSize(AbissalPanel::w, AbissalPanel::h);
}

AbissalEditor::~AbissalEditor() { setLookAndFeel(nullptr); }

void AbissalEditor::resized()
{
    panel.setTransform(juce::AffineTransform::scale((float) getWidth() / (float) AbissalPanel::w));
}
