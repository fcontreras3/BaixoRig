#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Dsp.h"

using APVTS = juce::AudioProcessorValueTreeState;

static APVTS::ParameterLayout makeLayout()
{
    APVTS::ParameterLayout l;
    auto knob = [&l] (const char* id, const char* name, float lo, float hi, float def, float skewCentre = 0)
    {
        juce::NormalisableRange<float> r (lo, hi, 0.01f);
        if (skewCentre > 0) r.setSkewForCentre (skewCentre);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def));
    };
    auto toggle = [&l] (const char* id, const char* name, bool def)
    { l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    auto choice = [&l] (const char* id, const char* name, juce::StringArray items, int def)
    { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };

    toggle ("compOn", "Compressor", true);
    knob ("compIn", "Input", -12, 36, 12);
    knob ("compOut", "Output", -24, 24, 0);
    knob ("compAtk", "Attack (us)", 20, 800, 250, 150);
    knob ("compRel", "Release (ms)", 50, 1100, 250, 250);
    choice ("compRatio", "Ratio", { "4:1", "8:1", "12:1", "20:1" }, 0);
    knob ("compMix", "Mix", 0, 1, 1);

    toggle ("drvOn", "Drive", false);
    knob ("drvAmt", "Drive", 0, 1, 0.4f);
    knob ("drvTone", "Tone", 0, 1, 0.5f);
    knob ("drvBlend", "Blend", 0, 1, 0.5f);
    knob ("drvLevel", "Level", -24, 12, 0);
    knob ("drvCross", "Corte graves (Hz)", 80, 600, 250, 220);

    toggle ("ampOn", "Amplificador", true);
    knob ("ampGain", "Gain", 0, 1, 0.25f);
    knob ("ampBass", "Bass", -12, 12, 0);
    knob ("ampMid", "Mid", -12, 12, 0);
    choice ("ampFreq", "Mid Freq", { "220 Hz", "450 Hz", "800 Hz", "1.6 kHz", "3 kHz" }, 2);
    knob ("ampTreble", "Treble", -12, 12, 0);
    knob ("ampMaster", "Master", -24, 12, 0);
    toggle ("ultraLo", "Ultra Lo", false);
    toggle ("ultraHi", "Ultra Hi", false);

    toggle ("cabOn", "Caixa", true);
    choice ("cabType", "Modelo", { "8x10", "4x10", "1x15" }, 0);

    toggle ("irOn", "IR do usuario", false);
    knob ("irLevel", "Level (dB)", -24, 24, 0);
    return l;
}

class BaixoRigProcessor : public juce::AudioProcessor
{
public:
    BaixoRigProcessor()
        : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::mono(), true)
                                           .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
          params (*this, nullptr, "BaixoRig", makeLayout()) {}

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
    }

    void prepareToPlay (double sr, int block) override
    {
        maxBlock = juce::jmax (1, block);
        comp.prepare (sr); cab.prepare (sr);
        drive.prepare (sr * 4); amp.prepare (sr * 4);
        over.initProcessing ((size_t) maxBlock); over.reset();
        ir.prepare ({ sr, (juce::uint32) maxBlock, 1 }); ir.reset();
        setLatencySamples (juce::roundToInt (over.getLatencyInSamples()));
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        for (int start = 0; start < buffer.getNumSamples(); start += maxBlock)
            processChunk (buffer.getWritePointer (0) + start, juce::jmin (maxBlock, buffer.getNumSamples() - start));
        for (int ch = 1; ch < getTotalNumOutputChannels(); ++ch) // baixo é mono
            buffer.copyFrom (ch, 0, buffer, 0, 0, buffer.getNumSamples());
    }

    void loadIR (const juce::File& f)
    {
        if (! f.existsAsFile()) return;
        ir.loadImpulseResponse (f, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0);
        params.state.setProperty ("irPath", f.getFullPathName(), nullptr);
        hasIR = true;
    }

    juce::String irStatus() const
    {
        const auto path = params.state.getProperty ("irPath").toString();
        if (path.isEmpty()) return "Nenhum IR carregado";
        const juce::File f (path);
        return f.existsAsFile() ? f.getFileName() : "Arquivo nao encontrado: " + f.getFileName();
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BaixoRig"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            params.replaceState (juce::ValueTree::fromXml (*xml));
            const auto path = params.state.getProperty ("irPath").toString();
            hasIR = false;
            if (path.isNotEmpty()) loadIR (juce::File (path));
        }
    }

    APVTS params;

private:
    float v (const char* id) const { return params.getRawParameterValue (id)->load(); }
    bool on (const char* id) const { return v (id) > 0.5f; }

    void processChunk (float* x, int n)
    {
        static const float ratios[] = { 4, 8, 12, 20 };
        if (on ("compOn"))
        {
            comp.set (v ("compIn"), v ("compOut"), v ("compAtk"), v ("compRel"), ratios[(int) v ("compRatio")], v ("compMix"));
            for (int i = 0; i < n; ++i) x[i] = comp.process (x[i]);
        }

        const bool drv = on ("drvOn"), am = on ("ampOn");
        drive.set (v ("drvAmt"), v ("drvTone"), v ("drvBlend"), v ("drvLevel"), v ("drvCross"));
        amp.set (v ("ampGain"), v ("ampBass"), v ("ampMid"), (int) v ("ampFreq"), v ("ampTreble"),
                 on ("ultraLo"), on ("ultraHi"), v ("ampMaster"));

        float* channels[] = { x };
        juce::dsp::AudioBlock<float> block (channels, 1, (size_t) n);
        auto up = over.processSamplesUp (block);
        auto* u = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            if (drv) u[i] = drive.process (u[i]);
            if (am)  u[i] = amp.process (u[i]);
        }
        over.processSamplesDown (block);

        // com um IR ativo, ele substitui a caixa simulada (evita duas caixas em serie)
        if (on ("irOn") && hasIR)
        {
            juce::dsp::ProcessContextReplacing<float> ctx (block);
            ir.process (ctx);
            block.multiplyBy (rig::dbToGain (v ("irLevel")));
            return;
        }
        if (! on ("cabOn")) return;
        cab.set ((int) v ("cabType"));
        for (int i = 0; i < n; ++i) x[i] = cab.process (x[i]);
    }

    rig::Compressor76 comp;
    rig::BassDrive drive;
    rig::Amp amp;
    rig::Cab cab;
    juce::dsp::Oversampling<float> over { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    juce::dsp::Convolution ir;
    std::atomic<bool> hasIR { false };
    int maxBlock = 512;
};

