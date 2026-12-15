#pragma once
/*
 * AUTO GENERATED,
 * NOT A GOOD IDEA TO CHANGE STUFF HERE
 * Keep the file readonly
 */

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <span>

#include "Analysis/EnvelopeFollower.h"
#include "Analysis/Spectrogram.h"
#include "SamplerateConverter/InternalRateNormalizingProcessor.h"
#include "UiElements.h"
#include "impl/CcMapping.h"
#include "impl/CcSettings.h"
#include "impl/DrumTrainerImpl.h"
#include "impl/FileIo.h"

class AudioPluginAudioProcessor : public juce::AudioProcessor, public juce::AudioProcessorValueTreeState::Listener
{
  public:
    static constexpr size_t NumSamplesPerBlock = 16;
    using RateNormalizer = AbacDsp::InternalRateNormalizingProcessor<2, NumSamplesPerBlock, juce::AudioBuffer<float>>;

    AudioPluginAudioProcessor()
        : AudioProcessor(BusesProperties()
#if !JucePlugin_IsMidiEffect
#if !JucePlugin_IsSynth
                             .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
                             .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
                             )
        , m_parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
        , m_patchIndex(0, 0)
    {
        m_parameters.addParameterListener("bpm", this);
        m_parameters.addParameterListener("dropBars", this);
        m_parameters.addParameterListener("metroVolume", this);
        m_parameters.addParameterListener("inputVolume", this);
        m_parameters.addParameterListener("subVolume", this);
        m_parameters.addParameterListener("onOff", this);
        m_parameters.addParameterListener("hostSync", this);
        m_parameters.addParameterListener("analysisMode", this);
        m_parameters.addParameterListener("analysisBars", this);
        m_parameters.addParameterListener("latencyComp", this);
        m_parameters.addParameterListener("clickOut", this);
        m_parameters.addParameterListener("preset", this);
        m_parameters.addParameterListener("voicing", this);
        m_parameters.addParameterListener("drumKit", this);
        m_parameters.addParameterListener("swingRatio", this);

        for (size_t i = 0; i < 5; ++i)
        {
            m_ccActive[i].controller.store(kDefaultCcMappings[i].controller, std::memory_order_relaxed);
            m_ccActive[i].valueLow.store(kDefaultCcMappings[i].valueLow, std::memory_order_relaxed);
            m_ccActive[i].valueHigh.store(kDefaultCcMappings[i].valueHigh, std::memory_order_relaxed);
        }
        m_fileIo.initialize(m_patchIndex);
        initAuthoringServer();
    }
    ~AudioPluginAudioProcessor() override
    {
        m_parameters.removeParameterListener("bpm", this);
        m_parameters.removeParameterListener("dropBars", this);
        m_parameters.removeParameterListener("metroVolume", this);
        m_parameters.removeParameterListener("inputVolume", this);
        m_parameters.removeParameterListener("subVolume", this);
        m_parameters.removeParameterListener("onOff", this);
        m_parameters.removeParameterListener("hostSync", this);
        m_parameters.removeParameterListener("analysisMode", this);
        m_parameters.removeParameterListener("analysisBars", this);
        m_parameters.removeParameterListener("latencyComp", this);
        m_parameters.removeParameterListener("clickOut", this);
        m_parameters.removeParameterListener("preset", this);
        m_parameters.removeParameterListener("voicing", this);
        m_parameters.removeParameterListener("drumKit", this);
        m_parameters.removeParameterListener("swingRatio", this);
    }

    void prepareToPlay(const double sampleRate, const int samplesPerBlock) override
    {
        pluginRunner = std::make_unique<DrumTrainerImpl<NumSamplesPerBlock>>(RateNormalizer::kInternalSampleRate);
        pluginRunner->setImportResolver([](const std::string_view name) { return FileIo::resolveLibraryScript(name); });
        if (!m_fileIo.currentScript().empty())
        {
            pluginRunner->setScript(m_fileIo.currentScript());
        }
        restoreDrumMap();

        fixedRunner = std::make_unique<RateNormalizer>(static_cast<float>(sampleRate),
                                                       [this](const AbacDsp::AudioBuffer<2, NumSamplesPerBlock>& input,
                                                              AbacDsp::AudioBuffer<2, NumSamplesPerBlock>& output)
                                                       { pluginRunner->processBlock(input, output); });
        m_sampleRate = static_cast<size_t>(sampleRate);
        for (auto* param : getParameters())
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(param))
            {
                // APVTS suppresses this as a no-change re-send, so call directly.
                parameterChanged(p->paramID, p->convertFrom0to1(p->getValue()));
            }
        }
        for (const auto& entry : CcSettings::load())
        {
            for (size_t i = 0; i < 5; ++i)
            {
                if (kCcTargetParamIds[i] != entry.paramId)
                {
                    continue;
                }
                m_ccActive[i].controller.store(entry.controller, std::memory_order_relaxed);
                m_ccActive[i].valueLow.store(clampToParamRange(i, entry.valueLow), std::memory_order_relaxed);
                m_ccActive[i].valueHigh.store(clampToParamRange(i, entry.valueHigh), std::memory_order_relaxed);
            }
        }
        m_authoringMidiCollector.reset(sampleRate);
        m_authoringMidiCollector.ensureStorageAllocated(2048);
        m_authoringRecorder.prepare(sampleRate, getTotalNumOutputChannels());

        juce::ignoreUnused(samplesPerBlock);
        m_fileIo.enable();
    }

    void releaseResources() override
    {
        std::cout << "releaseResources: Called on shutdown" << std::endl;

        if (m_fileIo.areParametersModified())
        {
            std::cout << "releaseResources: Parameters modified, autosaving" << std::endl;
            m_fileIo.forceSave();
        }

        pluginRunner = nullptr;
        fixedRunner = nullptr;
    }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
