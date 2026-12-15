#pragma once
/*
 * AUTO GENERATED,
 * NOT A GOOD IDEA TO CHANGE STUFF HERE
 * Keep the file readonly
 */

#include <juce_audio_processors/juce_audio_processors.h>

#include "Analysis/EnvelopeFollower.h"
#include "Analysis/Spectrogram.h"
#include "SamplerateConverter/InternalRateNormalizingProcessor.h"
#include "UiElements.h"
#include "impl/CcMapping.h"
#include "impl/CcSettings.h"
#include "impl/FileIo.h"
#include "impl/JaysTwinImpl.h"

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
        , m_avgCpu(8, 0)
        , m_head{0}
        , m_runningWindowCpu(8 * 300)
        , m_envInput{AbacDsp::RmsFollower(10000), AbacDsp::RmsFollower(10000)}
        , m_envOutput{AbacDsp::RmsFollower(10000), AbacDsp::RmsFollower(10000)}
        , m_spectrogram{}
        , m_patchIndex(0, 0)
    {
        m_parameters.addParameterListener("bass", this);
        m_parameters.addParameterListener("mid", this);
        m_parameters.addParameterListener("treble", this);
        m_parameters.addParameterListener("gain", this);
        m_parameters.addParameterListener("level", this);
        m_parameters.addParameterListener("bright", this);
        m_parameters.addParameterListener("reverb", this);
        m_parameters.addParameterListener("kick", this);
        m_parameters.addParameterListener("spring", this);
        m_parameters.addParameterListener("decay", this);
        m_parameters.addParameterListener("dwell", this);
        m_parameters.addParameterListener("tremoloSpeed", this);
        m_parameters.addParameterListener("tremoloIntensity", this);
        m_parameters.addParameterListener("tremoloOrganic", this);
        m_parameters.addParameterListener("compressorThreshold", this);
        m_parameters.addParameterListener("compressorRatio", this);
        m_parameters.addParameterListener("compressorAttack", this);
        m_parameters.addParameterListener("compressorRelease", this);
        m_parameters.addParameterListener("compressorMakeup", this);
        m_parameters.addParameterListener("chorusSpeed", this);
        m_parameters.addParameterListener("chorusDepth", this);
        m_parameters.addParameterListener("slapTime", this);
        m_parameters.addParameterListener("slapMix", this);
        m_parameters.addParameterListener("slapSpread", this);
        m_parameters.addParameterListener("delayLeft", this);
        m_parameters.addParameterListener("delayRight", this);
        m_parameters.addParameterListener("delayTone", this);
        m_parameters.addParameterListener("delayMix", this);
        m_parameters.addParameterListener("feedbackLeftToLeft", this);
        m_parameters.addParameterListener("feedbackRightToLeft", this);
        m_parameters.addParameterListener("feedbackLeftToRight", this);
        m_parameters.addParameterListener("feedbackRightToRight", this);
        m_parameters.addParameterListener("cabinet", this);
        m_parameters.addParameterListener("quality", this);

        m_fileIo.initialize(m_patchIndex);
    }
    ~AudioPluginAudioProcessor() override
    {
        m_parameters.removeParameterListener("bass", this);
        m_parameters.removeParameterListener("mid", this);
        m_parameters.removeParameterListener("treble", this);
        m_parameters.removeParameterListener("gain", this);
        m_parameters.removeParameterListener("level", this);
        m_parameters.removeParameterListener("bright", this);
        m_parameters.removeParameterListener("reverb", this);
        m_parameters.removeParameterListener("kick", this);
        m_parameters.removeParameterListener("spring", this);
        m_parameters.removeParameterListener("decay", this);
        m_parameters.removeParameterListener("dwell", this);
        m_parameters.removeParameterListener("tremoloSpeed", this);
        m_parameters.removeParameterListener("tremoloIntensity", this);
        m_parameters.removeParameterListener("tremoloOrganic", this);
        m_parameters.removeParameterListener("compressorThreshold", this);
        m_parameters.removeParameterListener("compressorRatio", this);
        m_parameters.removeParameterListener("compressorAttack", this);
        m_parameters.removeParameterListener("compressorRelease", this);
        m_parameters.removeParameterListener("compressorMakeup", this);
        m_parameters.removeParameterListener("chorusSpeed", this);
        m_parameters.removeParameterListener("chorusDepth", this);
        m_parameters.removeParameterListener("slapTime", this);
        m_parameters.removeParameterListener("slapMix", this);
        m_parameters.removeParameterListener("slapSpread", this);
        m_parameters.removeParameterListener("delayLeft", this);
        m_parameters.removeParameterListener("delayRight", this);
        m_parameters.removeParameterListener("delayTone", this);
        m_parameters.removeParameterListener("delayMix", this);
        m_parameters.removeParameterListener("feedbackLeftToLeft", this);
        m_parameters.removeParameterListener("feedbackRightToLeft", this);
        m_parameters.removeParameterListener("feedbackLeftToRight", this);
        m_parameters.removeParameterListener("feedbackRightToRight", this);
        m_parameters.removeParameterListener("cabinet", this);
        m_parameters.removeParameterListener("quality", this);
    }

    void prepareToPlay(const double sampleRate, const int samplesPerBlock) override
    {
        pluginRunner = std::make_unique<JaysTwinImpl<NumSamplesPerBlock>>(RateNormalizer::kInternalSampleRate);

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
            juce::ParameterID("bass", 1), juce::String::fromUTF8("Bass"),
            juce::NormalisableRange<float>(-5, 5, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("mid", 1), juce::String::fromUTF8("Mid"),
            juce::NormalisableRange<float>(-5, 5, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("treble", 1), juce::String::fromUTF8("Treble"),
            juce::NormalisableRange<float>(-5, 5, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("gain", 1), juce::String::fromUTF8("Gain"),
            juce::NormalisableRange<float>(0, 11, 0.1, 1, false), 3,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("level", 1), juce::String::fromUTF8("Level"),
            juce::NormalisableRange<float>(-30, 12, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("bright", 1),
                                                                    juce::String::fromUTF8("Bright"), 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("reverb", 1), juce::String::fromUTF8("Reverb"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 2,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("kick", 1),
                                                                    juce::String::fromUTF8("Kick"), 0));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("spring", 1), juce::String::fromUTF8("Spring"),
            juce::StringArray{juce::String::fromUTF8("Two springs"), juce::String::fromUTF8("Three springs"),
                              juce::String::fromUTF8("One spring")},
            0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("decay", 1), juce::String::fromUTF8("Decay"),
            juce::NormalisableRange<float>(1.2, 4, 0.01, 1, false), 3.4,
            juce::AudioParameterFloatAttributes{}.withLabel("s").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 2) + " s"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("dwell", 1), juce::String::fromUTF8("Dwell"),
            juce::NormalisableRange<float>(-24, 12, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("tremoloSpeed", 1), juce::String::fromUTF8("Speed"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 5,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("tremoloIntensity", 1), juce::String::fromUTF8("Intensity"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("tremoloOrganic", 1), juce::String::fromUTF8("Organic"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("compressorThreshold", 1), juce::String::fromUTF8("Threshold"),
            juce::NormalisableRange<float>(-60, 0, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("compressorRatio", 1), juce::String::fromUTF8("Ratio"),
            juce::NormalisableRange<float>(1, 20, 0.1, 1, false), 1,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("compressorAttack", 1), juce::String::fromUTF8("Attack"),
            juce::NormalisableRange<float>(5, 100, 0.1, 0.41, false), 20,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("compressorRelease", 1), juce::String::fromUTF8("Release"),
            juce::NormalisableRange<float>(50, 1000, 1, 0.41, false), 100,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 0) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("compressorMakeup", 1), juce::String::fromUTF8("Makeup"),
            juce::NormalisableRange<float>(0, 24, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("dB").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " dB"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("chorusSpeed", 1), juce::String::fromUTF8("Chorus Speed"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 5,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("chorusDepth", 1), juce::String::fromUTF8("Chorus Depth"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("slapTime", 1), juce::String::fromUTF8("Slap Time"),
            juce::NormalisableRange<float>(-250, 250, 1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 0) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("slapMix", 1), juce::String::fromUTF8("Slap Mix"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("slapSpread", 1), juce::String::fromUTF8("Slap Spread"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 10,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("delayLeft", 1), juce::String::fromUTF8("Delay Left"),
            juce::NormalisableRange<float>(10, 10000, 1, 0.2, false), 320,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 0) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("delayRight", 1), juce::String::fromUTF8("Delay Right"),
            juce::NormalisableRange<float>(10, 10000, 1, 0.2, false), 480,
            juce::AudioParameterFloatAttributes{}.withLabel("ms").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 0) + " ms"; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("delayTone", 1), juce::String::fromUTF8("Delay Tone"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 6,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("delayMix", 1), juce::String::fromUTF8("Delay Mix"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("feedbackLeftToLeft", 1), juce::String::fromUTF8("Fdbk LL"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("feedbackRightToLeft", 1), juce::String::fromUTF8("Fdbk RL"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("feedbackLeftToRight", 1), juce::String::fromUTF8("Fdbk LR"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID("feedbackRightToRight", 1), juce::String::fromUTF8("Fdbk RR"),
            juce::NormalisableRange<float>(0, 10, 0.1, 1, false), 0,
            juce::AudioParameterFloatAttributes{}.withLabel("").withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " "; })));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("cabinet", 1), juce::String::fromUTF8("Cabinet"),
            juce::StringArray{juce::String::fromUTF8("Jensen"), juce::String::fromUTF8("Bludotone")}, 0));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID("quality", 1), juce::String::fromUTF8("Reverb quality"),
            juce::StringArray{juce::String::fromUTF8("Off"), juce::String::fromUTF8("Econ"),
                              juce::String::fromUTF8("High")},
            2));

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
            {"bass",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setBass(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::bass, v);
             }},
            {"mid",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setMid(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::mid, v);
             }},
            {"treble",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setTreble(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::treble, v);
             }},
            {"gain",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setGain(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::gain, v);
             }},
            {"level",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setLevel(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::level, v);
             }},
            {"bright",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setBright(static_cast<bool>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::bright, v);
             }},
            {"reverb",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setReverb(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::reverb, v);
             }},
            {"kick",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setKick(static_cast<bool>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::kick, v);
             }},
            {"spring",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSpring(static_cast<size_t>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::spring, v);
             }},
            {"decay",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDecay(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::decay, v);
             }},
            {"dwell",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDwell(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::dwell, v);
             }},
            {"tremoloSpeed",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setTremoloSpeed(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::tremoloSpeed, v);
             }},
            {"tremoloIntensity",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setTremoloIntensity(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::tremoloIntensity, v);
             }},
            {"tremoloOrganic",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setTremoloOrganic(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::tremoloOrganic, v);
             }},
            {"compressorThreshold",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCompressorThreshold(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::compressorThreshold, v);
             }},
            {"compressorRatio",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCompressorRatio(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::compressorRatio, v);
             }},
            {"compressorAttack",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCompressorAttack(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::compressorAttack, v);
             }},
            {"compressorRelease",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCompressorRelease(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::compressorRelease, v);
             }},
            {"compressorMakeup",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCompressorMakeup(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::compressorMakeup, v);
             }},
            {"chorusSpeed",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setChorusSpeed(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::chorusSpeed, v);
             }},
            {"chorusDepth",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setChorusDepth(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::chorusDepth, v);
             }},
            {"slapTime",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSlapTime(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::slapTime, v);
             }},
            {"slapMix",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSlapMix(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::slapMix, v);
             }},
            {"slapSpread",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setSlapSpread(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::slapSpread, v);
             }},
            {"delayLeft",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDelayLeft(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::delayLeft, v);
             }},
            {"delayRight",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDelayRight(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::delayRight, v);
             }},
            {"delayTone",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDelayTone(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::delayTone, v);
             }},
            {"delayMix",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setDelayMix(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::delayMix, v);
             }},
            {"feedbackLeftToLeft",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setFeedbackLeftToLeft(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::feedbackLeftToLeft, v);
             }},
            {"feedbackRightToLeft",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setFeedbackRightToLeft(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::feedbackRightToLeft, v);
             }},
            {"feedbackLeftToRight",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setFeedbackLeftToRight(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::feedbackLeftToRight, v);
             }},
            {"feedbackRightToRight",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setFeedbackRightToRight(v);
                 p.m_fileIo.updateParameter(PatchParameters::Id::feedbackRightToRight, v);
             }},
            {"cabinet",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setCabinet(static_cast<size_t>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::cabinet, v);
             }},
            {"quality",
             [](AudioPluginAudioProcessor& p, const float v)
             {
                 p.pluginRunner->setQuality(static_cast<size_t>(v));
                 p.m_fileIo.updateParameter(PatchParameters::Id::quality, v);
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
        if (auto* p = m_parameters.getParameter("bass"))
        {
            const auto& range = m_parameters.getParameterRange("bass");
            float normalized = range.convertTo0to1(static_cast<float>(params.bass));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("mid"))
        {
            const auto& range = m_parameters.getParameterRange("mid");
            float normalized = range.convertTo0to1(static_cast<float>(params.mid));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("treble"))
        {
            const auto& range = m_parameters.getParameterRange("treble");
            float normalized = range.convertTo0to1(static_cast<float>(params.treble));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("gain"))
        {
            const auto& range = m_parameters.getParameterRange("gain");
            float normalized = range.convertTo0to1(static_cast<float>(params.gain));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("level"))
        {
            const auto& range = m_parameters.getParameterRange("level");
            float normalized = range.convertTo0to1(static_cast<float>(params.level));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("bright"))
        {
            const auto& range = m_parameters.getParameterRange("bright");
            float normalized = range.convertTo0to1(static_cast<float>(params.bright));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("reverb"))
        {
            const auto& range = m_parameters.getParameterRange("reverb");
            float normalized = range.convertTo0to1(static_cast<float>(params.reverb));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("kick"))
        {
            const auto& range = m_parameters.getParameterRange("kick");
            float normalized = range.convertTo0to1(static_cast<float>(params.kick));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("spring"))
        {
            const auto& range = m_parameters.getParameterRange("spring");
            float normalized = range.convertTo0to1(static_cast<float>(params.spring));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("decay"))
        {
            const auto& range = m_parameters.getParameterRange("decay");
            float normalized = range.convertTo0to1(static_cast<float>(params.decay));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("dwell"))
        {
            const auto& range = m_parameters.getParameterRange("dwell");
            float normalized = range.convertTo0to1(static_cast<float>(params.dwell));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("tremoloSpeed"))
        {
            const auto& range = m_parameters.getParameterRange("tremoloSpeed");
            float normalized = range.convertTo0to1(static_cast<float>(params.tremoloSpeed));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("tremoloIntensity"))
        {
            const auto& range = m_parameters.getParameterRange("tremoloIntensity");
            float normalized = range.convertTo0to1(static_cast<float>(params.tremoloIntensity));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("tremoloOrganic"))
        {
            const auto& range = m_parameters.getParameterRange("tremoloOrganic");
            float normalized = range.convertTo0to1(static_cast<float>(params.tremoloOrganic));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("compressorThreshold"))
        {
            const auto& range = m_parameters.getParameterRange("compressorThreshold");
            float normalized = range.convertTo0to1(static_cast<float>(params.compressorThreshold));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("compressorRatio"))
        {
            const auto& range = m_parameters.getParameterRange("compressorRatio");
            float normalized = range.convertTo0to1(static_cast<float>(params.compressorRatio));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("compressorAttack"))
        {
            const auto& range = m_parameters.getParameterRange("compressorAttack");
            float normalized = range.convertTo0to1(static_cast<float>(params.compressorAttack));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("compressorRelease"))
        {
            const auto& range = m_parameters.getParameterRange("compressorRelease");
            float normalized = range.convertTo0to1(static_cast<float>(params.compressorRelease));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("compressorMakeup"))
        {
            const auto& range = m_parameters.getParameterRange("compressorMakeup");
            float normalized = range.convertTo0to1(static_cast<float>(params.compressorMakeup));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("chorusSpeed"))
        {
            const auto& range = m_parameters.getParameterRange("chorusSpeed");
            float normalized = range.convertTo0to1(static_cast<float>(params.chorusSpeed));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("chorusDepth"))
        {
            const auto& range = m_parameters.getParameterRange("chorusDepth");
            float normalized = range.convertTo0to1(static_cast<float>(params.chorusDepth));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("slapTime"))
        {
            const auto& range = m_parameters.getParameterRange("slapTime");
            float normalized = range.convertTo0to1(static_cast<float>(params.slapTime));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("slapMix"))
        {
            const auto& range = m_parameters.getParameterRange("slapMix");
            float normalized = range.convertTo0to1(static_cast<float>(params.slapMix));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("slapSpread"))
        {
            const auto& range = m_parameters.getParameterRange("slapSpread");
            float normalized = range.convertTo0to1(static_cast<float>(params.slapSpread));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("delayLeft"))
        {
            const auto& range = m_parameters.getParameterRange("delayLeft");
            float normalized = range.convertTo0to1(static_cast<float>(params.delayLeft));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("delayRight"))
        {
            const auto& range = m_parameters.getParameterRange("delayRight");
            float normalized = range.convertTo0to1(static_cast<float>(params.delayRight));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("delayTone"))
        {
            const auto& range = m_parameters.getParameterRange("delayTone");
            float normalized = range.convertTo0to1(static_cast<float>(params.delayTone));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("delayMix"))
        {
            const auto& range = m_parameters.getParameterRange("delayMix");
            float normalized = range.convertTo0to1(static_cast<float>(params.delayMix));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("feedbackLeftToLeft"))
        {
            const auto& range = m_parameters.getParameterRange("feedbackLeftToLeft");
            float normalized = range.convertTo0to1(static_cast<float>(params.feedbackLeftToLeft));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("feedbackRightToLeft"))
        {
            const auto& range = m_parameters.getParameterRange("feedbackRightToLeft");
            float normalized = range.convertTo0to1(static_cast<float>(params.feedbackRightToLeft));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("feedbackLeftToRight"))
        {
            const auto& range = m_parameters.getParameterRange("feedbackLeftToRight");
            float normalized = range.convertTo0to1(static_cast<float>(params.feedbackLeftToRight));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("feedbackRightToRight"))
        {
            const auto& range = m_parameters.getParameterRange("feedbackRightToRight");
            float normalized = range.convertTo0to1(static_cast<float>(params.feedbackRightToRight));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("cabinet"))
        {
            const auto& range = m_parameters.getParameterRange("cabinet");
            float normalized = range.convertTo0to1(static_cast<float>(params.cabinet));
            p->setValueNotifyingHost(normalized);
        }
        if (auto* p = m_parameters.getParameter("quality"))
        {
            const auto& range = m_parameters.getParameterRange("quality");
            float normalized = range.convertTo0to1(static_cast<float>(params.quality));
            p->setValueNotifyingHost(normalized);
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


    void computeCpuLoad(std::chrono::nanoseconds elapsed, size_t numSamples)
    {
        samplesProcessed += numSamples;
        elapsedTotalNanoSeconds += static_cast<size_t>(elapsed.count());
        constexpr float secondsPoll = 0.5f;
        if (static_cast<float>(samplesProcessed) > static_cast<float>(m_sampleRate) * secondsPoll)
        {
            const auto pRate = static_cast<float>(100.0 * static_cast<double>(elapsedTotalNanoSeconds) /
                                                  (secondsPoll * 1'000'000'000.0));
            m_runningWindowCpu += static_cast<size_t>(pRate * 100.f);
            m_runningWindowCpu -= m_avgCpu[m_head];
            m_avgCpu[m_head++] = static_cast<size_t>(pRate * 100.f);
            m_head = m_head % m_avgCpu.size();
            m_cpuLoad.store(static_cast<float>(m_runningWindowCpu) * 0.01f / static_cast<float>(m_avgCpu.size()));
            elapsedTotalNanoSeconds = 0;
            samplesProcessed = 0;
        }
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override
    {
        juce::ScopedNoDenormals noDenormals;
        const auto beginTime = std::chrono::high_resolution_clock::now();

        if (!midiMessages.isEmpty())
        {
            for (const auto& msg : midiMessages)
            {
                pluginRunner->processMidi(msg.data);
            }
        }
        for (int c = 0; c < std::min(2, buffer.getNumChannels()); ++c)
        {
            m_envInput[c].feed(std::span{buffer.getReadPointer(c), static_cast<size_t>(buffer.getNumSamples())});
            m_inputDb[c].store(std::log10(m_envInput[c].getRms()) * 20.f);
        }
        if (getTotalNumOutputChannels() == 2)
        {
            fixedRunner->processBlock(buffer);
        }
        for (int c = 0; c < std::min(2, buffer.getNumChannels()); ++c)
        {
            m_envOutput[c].feed(std::span{buffer.getReadPointer(c), static_cast<size_t>(buffer.getNumSamples())});
            m_outputDb[c].store(std::log10(m_envOutput[c].getRms()) * 20.f);
        }
        m_spectrogram.processBlock(std::span{buffer.getReadPointer(0), static_cast<size_t>(buffer.getNumSamples())});
        const auto endTime = std::chrono::high_resolution_clock::now();
        computeCpuLoad(std::chrono::duration_cast<std::chrono::nanoseconds>(endTime - beginTime),
                       static_cast<size_t>(buffer.getNumSamples()));
    }

#pragma GCC diagnostic pop

    [[nodiscard]] float getCpuLoad() const
    {
        return m_cpuLoad.load();
    }


    [[nodiscard]] std::pair<float, float> getInputDbLoad() const
    {
        return {m_inputDb[0].load(), m_inputDb[1].load()};
    }

    [[nodiscard]] std::pair<float, float> getOutputDbLoad() const
    {
        return {m_outputDb[0].load(), m_outputDb[1].load()};
    }
    [[nodiscard]] AbacDsp::SpectrumImageSet getSpectrogram() const
    {
        return m_spectrogram.getImageSet();
    }

    [[nodiscard]] bool hasRunner() const
    {
        return pluginRunner.get() != nullptr;
    }
    float m_maxValue{0.f};
    size_t elapsedTotalNanoSeconds{0};
    size_t samplesProcessed = 0;

  private:
    size_t m_sampleRate{48000};

    static bool isChanged(const float a, const float b)
    {
        return std::abs(a - b) > 1E-8f;
    }

    int m_program{0};

    std::unique_ptr<RateNormalizer> fixedRunner;
    std::unique_ptr<JaysTwinImpl<NumSamplesPerBlock>> pluginRunner;

    juce::AudioProcessorValueTreeState m_parameters;
    // CPU-Load
    std::atomic<float> m_cpuLoad;
    std::vector<size_t> m_avgCpu;
    size_t m_head{};
    size_t m_runningWindowCpu;
    // VU-Meter
    std::atomic<float> m_inputDb[2];
    std::atomic<float> m_outputDb[2];
    std::array<AbacDsp::RmsFollower, 2> m_envInput;
    std::array<AbacDsp::RmsFollower, 2> m_envOutput;
    AbacDsp::SimpleSpectrogram m_spectrogram;
    std::vector<int> m_patchIndex;
    FileIo m_fileIo;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioPluginAudioProcessor)
};