// Interface: uma faixa por equipamento
class BaixoRigEditor : public juce::AudioProcessorEditor
{
public:
    explicit BaixoRigEditor (BaixoRigProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        addRow ("compOn", "COMPRESSOR 76", { "compIn", "compOut", "compAtk", "compRel", "compRatio", "compMix" });
        addRow ("drvOn", "DRIVE", { "drvAmt", "drvTone", "drvBlend", "drvLevel", "drvCross" });
        addRow ("ampOn", "AMPLIFICADOR", { "ampGain", "ampBass", "ampMid", "ampFreq", "ampTreble", "ampMaster", "ultraLo", "ultraHi" });
        addRow ("cabOn", "CAIXA", { "cabType" });
        addRow ("irOn", "IR DO USUARIO", { "irLevel" });
        irName.setText (proc.irStatus(), juce::dontSendNotification);
        addAndMakeVisible (irName);

        load.setButtonText ("Carregar IR...");
        load.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Escolha um arquivo IR", juce::File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (! f.existsAsFile()) return;
                    proc.loadIR (f);
                    irName.setText (proc.irStatus(), juce::dontSendNotification);
                    if (auto* on = proc.params.getParameter ("irOn")) on->setValueNotifyingHost (1.0f);
                });
        };
        addAndMakeVisible (load);
        setSize (840, 5 * rowH);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1d22));
        g.setColour (juce::Colour (0xff3a3f4b));
        for (int i = 1; i < 5; ++i) g.drawHorizontalLine (i * rowH, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        int y = 0;
        for (auto& row : rows)
        {
            row.on->setBounds (10, y + 8, 180, 24);
            int x = 10;
            for (auto& c : row.controls)
            {
                const bool isToggle = dynamic_cast<juce::ToggleButton*> (c.comp.get()) != nullptr;
                const bool isCombo = dynamic_cast<juce::ComboBox*> (c.comp.get()) != nullptr;
                const int w = isCombo ? 120 : 100;
                if (c.label) c.label->setBounds (x, y + 36, w, 18);
                if (isToggle)     c.comp->setBounds (x, y + 66, w, 24);
                else if (isCombo) c.comp->setBounds (x + 4, y + 66, w - 8, 26);
                else              c.comp->setBounds (x, y + 54, w, 82);
                x += w;
            }
            y += rowH;
        }
        load.setBounds (130, 4 * rowH + 66, 130, 26);
        irName.setBounds (275, 4 * rowH + 66, 550, 26);
    }

private:
    struct Control
    {
        std::unique_ptr<juce::Component> comp;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<APVTS::SliderAttachment> slider;
        std::unique_ptr<APVTS::ComboBoxAttachment> combo;
        std::unique_ptr<APVTS::ButtonAttachment> button;
    };
    struct Row
    {
        std::unique_ptr<juce::ToggleButton> on;
        std::unique_ptr<APVTS::ButtonAttachment> onAttach;
        std::vector<Control> controls;
    };

    void addRow (const char* onId, const char* title, const std::vector<const char*>& ids)
    {
        Row row;
        row.on = std::make_unique<juce::ToggleButton> (title);
        row.onAttach = std::make_unique<APVTS::ButtonAttachment> (proc.params, onId, *row.on);
        addAndMakeVisible (*row.on);

        for (auto* id : ids)
        {
            Control c;
            auto* param = proc.params.getParameter (id);
            if (dynamic_cast<juce::AudioParameterBool*> (param))
            {
                auto b = std::make_unique<juce::ToggleButton> (param->getName (30));
                c.button = std::make_unique<APVTS::ButtonAttachment> (proc.params, id, *b);
                c.comp = std::move (b);
            }
            else
            {
                if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (param))
                {
                    auto box = std::make_unique<juce::ComboBox>();
                    box->addItemList (ch->choices, 1);
                    c.combo = std::make_unique<APVTS::ComboBoxAttachment> (proc.params, id, *box);
                    c.comp = std::move (box);
                }
                else
                {
                    auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                    c.slider = std::make_unique<APVTS::SliderAttachment> (proc.params, id, *s);
                    c.comp = std::move (s);
                }
                c.label = std::make_unique<juce::Label> (juce::String(), param->getName (30));
                c.label->setJustificationType (juce::Justification::centred);
                addAndMakeVisible (*c.label);
            }
            addAndMakeVisible (*c.comp);
            row.controls.push_back (std::move (c));
        }
        rows.push_back (std::move (row));
    }

    static constexpr int rowH = 145;
    BaixoRigProcessor& proc;
    std::vector<Row> rows;
    juce::TextButton load;
    juce::Label irName;
    std::unique_ptr<juce::FileChooser> chooser;
};

juce::AudioProcessorEditor* BaixoRigProcessor::createEditor() { return new BaixoRigEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BaixoRigProcessor(); }