#if JucePlugin_IsMidiEffect
        juce::ignoreUnused(layouts);
        return true;
#else
        /* This is the place where you check if the layout is supported.
         * In this template code we only support mono or stereo.
         */
        if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
            layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        {
            return false;
        }

        /* This checks if the input layout matches the output layout */
#if !JucePlugin_IsSynth
        if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        {
            return false;
        }
#endif
        return true;
#endif
    }

    juce::AudioProcessorEditor* createEditor() override;

    bool hasEditor() const override
    {
        return true;
    }

    const juce::String getName() const override
    {
        return JucePlugin_Name;
    }

    bool acceptsMidi() const override
    {
#if JucePlugin_WantsMidiInput
        return true;
#else
        return false;
#endif
    }

    bool producesMidi() const override
    {
#if JucePlugin_ProducesMidiOutput
        return true;
#else
        return false;
#endif
    }

    bool isMidiEffect() const override
    {
#if JucePlugin_IsMidiEffect
        return true;
#else
        return false;
#endif
    }

    double getTailLengthSeconds() const override
    {
        return 2.0;
    }

    int getNumPrograms() override
    {
        return 1;
        /* NB: some hosts don't cope very well if you tell them there are 0 programs,
                   so this should be at least 1, even if you're not really implementing programs.
        */
    }

    int getCurrentProgram() override
    {
        return 0;
    }

    void setCurrentProgram(const int index) override
    {
        m_program = index;
    }

    const juce::String getProgramName(const int index) override
    {
        switch (index)
        {
            case 0:
                return {"Program 0"};
            default:
                return {"Program unknown"};
        }
    }

    void changeProgramName(int index, const juce::String& newName) override
    {
        juce::ignoreUnused(index, newName);
    }

    void getStateInformation(juce::MemoryBlock& destData) override
    {
        auto state = m_parameters.copyState();
        std::unique_ptr<juce::XmlElement> xml(state.createXml());
        if (xml != nullptr)
        {
            copyXmlToBinary(*xml, destData);
        }
    }

    void setStateInformation(const void* data, int sizeInBytes) override
    {
        std::unique_ptr xmlState(getXmlFromBinary(data, sizeInBytes));

        if (xmlState != nullptr)
        {
            if (xmlState->hasTagName(m_parameters.state.getType()))
            {
                // Hosts may call setStateInformation() from any thread, so replaceState()
                // (which touches editor-attached listeners) must hop to the message thread
                // rather than running here directly or being deferred to some arbitrary
                // future prepareToPlay(), which let a stale restore clobber values set in
                // between (observed via auval's parameter-retention test).
                juce::ValueTree newState = juce::ValueTree::fromXml(*xmlState);
                juce::MessageManager::callAsync([this, newState] { m_parameters.replaceState(newState); });
            }
        }
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wimplicit-float-conversion"
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("bpm", 1), juce::String::fromUTF8("BPM"),
            juce::NormalisableRange<float>(40, 250, 0.1, 1, false), 120,
            juce::AudioParameterFloatAttributes{}.withLabel("BPM").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " BPM"; })));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("dropBars", 1), juce::String::fromUTF8("Drop Bars"),
            juce::StringArray{juce::String::fromUTF8("Drop none"), juce::String::fromUTF8("Play 1 Drop 1"),
                              juce::String::fromUTF8("Play 3 Drop 1"), juce::String::fromUTF8("Play 2 Drop 2"),
                              juce::String::fromUTF8("Play 1 Drop 3")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("metroVolume", 1), juce::String::fromUTF8("Metro Volume"),
            juce::NormalisableRange<float>(-60, 0, 0.1, 1, false), -6,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("inputVolume", 1), juce::String::fromUTF8("Input Volume"),
            juce::NormalisableRange<float>(-60, 12, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("subVolume", 1), juce::String::fromUTF8("Sub Volume"),
            juce::NormalisableRange<float>(-60, 0, 0.1, 1, false), -15,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("onOff", 1),
                                                                    juce::String::fromUTF8("Start"), 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("hostSync", 1),
                                                                    juce::String::fromUTF8("Host Sync"), 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("analysisMode", 1),
                                                                    juce::String::fromUTF8("Analysis"), 0));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("analysisBars", 1), juce::String::fromUTF8("Analysis Bars"),
            juce::StringArray{juce::String::fromUTF8("Open end"), juce::String::fromUTF8("4 Bars"),
                              juce::String::fromUTF8("8 Bars"), juce::String::fromUTF8("12 Bars"),
                              juce::String::fromUTF8("16 Bars"), juce::String::fromUTF8("24 Bars"),
                              juce::String::fromUTF8("32 Bars"), juce::String::fromUTF8("64 Bars")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("latencyComp", 1), juce::String::fromUTF8("Latency Comp"),
            juce::NormalisableRange<float>(-50, 150, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("clickOut", 1), juce::String::fromUTF8("Click Out"),
            juce::StringArray{juce::String::fromUTF8("Audio"), juce::String::fromUTF8("MIDI"),
                              juce::String::fromUTF8("Both")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("preset", 1), juce::String::fromUTF8("Preset"),
            juce::StringArray{juce::String::fromUTF8("3/4"),
                              juce::String::fromUTF8("3/4 8th"),
                              juce::String::fromUTF8("3/4 16th"),
                              juce::String::fromUTF8("3/4 shuffle"),
                              juce::String::fromUTF8("3/4 triplet"),
                              juce::String::fromUTF8("4/4"),
                              juce::String::fromUTF8("4/4 8th"),
                              juce::String::fromUTF8("4/4 16th"),
                              juce::String::fromUTF8("4/4 shuffle"),
                              juce::String::fromUTF8("4/4 triplet"),
                              juce::String::fromUTF8("4/4 swing"),
                              juce::String::fromUTF8("5/4 (3+2)"),
                              juce::String::fromUTF8("5/4 8th (3+2)"),
                              juce::String::fromUTF8("5/4 (2+3)"),
                              juce::String::fromUTF8("5/4 8th (2+3)"),
                              juce::String::fromUTF8("6/8 in-2"),
                              juce::String::fromUTF8("6/8 in-6"),
                              juce::String::fromUTF8("7/8 (2+2+3)"),
                              juce::String::fromUTF8("7/8 (2+3+2)"),
                              juce::String::fromUTF8("7/8 (3+2+2)"),
                              juce::String::fromUTF8("9/8 in-3"),
                              juce::String::fromUTF8("9/8 in-9"),
                              juce::String::fromUTF8("11/8 (3+3+3+2)"),
                              juce::String::fromUTF8("11/8 (3+3+2+3)"),
                              juce::String::fromUTF8("13/8 (3+3+3+2+2)"),
                              juce::String::fromUTF8("13/8 (3+4+3+3)")},
            6));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("voicing", 1), juce::String::fromUTF8("Voicing"),
            juce::StringArray{juce::String::fromUTF8("Click"), juce::String::fromUTF8("Kick"),
                              juce::String::fromUTF8("Kick + HH"), juce::String::fromUTF8("HH only"),
                              juce::String::fromUTF8("Kick Snare HH"), juce::String::fromUTF8("Timbal"),
                              juce::String::fromUTF8("Tom"), juce::String::fromUTF8("Wood"),
                              juce::String::fromUTF8("Sticks"), juce::String::fromUTF8("Shaker offbeat")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("drumKit", 1), juce::String::fromUTF8("Drum Kit"),
            juce::StringArray{juce::String::fromUTF8("808"), juce::String::fromUTF8("Reggae"),
                              juce::String::fromUTF8("Pocket")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("swingRatio", 1), juce::String::fromUTF8("Swing"),
            juce::NormalisableRange<float>(1.0, 2.0, 0.01, 1, false), 1.5,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 2) + " "; })));

        return {params.begin(), params.end()};
    }
#pragma GCC diagnostic pop

    void parameterChanged(const juce::String& parameterID, float newValue) override
    {
        if (pluginRunner == nullptr)
        {
            return;
        }


        static const std::map<juce::String, std::function<void(AudioPluginAudioProcessor&, float)>> parameterMap{
            {"bpm",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setBpm(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::bpm, v);
             }},
            {"dropBars",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDropBars(static_cast<size_t>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::dropBars, v);
             }},
            {"metroVolume",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setMetroVolume(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::metroVolume, v);
             }},
            {"inputVolume",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setInputVolume(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::inputVolume, v);
             }},
            {"subVolume",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSubVolume(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::subVolume, v);
             }},
            {"onOff",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setOnOff(static_cast<bool>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::onOff, v);
             }},
            {"hostSync",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setHostSync(static_cast<bool>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::hostSync, v);
             }},
            {"analysisMode",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setAnalysisMode(static_cast<bool>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::analysisMode, v);
             }},
            {"analysisBars",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setAnalysisBars(static_cast<size_t>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::analysisBars, v);
             }},
            {"latencyComp",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setLatencyComp(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::latencyComp, v);
             }},
            {"clickOut",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setClickOut(static_cast<int>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::clickOut, v);
             }},
            {"preset",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setPreset(static_cast<int>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::preset, v);
             }},
            {"voicing",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setVoicing(static_cast<int>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::voicing, v);
             }},
            {"drumKit",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDrumKit(static_cast<int>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::drumKit, v);
             }},
            {"swingRatio",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSwingRatio(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::swingRatio, v);
             }},

        };
        if (auto it = parameterMap.find(parameterID); it != parameterMap.end())
        {
            it->second(*this, newValue);
        }
    }

    void handlePatchChange(const std::vector<int>& newPatchIndex, bool shouldSave)
    {
        if (shouldSave)
        {
            m_fileIo.forceSave();
        }

        loadPatchDirect(newPatchIndex);
    }

    void loadPatchDirect(const std::vector<int>& patchIndex)
    {
        m_fileIo.loadPatchDirect(patchIndex);
        applyLoadedParametersToHost();
    }

    // Pushes m_fileIo's currently loaded patch into the APVTS (triggers UI update); shared by
    // both the fixed-slot patch selector and any named-patch browser using m_fileIo directly.
    void applyLoadedParametersToHost()
    {
        const auto& params = m_fileIo.getCurrentParameters();
        if (auto* p = m_parameters.getParameter("bpm"))
        {
            const auto& range = m_parameters.getParameterRange("bpm");
            float normalized = range.convertTo0to1(static_cast<float>(params.bpm));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("dropBars"))
        {
            const auto& range = m_parameters.getParameterRange("dropBars");
            float normalized = range.convertTo0to1(static_cast<float>(params.dropBars));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("metroVolume"))
        {
            const auto& range = m_parameters.getParameterRange("metroVolume");
            float normalized = range.convertTo0to1(static_cast<float>(params.metroVolume));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("inputVolume"))
        {
            const auto& range = m_parameters.getParameterRange("inputVolume");
            float normalized = range.convertTo0to1(static_cast<float>(params.inputVolume));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("subVolume"))
        {
            const auto& range = m_parameters.getParameterRange("subVolume");
            float normalized = range.convertTo0to1(static_cast<float>(params.subVolume));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("onOff"))
        {
            const auto& range = m_parameters.getParameterRange("onOff");
            float normalized = range.convertTo0to1(static_cast<float>(params.onOff));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("hostSync"))
        {
            const auto& range = m_parameters.getParameterRange("hostSync");
            float normalized = range.convertTo0to1(static_cast<float>(params.hostSync));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("analysisMode"))
        {
            const auto& range = m_parameters.getParameterRange("analysisMode");
            float normalized = range.convertTo0to1(static_cast<float>(params.analysisMode));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("analysisBars"))
        {
            const auto& range = m_parameters.getParameterRange("analysisBars");
            float normalized = range.convertTo0to1(static_cast<float>(params.analysisBars));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("latencyComp"))
        {
            const auto& range = m_parameters.getParameterRange("latencyComp");
            float normalized = range.convertTo0to1(static_cast<float>(params.latencyComp));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("clickOut"))
        {
            const auto& range = m_parameters.getParameterRange("clickOut");
            float normalized = range.convertTo0to1(static_cast<float>(params.clickOut));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("preset"))
        {
            const auto& range = m_parameters.getParameterRange("preset");
            float normalized = range.convertTo0to1(static_cast<float>(params.preset));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("voicing"))
        {
            const auto& range = m_parameters.getParameterRange("voicing");
            float normalized = range.convertTo0to1(static_cast<float>(params.voicing));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("drumKit"))
        {
            const auto& range = m_parameters.getParameterRange("drumKit");
            float normalized = range.convertTo0to1(static_cast<float>(params.drumKit));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("swingRatio"))
        {
            const auto& range = m_parameters.getParameterRange("swingRatio");
            float normalized = range.convertTo0to1(static_cast<float>(params.swingRatio));
            p->setValueNotifyingHost(normalized);
        }

        if (pluginRunner != nullptr && !params.script.empty())
        {
            pluginRunner->setScript(params.script);
        }
    }

    [[nodiscard]] std::vector<juce::String> listPatchNames() const
    {
        std::vector<juce::String> result;
        for (const auto& n : m_fileIo.listPatchNames())
        {
            result.push_back(juce::String(n));
        }
        return result;
    }

    [[nodiscard]] juce::String getCurrentPatchName() const
    {
        return juce::String(m_fileIo.currentPatchName());
    }

    void requestLoadPatch(const juce::String& name)
    {
        if (m_fileIo.areParametersModified())
        {
            juce::NativeMessageBox::showForOptionsAsync(
                juce::MessageBoxOptions()
                    .withIconType(juce::MessageBoxIconType::QuestionIcon)
                    .withTitle("Save Parameters")
                    .withMessage("Parameters have changed, do you want to save before loading this patch?")
                    .withButton("Yes", 0)
                    .withButton("No", 1),
                [this, name](int result) { finishLoadNamedPatch(name, result == 0); });
        }
        else
        {
            finishLoadNamedPatch(name, false);
        }
    }

    void finishLoadNamedPatch(const juce::String& name, bool shouldSave)
    {
        if (shouldSave)
        {
            m_fileIo.forceSave();
        }
        if (m_fileIo.loadPatchNamed(name.toStdString()))
        {
            applyLoadedParametersToHost();
        }
    }

    bool saveCurrentPatchAs(const juce::String& name)
    {
        return m_fileIo.savePatchNamed(name.toStdString());
    }

    bool deletePatchNamed(const juce::String& name)
    {
        return m_fileIo.deletePatchNamed(name.toStdString());
    }

    bool renamePatch(const juce::String& oldName, const juce::String& newName)
    {
        return m_fileIo.renamePatchNamed(oldName.toStdString(), newName.toStdString());
    }


    [[nodiscard]] juce::String getScriptText() const
    {
        return juce::String(m_fileIo.currentScript());
    }

    bool applyScriptText(const juce::String& text)
    {
        if (pluginRunner == nullptr)
        {
            return false;
        }
        const bool ok = pluginRunner->setScript(text.toStdString());
        if (ok)
        {
            m_fileIo.updateScript(text.toStdString());
        }
        return ok;
    }

    [[nodiscard]] std::vector<juce::String> listScriptNames() const
    {
        std::vector<juce::String> result;
        for (const auto& n : m_fileIo.listScriptNames())
        {
            result.push_back(juce::String(n));
        }
        return result;
    }

    [[nodiscard]] juce::String getCurrentScriptName() const
    {
        return juce::String(m_fileIo.currentScriptName());
    }

    [[nodiscard]] std::vector<juce::String> getLibraryScriptNames() const
    {
        std::vector<juce::String> result;
        for (const auto& n : FileIo::listLibraryScriptNames())
        {
            result.push_back(juce::String(n));
        }
        return result;
    }

    [[nodiscard]] juce::String getLibraryScriptText(const juce::String& name) const
    {
        const auto lookup = FileIo::resolveLibraryScript(name.toStdString());
        return lookup.source ? juce::String(*lookup.source) : "-- not found: " + name;
    }

    bool requestLoadScript(const juce::String& name)
    {
        if (!m_fileIo.loadScriptNamed(name.toStdString()))
        {
            return false;
        }
        return applyScriptText(juce::String(m_fileIo.currentScript()));
    }

    bool saveCurrentScriptAs(const juce::String& name)
    {
        return m_fileIo.saveScriptNamed(name.toStdString());
    }

    bool deleteScriptNamed(const juce::String& name)
    {
        return m_fileIo.deleteScriptNamed(name.toStdString());
    }

    bool renameScript(const juce::String& oldName, const juce::String& newName)
    {
        return m_fileIo.renameScriptNamed(oldName.toStdString(), newName.toStdString());
    }

    bool saveUserLibraryScript(const juce::String& name, const juce::String& content)
    {
        return FileIo::saveUserLibraryScript(name.toStdString(), content.toStdString());
    }

    // Raw JSON of a saved named patch, for the Authoring HTTP API's GET /patches/{name}.
    [[nodiscard]] std::optional<juce::String> getPatchJson(const juce::String& name) const
    {
        const auto json = m_fileIo.readPatchJson(name.toStdString());
        return json ? std::optional<juce::String>(juce::String(*json)) : std::nullopt;
    }

    // Loads and applies a named patch directly, no "save unsaved changes first?" prompt -
    // requestLoadPatch()'s modal dialog would otherwise block the HTTP request forever.
    bool applyPatchNamed(const juce::String& name)
    {
        if (!m_fileIo.loadPatchNamed(name.toStdString()))
        {
            return false;
        }
        applyLoadedParametersToHost();
        return true;
    }

    // Raw source of an installed library, for the Authoring HTTP API's GET /libraries/{name}
    // - unlike getLibraryScriptText(), which returns a friendly placeholder comment on a
    // miss (for the in-app dropdown), this reports a real 404 the HTTP layer can act on.
    [[nodiscard]] std::optional<juce::String> getLibraryScriptSource(const juce::String& name) const
    {
        const auto lookup = FileIo::resolveLibraryScript(name.toStdString());
        return lookup.source ? std::optional<juce::String>(juce::String(*lookup.source)) : std::nullopt;
    }

    // Mirrors the old LlmAssistWatcher's applyLibraryAndPull(): saves to Library/User/,
    // then re-applies the current script so any import "{name}" is genuinely re-resolved
    // and validated - compiled/error describe that re-apply, not the library file alone.
    std::pair<bool, juce::String> applyLibraryScript(const juce::String& name, const juce::String& content)
    {
        if (!saveUserLibraryScript(name, content))
        {
            return {false, "failed to save library script (invalid name or write error)"};
        }
        const bool compiled = applyScriptText(getScriptText());
        return {compiled, compiled ? juce::String{} : juce::String(scriptErrorMessage())};
    }

    // Cross-thread-safe by design (see juce_MidiMessageCollector.h) - AuthoringHttpServer
    // calls this straight from its own worker thread, no message-thread hop needed.
    void injectAuthoringMidi(const juce::MidiMessage& message)
    {
        m_authoringMidiCollector.addMessageToQueue(message);
    }

    // For the Authoring HTTP API's POST /record/start - see AuthoringHttpServer.h's
    // authoringRecordingsDirectory() for why the target folder is shared, not chosen here.
    AuthoringRecordStartResult startAuthoringRecording()
    {
        const auto file = authoringRecordingsDirectory(JucePlugin_Name)
                              .getChildFile("rec-" + juce::String(currentProcessId()) + "-" +
                                            juce::String(juce::Time::currentTimeMillis()) + ".wav");
        return m_authoringRecorder.start(file);
    }

    AuthoringRecordStopResult stopAuthoringRecording()
    {
        return m_authoringRecorder.stop();
    }

    // Wires the callback surface AuthoringHttpServer needs to reach the running instance's
    // script/patch state - same callbacks the old LlmAssistWatcher used, plus context reads.
    void initAuthoringServer()
    {
        m_authoringServer.applyScriptText = [this](const juce::String& text) { return applyScriptText(text); };
        m_authoringServer.scriptErrorMessage = [this] { return juce::String(scriptErrorMessage()); };
        m_authoringServer.hasScriptError = [this] { return hasScriptError(); };
        m_authoringServer.currentScriptText = [this] { return getScriptText(); };
        m_authoringServer.currentScriptName = [this] { return getCurrentScriptName(); };
        m_authoringServer.currentPatchName = [this] { return getCurrentPatchName(); };
        m_authoringServer.libraryScriptNames = [this] { return getLibraryScriptNames(); };
        m_authoringServer.uiParamSlots = [this]
        {
            const auto slots = getLuaUiParamSlots();
            return std::vector<LuaUiParamSlot>(slots.begin(), slots.end());
        };
        m_authoringServer.cpuLoadPercent = [] { return 0.f; };
        m_authoringServer.wrapperTypeDescription = [this]
        { return juce::AudioProcessor::getWrapperTypeDescription(wrapperType); };
        m_authoringServer.patchNames = [this] { return listPatchNames(); };
        m_authoringServer.patchJson = [this](const juce::String& name) { return getPatchJson(name); };
        m_authoringServer.savePatchNamed = [this](const juce::String& name) { return saveCurrentPatchAs(name); };
        m_authoringServer.loadPatchNamed = [this](const juce::String& name) { return applyPatchNamed(name); };
        m_authoringServer.deletePatchNamed = [this](const juce::String& name) { return deletePatchNamed(name); };
        m_authoringServer.libraryScriptSource = [this](const juce::String& name)
        { return getLibraryScriptSource(name); };
        m_authoringServer.applyLibraryScript = [this](const juce::String& name, const juce::String& content)
        { return applyLibraryScript(name, content); };
        m_authoringServer.injectMidi = [this](const juce::MidiMessage& message) { injectAuthoringMidi(message); };
        m_authoringServer.startRecording = [this] { return startAuthoringRecording(); };
        m_authoringServer.stopRecording = [this] { return stopAuthoringRecording(); };
        m_authoringServer.isRecordingActive = [this] { return m_authoringRecorder.isRecording(); };
        m_authoringServer.recordingElapsedSeconds = [this] { return m_authoringRecorder.elapsedSeconds(); };
    }

    // Never auto-started from a saved setting - Authoring Mode requires an explicit
    // toggle every session (see the Editor's Authoring menu), the same "always off on a
    // fresh instance" guarantee the old LlmAssistWatcher's m_llmAssistActive already had.
    bool setAuthoringModeEnabled(const bool enabled)
    {
        if (enabled)
        {
            return m_authoringServer.start(JucePlugin_Name);
        }
        m_authoringServer.stop();
        return false;
    }

    [[nodiscard]] bool isAuthoringModeEnabled() const noexcept
    {
        return m_authoringServer.isRunning();
    }

    [[nodiscard]] juce::URL authoringDashboardUrl() const
    {
        return m_authoringServer.dashboardUrl();
    }


#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override
    {
        juce::ScopedNoDenormals noDenormals;
        // Merges HTTP-injected MIDI (POST /midi) into the real buffer below; gated on
        // Authoring Mode so a normal shipped instance pays no cost when it's off.
        if (isAuthoringModeEnabled())
        {
            m_authoringMidiCollector.removeNextBlockOfMessages(midiMessages, buffer.getNumSamples());
        }

        if (!midiMessages.isEmpty())
        {
            for (const auto& msg : midiMessages)
            {
                pluginRunner->processMidiEvent(std::span{msg.data, static_cast<size_t>(msg.numBytes)},
                                               toInternalSampleOffset(msg.samplePosition));
                if ((msg.data[0] & 0xF0) == 0xB0)
                {
                    handleMidiCc(msg.data[1], msg.data[2]);
                }
            }
        }
        if (auto* playHead = getPlayHead())
        {
            if (const auto position = playHead->getPosition())
            {
                auto transport = pluginRunner->hostTransport();
                ++transport.updateCount;
                transport.isPlaying = position->getIsPlaying();
                transport.isLooping = position->getIsLooping();
                transport.isRecording = position->getIsRecording();
                if (const auto bpm = position->getBpm())
                {
                    transport.bpm = *bpm;
                }
                if (const auto ppq = position->getPpqPosition())
                {
                    transport.ppqPosition = *ppq;
                }
                if (const auto timeInSeconds = position->getTimeInSeconds())
                {
                    transport.timeInSeconds = *timeInSeconds;
                }
                if (const auto timeSig = position->getTimeSignature())
                {
                    transport.beatsPerBar = static_cast<float>(timeSig->numerator);
                    transport.timeSigDenominator = timeSig->denominator;
                }
                pluginRunner->setHostTransport(transport);
            }
        }
        if (getTotalNumOutputChannels() == 2)
        {
            fixedRunner->processBlock(buffer);
        }
        midiMessages.clear();
        pluginRunner->drainMidiOutput(
            [this, &midiMessages, &buffer](const std::span<const uint8_t> bytes, const int sampleOffset)
            {
                midiMessages.addEvent(bytes.data(), static_cast<int>(bytes.size()),
                                      toHostSampleOffset(sampleOffset, buffer.getNumSamples()));
            });
        // Feeds POST /record's WAV capture when a recording is in progress; pushBlock()
        // itself is a no-op otherwise, and this whole call costs nothing when Authoring
        // Mode is off.
        if (isAuthoringModeEnabled())
        {
            m_authoringRecorder.pushBlock(buffer);
        }
    }

#pragma GCC diagnostic pop


    [[nodiscard]] bool hasScriptError() const noexcept
    {
        return pluginRunner && pluginRunner->hasScriptError();
    }
    [[nodiscard]] std::string scriptErrorMessage() const
    {
        return pluginRunner ? pluginRunner->scriptError() : std::string{};
    }
    [[nodiscard]] std::string getScriptSkeleton() const
    {
        return pluginRunner ? pluginRunner->scriptSkeleton() : std::string{};
    }
    [[nodiscard]] DrumTrainerScriptEngine::UiParamSlots getLuaUiParamSlots() const
    {
        return pluginRunner ? pluginRunner->uiParamSlots() : DrumTrainerScriptEngine::UiParamSlots{};
    }
    [[nodiscard]] float getCurrentClickBpm() const noexcept
    {
        return pluginRunner ? pluginRunner->currentClickBpm() : 120.f;
    }
    [[nodiscard]] bool isHostSynced() const noexcept
    {
        return pluginRunner && pluginRunner->isHostSynced();
    }
    [[nodiscard]] bool scriptSetsBeatsPerBar() const noexcept
    {
        return pluginRunner && pluginRunner->scriptSetsBeatsPerBar();
    }
    [[nodiscard]] DrumDisplay::PatternPosition getPatternPosition() const
    {
        return pluginRunner ? pluginRunner->patternPosition() : DrumDisplay::PatternPosition{};
    }
    void pollAnalysisMetronome()
    {
        const auto isOn = [this](const char* id)
        {
            const auto* v = m_parameters.getRawParameterValue(id);
            return v != nullptr && v->load() > 0.5f;
        };
        const bool analysisOn = isOn("analysisMode");
        const bool metronomeOn = isOn("onOff");
        const auto setMetronome = [this](const bool on)
        {
            if (auto* p = m_parameters.getParameter("onOff"))
            {
                p->setValueNotifyingHost(on ? 1.f : 0.f);
            }
        };
        if (m_analysisStartedMetronome && !metronomeOn)
        {
            m_analysisStartedMetronome = false;
        }
        if (analysisOn == m_prevAnalysisOn)
        {
            return;
        }
        m_prevAnalysisOn = analysisOn;
        if (analysisOn && pluginRunner && !pluginRunner->isHostSynced() && !metronomeOn)
        {
            m_analysisStartedMetronome = true;
            setMetronome(true);
        }
        else if (!analysisOn && m_analysisStartedMetronome)
        {
            m_analysisStartedMetronome = false;
            setMetronome(false);
        }
    }
    void pollAnalysisAutoStop()
    {
        if (!pluginRunner || !pluginRunner->consumeAnalysisAutoStopped())
        {
            return;
        }
        if (auto* p = m_parameters.getParameter("analysisMode"))
        {
            p->setValueNotifyingHost(0.f);
        }
    }
    [[nodiscard]] juce::String windowTitle() const
    {
        return pluginRunner ? "DrumTrainer - " + juce::String::fromUTF8(pluginRunner->displayName().c_str())
                            : juce::String("DrumTrainer");
    }
    [[nodiscard]] std::optional<juce::String> pollStatusText()
    {
        std::string text = pluginRunner ? pluginRunner->analysisStatusText() : std::string{};
        if (text.empty())
        {
            text = !m_drumMapError.empty() ? m_drumMapError
                                           : (pluginRunner ? pluginRunner->midiMonitorText() : std::string{});
        }
        if (text == m_lastAnalysisStatus)
        {
            return std::nullopt;
        }
        m_lastAnalysisStatus = text;
        return juce::String(text);
    }
    void loadDrumMapFile(const juce::File& file)
    {
        if (!pluginRunner)
        {
            return;
        }
        m_drumMapPath = file;
        if (!file.existsAsFile())
        {
            m_drumMapError = "Drum map not found: " + file.getFullPathName().toStdString();
            return;
        }
        const auto error = pluginRunner->setDrumMapJson(file.loadFileAsString().toStdString());
        m_drumMapError = error ? "Drum map " + file.getFileName().toStdString() + ": " + *error : std::string{};
        if (!error)
        {
            DrumMapStore::saveFile(file);
        }
    }
    void restoreDrumMap()
    {
        if (const auto file = DrumMapStore::savedFile())
        {
            loadDrumMapFile(*file);
        }
    }
    void reloadDrumMap()
    {
        if (hasDrumMapFile())
        {
            loadDrumMapFile(m_drumMapPath);
        }
    }
    void useDefaultDrumMap()
    {
        if (pluginRunner)
        {
            pluginRunner->useDefaultDrumMap();
        }
        m_drumMapPath = juce::File{};
        m_drumMapError.clear();
        DrumMapStore::clear();
    }
    [[nodiscard]] bool hasDrumMapFile() const
    {
        return m_drumMapPath != juce::File{};
    }
    [[nodiscard]] juce::String drumMapName() const
    {
        return pluginRunner ? juce::String::fromUTF8(pluginRunner->drumMapName().c_str()) : juce::String{};
    }
    [[nodiscard]] juce::File drumMapBrowseStart() const
    {
        return DrumMapStore::browseStartDirectory(m_drumMapPath);
    }
    void pollAnalysisReport()
    {
        if (!pluginRunner || !pluginRunner->consumeAnalysisReportReady())
        {
            return;
        }
        auto dir =
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("DrumTrainer Analysis");
        dir.createDirectory();
        const auto stem = pluginRunner->analysisFileStem();
        const auto prefix = stem.empty() ? juce::String("analysis-") : "analysis-" + juce::String(stem) + "-";
        const auto file = dir.getChildFile(prefix + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S") + ".html");
        file.replaceWithText(pluginRunner->buildAnalysisReportHtml());
        juce::URL(file).launchInDefaultBrowser();
    }
    [[nodiscard]] const DrumDisplay::DisplayPattern& getDisplayPattern()
    {
        static const DrumDisplay::DisplayPattern empty{};
        return pluginRunner ? pluginRunner->displayPattern() : empty;
    }
    [[nodiscard]] std::vector<DrumDisplay::DisplayHit> takeDisplayHits()
    {
        std::vector<DrumDisplay::DisplayHit> hits;
        if (pluginRunner)
        {
            pluginRunner->readDisplayHits(m_displayReadIndex,
                                          [&hits](const DrumDisplay::DisplayHit& hit) { hits.push_back(hit); });
        }
        return hits;
    }
    void pollScriptReload()
    {
        if (pluginRunner)
        {
            pluginRunner->reloadScriptIfPending();
        }
    }
    [[nodiscard]] bool presetHasSwing(int idx) const noexcept
    {
        return pluginRunner && pluginRunner->isPresetSwing(idx);
    }


    [[nodiscard]] bool hasRunner() const
    {
        return pluginRunner.get() != nullptr;
    }
    void beginCcLearn(const CcTarget target) noexcept
    {
        m_learnTargetIndex.store(static_cast<int>(target), std::memory_order_relaxed);
    }

    [[nodiscard]] std::pair<float, float> getCcRange(const CcTarget target) const noexcept
    {
        const auto idx = static_cast<size_t>(target);
        return {m_ccActive[idx].valueLow.load(std::memory_order_relaxed),
                m_ccActive[idx].valueHigh.load(std::memory_order_relaxed)};
    }

    void setCcRange(const CcTarget target, const float lo, const float hi)
    {
        const auto idx = static_cast<size_t>(target);
        m_ccActive[idx].valueLow.store(clampToParamRange(idx, lo), std::memory_order_relaxed);
        m_ccActive[idx].valueHigh.store(clampToParamRange(idx, hi), std::memory_order_relaxed);
        saveCcSettings();
    }

    void clearCcAssignment(const CcTarget target)
    {
        m_ccActive[static_cast<size_t>(target)].controller.store(-1, std::memory_order_relaxed);
        saveCcSettings();
    }

    [[nodiscard]] int getCcController(const CcTarget target) const noexcept
    {
        return m_ccActive[static_cast<size_t>(target)].controller.load(std::memory_order_relaxed);
    }

    // Called from the message thread (Editor timer poll); safe to log/save here,
    // unlike inside handleMidiCc which runs on the audio thread.
    int consumeLastLearnedCc()
    {
        const auto idx = m_lastLearnedIndex.exchange(-1, std::memory_order_relaxed);
        if (idx >= 0)
        {
            std::cout << "MIDI CC learn: cc"
                      << m_ccActive[static_cast<size_t>(idx)].controller.load(std::memory_order_relaxed) << " -> "
                      << kCcTargetParamIds[static_cast<size_t>(idx)] << std::endl;
            saveCcSettings();
        }
        return idx;
    }
    float m_maxValue{0.f};

  private:
    size_t m_sampleRate{48000};

    static bool isChanged(const float a, const float b)
    {
        return std::abs(a - b) > 1E-8f;
    }
    // The runner works at the internal rate; the resampler's constant FIFO delay is not included
    // here and is left to the runner's latency compensation.
    [[nodiscard]] int toInternalSampleOffset(const int hostOffset) const noexcept
    {
        return static_cast<int>(
            std::lround(static_cast<double>(hostOffset) * RateNormalizer::kInternalSampleRate / getSampleRate()));
    }
    [[nodiscard]] int toHostSampleOffset(const int internalOffset, const int numHostSamples) const noexcept
    {
        const auto hostOffset = static_cast<int>(
            std::lround(static_cast<double>(internalOffset) * getSampleRate() / RateNormalizer::kInternalSampleRate));
        return std::clamp(hostOffset, 0, std::max(0, numHostSamples - 1));
    }

    int m_program{0};

    std::unique_ptr<RateNormalizer> fixedRunner;
    std::unique_ptr<DrumTrainerImpl<NumSamplesPerBlock>> pluginRunner;
    std::string m_lastAnalysisStatus;
    bool m_prevAnalysisOn{false};
    bool m_analysisStartedMetronome{false};
    juce::File m_drumMapPath;
    std::string m_drumMapError;
    uint32_t m_displayReadIndex{0};

    juce::AudioProcessorValueTreeState m_parameters;
    struct CcSlot
    {
        std::atomic<int> controller{-1};
        std::atomic<float> valueLow{0.f};
        std::atomic<float> valueHigh{0.f};
    };
    std::array<CcSlot, 5> m_ccActive{};
    std::atomic<int> m_learnTargetIndex{-1};
    std::atomic<int> m_lastLearnedIndex{-1};

    [[nodiscard]] static float clampToParamRange(const size_t idx, const float value) noexcept
    {
        const auto& r = kCcTargetFullRange[idx];
        return std::clamp(value, r.lo, r.hi);
    }

    void saveCcSettings() const
    {
        std::vector<CcMappingOverride> overrides;
        overrides.reserve(5);
        for (size_t i = 0; i < 5; ++i)
        {
            overrides.push_back({std::string(kCcTargetParamIds[i]),
                                 m_ccActive[i].controller.load(std::memory_order_relaxed),
                                 m_ccActive[i].valueLow.load(std::memory_order_relaxed),
                                 m_ccActive[i].valueHigh.load(std::memory_order_relaxed)});
        }
        CcSettings::save(overrides);
    }

    void handleMidiCc(const uint8_t controller, const uint8_t value7bit)
    {
        const auto learnIndex = m_learnTargetIndex.load(std::memory_order_relaxed);
        if (learnIndex >= 0)
        {
            m_ccActive[static_cast<size_t>(learnIndex)].controller.store(controller, std::memory_order_relaxed);
            m_learnTargetIndex.store(-1, std::memory_order_relaxed);
            m_lastLearnedIndex.store(learnIndex, std::memory_order_relaxed);
            return;
        }
        for (size_t i = 0; i < 5; ++i)
        {
            if (m_ccActive[i].controller.load(std::memory_order_relaxed) != controller)
            {
                continue;
            }
            const auto lo = m_ccActive[i].valueLow.load(std::memory_order_relaxed);
            const auto hi = m_ccActive[i].valueHigh.load(std::memory_order_relaxed);
            const auto raw = lo + (hi - lo) * (static_cast<float>(value7bit) / 127.f);
            if (auto* param =
                    m_parameters.getParameter(juce::String(kCcTargetParamIds[i].data(), kCcTargetParamIds[i].size())))
            {
                param->setValueNotifyingHost(param->convertTo0to1(raw));
            }
        }
    }
    std::vector<int> m_patchIndex;
    FileIo m_fileIo;
    AuthoringAudioRecorder m_authoringRecorder;
    juce::MidiMessageCollector m_authoringMidiCollector;
    // Declared last so it is destroyed first - its destructor blocks until every
    // in-flight request finishes, and a handler reaches into this processor meanwhile.
    AuthoringHttpServer m_authoringServer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioPluginAudioProcessor)
};
