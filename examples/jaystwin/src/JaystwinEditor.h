#pragma once
/*
 * AUTO GENERATED,
 * NOT A GOOD IDEA TO CHANGE STUFF HERE
 * Keep the file readonly
 */

#include <map>

#include "JaystwinProcessor.h"
#include "UiElements.h"


class AudioPluginAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        juce::Timer,
                                        juce::MenuBarModel,
                                        juce::ComponentListener
{
  public:
    explicit AudioPluginAudioProcessorEditor(AudioPluginAudioProcessor& p, juce::AudioProcessorValueTreeState& vts)
        : AudioProcessorEditor(&p)
        , processorRef(p)
        , valueTreeState(vts)
        , backgroundApp(juce::Colour(GuiConstants::instance().colors.background))
        , m_menuBar(this)
    {
        m_laf = std::make_unique<GuiLookAndFeel>();
        setLookAndFeel(m_laf.get());
        juce::LookAndFeel::setDefaultLookAndFeel(m_laf.get());
        addAndMakeVisible(m_menuBar);
        addAndMakeVisible(m_statusBar);
        initWidgets();
        setResizable(true, true);
        setResizeLimits(GuiConstants::instance().init.WindowWidth, GuiConstants::instance().init.WindowHeight, 4000,
                        3000);
        // Saved window bounds (position in particular) only make sense for the
        // Standalone app's own OS window. Applying a remembered on-screen X/Y to
        // a hosted plugin editor's top-level component can push its native peer
        // to coordinates outside any connected display, leaving the host with
        // an empty content area even though the editor itself constructed fine.
        if (processorRef.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        {
            const auto saved = AppSettings::loadWindowBounds(GuiConstants::instance().init.WindowWidth,
                                                             GuiConstants::instance().init.WindowHeight);
            setSize(saved.getWidth(), saved.getHeight());
        }
        else
        {
            setSize(GuiConstants::instance().init.WindowWidth, GuiConstants::instance().init.WindowHeight);
        }
        startTimerHz(GuiConstants::instance().init.TimerHertz);
    }

    ~AudioPluginAudioProcessorEditor() override
    {
        if (m_topLevel != nullptr)
        {
            m_topLevel->removeComponentListener(this);
        }
        stopTimer();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
        setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(backgroundApp);
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-conversion"
    void resized() override
    {
        auto area = getLocalBounds();
        m_menuBar.setBounds(area.removeFromTop(getLookAndFeel().getDefaultMenuBarHeight()));
        m_statusBar.setBounds(area.removeFromBottom(static_cast<int>(Constants::Text::labelHeight)));
        area = area.reduced(static_cast<int>(Constants::Margins::big));
        {
            // auto generated
            // const juce::FlexItem::Margin knobMargin = juce::FlexItem::Margin(Constants::Margins::small);
            const juce::FlexItem::Margin knobMarginSmall = juce::FlexItem::Margin(Constants::Margins::medium);
            std::vector<juce::Rectangle<int>> areas(5);
            const auto rowHeight = area.getHeight() / 11;
            areas[0] = area.removeFromTop(rowHeight * 2).reduced(Constants::Margins::small);
            areas[1] = area.removeFromTop(rowHeight * 2).reduced(Constants::Margins::small);
            areas[2] = area.removeFromTop(rowHeight * 2).reduced(Constants::Margins::small);
            areas[3] = area.removeFromTop(rowHeight * 2).reduced(Constants::Margins::small);
            areas[4] = area.reduced(Constants::Margins::small);

            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(gainDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(levelDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(cabinetDrop)
                                  .withFlex(1)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::center)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(divider1Divider)
                                  .withFlex(0)
                                  .withWidth(3.0f)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(brightSwitch)
                                  .withWidth(Constants::Text::labelWidth)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::center)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(bassDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(midDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(trebleDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[0].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(reverbDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(decayDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(dwellDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(springDrop)
                                  .withFlex(1)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::center)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(qualityDrop)
                                  .withFlex(1)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::center)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(kickSwitch)
                                  .withWidth(Constants::Text::labelWidth)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::center)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(divider2Divider)
                                  .withFlex(0)
                                  .withWidth(3.0f)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(tremoloSpeedDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(tremoloIntensityDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(tremoloOrganicDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[1].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(compressorThresholdDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(compressorRatioDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(compressorAttackDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(compressorReleaseDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(compressorMakeupDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(divider3Divider)
                                  .withFlex(0)
                                  .withWidth(3.0f)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(chorusSpeedDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(chorusDepthDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[2].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(slapTimeDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(slapMixDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(slapSpreadDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(divider4Divider)
                                  .withFlex(0)
                                  .withWidth(3.0f)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayLeftDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayRightDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayToneDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayMixDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedbackLeftToLeftDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedbackRightToLeftDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedbackLeftToRightDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedbackRightToRightDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[3].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(levelMeterGauge).withWidth(400).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(cpuGauge).withWidth(150).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(spectrogramGauge).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[4].toFloat());
            }
        }
    }
#pragma GCC diagnostic pop

    void timerCallback() override
    {
        if (processorRef.hasRunner())
        {
            cpuGauge.update(processorRef.getCpuLoad());
            levelMeterGauge.update(processorRef.getInputDbLoad(), processorRef.getOutputDbLoad());
            spectrogramGauge.update(processorRef.getSpectrogram());
            kickSwitch.tickFlash();
        }
    }

    void initWidgets()
    {
        addAndMakeVisible(bassDial);
        bassDial.reset(valueTreeState, "bass");
        bassDial.setLabelText(juce::String::fromUTF8("Bass"));
        bassDial.setTooltip(juce::String::fromUTF8("Bass (-5 to 5)"));
        addAndMakeVisible(midDial);
        midDial.reset(valueTreeState, "mid");
        midDial.setLabelText(juce::String::fromUTF8("Mid"));
        midDial.setTooltip(juce::String::fromUTF8("Mid (-5 to 5)"));
        addAndMakeVisible(trebleDial);
        trebleDial.reset(valueTreeState, "treble");
        trebleDial.setLabelText(juce::String::fromUTF8("Treble"));
        trebleDial.setTooltip(juce::String::fromUTF8("Treble (-5 to 5)"));
        addAndMakeVisible(gainDial);
        gainDial.reset(valueTreeState, "gain");
        gainDial.setLabelText(juce::String::fromUTF8("Gain"));
        gainDial.setTooltip(juce::String::fromUTF8("Gain (0 to 11)"));
        addAndMakeVisible(levelDial);
        levelDial.reset(valueTreeState, "level");
        levelDial.setLabelText(juce::String::fromUTF8("Level"));
        levelDial.setTooltip(juce::String::fromUTF8("Level (-30 to 12 dB)"));
        addAndMakeVisible(brightSwitch);
        brightSwitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            valueTreeState, "bright", brightSwitch);
        brightSwitch.setTooltip(juce::String::fromUTF8("Bright"));

        addAndMakeVisible(reverbDial);
        reverbDial.reset(valueTreeState, "reverb");
        reverbDial.setLabelText(juce::String::fromUTF8("Reverb"));
        reverbDial.setTooltip(juce::String::fromUTF8("Reverb (0 to 10)"));
        addAndMakeVisible(kickSwitch);
        kickSwitchAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(valueTreeState, "kick", kickSwitch);
        kickSwitch.setTooltip(juce::String::fromUTF8("Kick"));

        addAndMakeVisible(springDrop);
        springDrop.addItemList(valueTreeState.getParameter("spring")->getAllValueStrings(), 1);
        springDropAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            valueTreeState, "spring", springDrop);
        springDrop.setTooltip(juce::String::fromUTF8("Spring (Two springs, Three springs, One spring)"));
        addAndMakeVisible(decayDial);
        decayDial.reset(valueTreeState, "decay");
        decayDial.setLabelText(juce::String::fromUTF8("Decay"));
        decayDial.setTooltip(juce::String::fromUTF8("Decay (1.2 to 4 s)"));
        addAndMakeVisible(dwellDial);
        dwellDial.reset(valueTreeState, "dwell");
        dwellDial.setLabelText(juce::String::fromUTF8("Dwell"));
        dwellDial.setTooltip(juce::String::fromUTF8("Dwell (-24 to 12 dB)"));
        addAndMakeVisible(tremoloSpeedDial);
        tremoloSpeedDial.reset(valueTreeState, "tremoloSpeed");
        tremoloSpeedDial.setLabelText(juce::String::fromUTF8("Speed"));
        tremoloSpeedDial.setTooltip(juce::String::fromUTF8("Speed (0 to 10)"));
        addAndMakeVisible(tremoloIntensityDial);
        tremoloIntensityDial.reset(valueTreeState, "tremoloIntensity");
        tremoloIntensityDial.setLabelText(juce::String::fromUTF8("Intensity"));
        tremoloIntensityDial.setTooltip(juce::String::fromUTF8("Intensity (0 to 10)"));
        addAndMakeVisible(tremoloOrganicDial);
        tremoloOrganicDial.reset(valueTreeState, "tremoloOrganic");
        tremoloOrganicDial.setLabelText(juce::String::fromUTF8("Organic"));
        tremoloOrganicDial.setTooltip(juce::String::fromUTF8("Organic (0 to 10)"));
        addAndMakeVisible(compressorThresholdDial);
        compressorThresholdDial.reset(valueTreeState, "compressorThreshold");
        compressorThresholdDial.setLabelText(juce::String::fromUTF8("Threshold"));
        compressorThresholdDial.setTooltip(juce::String::fromUTF8("Threshold (-60 to 0 dB)"));
        addAndMakeVisible(compressorRatioDial);
        compressorRatioDial.reset(valueTreeState, "compressorRatio");
        compressorRatioDial.setLabelText(juce::String::fromUTF8("Ratio"));
        compressorRatioDial.setTooltip(juce::String::fromUTF8("Ratio (1 to 20)"));
        addAndMakeVisible(compressorAttackDial);
        compressorAttackDial.reset(valueTreeState, "compressorAttack");
        compressorAttackDial.setLabelText(juce::String::fromUTF8("Attack"));
        compressorAttackDial.setTooltip(juce::String::fromUTF8("Attack (5 to 100 ms)"));
        addAndMakeVisible(compressorReleaseDial);
        compressorReleaseDial.reset(valueTreeState, "compressorRelease");
        compressorReleaseDial.setLabelText(juce::String::fromUTF8("Release"));
        compressorReleaseDial.setTooltip(juce::String::fromUTF8("Release (50 to 1000 ms)"));
        addAndMakeVisible(compressorMakeupDial);
        compressorMakeupDial.reset(valueTreeState, "compressorMakeup");
        compressorMakeupDial.setLabelText(juce::String::fromUTF8("Makeup"));
        compressorMakeupDial.setTooltip(juce::String::fromUTF8("Makeup (0 to 24 dB)"));
        addAndMakeVisible(chorusSpeedDial);
        chorusSpeedDial.reset(valueTreeState, "chorusSpeed");
        chorusSpeedDial.setLabelText(juce::String::fromUTF8("Chorus Speed"));
        chorusSpeedDial.setTooltip(juce::String::fromUTF8("Chorus Speed (0 to 10)"));
        addAndMakeVisible(chorusDepthDial);
        chorusDepthDial.reset(valueTreeState, "chorusDepth");
        chorusDepthDial.setLabelText(juce::String::fromUTF8("Chorus Depth"));
        chorusDepthDial.setTooltip(juce::String::fromUTF8("Chorus Depth (0 to 10)"));
        addAndMakeVisible(slapTimeDial);
        slapTimeDial.reset(valueTreeState, "slapTime");
        slapTimeDial.setLabelText(juce::String::fromUTF8("Slap Time"));
        slapTimeDial.setTooltip(juce::String::fromUTF8("Slap Time (-250 to 250 ms)"));
        addAndMakeVisible(slapMixDial);
        slapMixDial.reset(valueTreeState, "slapMix");
        slapMixDial.setLabelText(juce::String::fromUTF8("Slap Mix"));
        slapMixDial.setTooltip(juce::String::fromUTF8("Slap Mix (0 to 10)"));
        addAndMakeVisible(slapSpreadDial);
        slapSpreadDial.reset(valueTreeState, "slapSpread");
        slapSpreadDial.setLabelText(juce::String::fromUTF8("Slap Spread"));
        slapSpreadDial.setTooltip(juce::String::fromUTF8("Slap Spread (0 to 10)"));
        addAndMakeVisible(delayLeftDial);
        delayLeftDial.reset(valueTreeState, "delayLeft");
        delayLeftDial.setLabelText(juce::String::fromUTF8("Delay Left"));
        delayLeftDial.setTooltip(juce::String::fromUTF8("Delay Left (10 to 10000 ms)"));
        addAndMakeVisible(delayRightDial);
        delayRightDial.reset(valueTreeState, "delayRight");
        delayRightDial.setLabelText(juce::String::fromUTF8("Delay Right"));
        delayRightDial.setTooltip(juce::String::fromUTF8("Delay Right (10 to 10000 ms)"));
        addAndMakeVisible(delayToneDial);
        delayToneDial.reset(valueTreeState, "delayTone");
        delayToneDial.setLabelText(juce::String::fromUTF8("Delay Tone"));
        delayToneDial.setTooltip(juce::String::fromUTF8("Delay Tone (0 to 10)"));
        addAndMakeVisible(delayMixDial);
        delayMixDial.reset(valueTreeState, "delayMix");
        delayMixDial.setLabelText(juce::String::fromUTF8("Delay Mix"));
        delayMixDial.setTooltip(juce::String::fromUTF8("Delay Mix (0 to 10)"));
        addAndMakeVisible(feedbackLeftToLeftDial);
        feedbackLeftToLeftDial.reset(valueTreeState, "feedbackLeftToLeft");
        feedbackLeftToLeftDial.setLabelText(juce::String::fromUTF8("Fdbk LL"));
        feedbackLeftToLeftDial.setTooltip(juce::String::fromUTF8("Fdbk LL (0 to 10)"));
        addAndMakeVisible(feedbackRightToLeftDial);
        feedbackRightToLeftDial.reset(valueTreeState, "feedbackRightToLeft");
        feedbackRightToLeftDial.setLabelText(juce::String::fromUTF8("Fdbk RL"));
        feedbackRightToLeftDial.setTooltip(juce::String::fromUTF8("Fdbk RL (0 to 10)"));
        addAndMakeVisible(feedbackLeftToRightDial);
        feedbackLeftToRightDial.reset(valueTreeState, "feedbackLeftToRight");
        feedbackLeftToRightDial.setLabelText(juce::String::fromUTF8("Fdbk LR"));
        feedbackLeftToRightDial.setTooltip(juce::String::fromUTF8("Fdbk LR (0 to 10)"));
        addAndMakeVisible(feedbackRightToRightDial);
        feedbackRightToRightDial.reset(valueTreeState, "feedbackRightToRight");
        feedbackRightToRightDial.setLabelText(juce::String::fromUTF8("Fdbk RR"));
        feedbackRightToRightDial.setTooltip(juce::String::fromUTF8("Fdbk RR (0 to 10)"));
        addAndMakeVisible(divider1Divider);
        addAndMakeVisible(divider2Divider);
        addAndMakeVisible(divider3Divider);
        addAndMakeVisible(divider4Divider);
        addAndMakeVisible(cabinetDrop);
        cabinetDrop.addItemList(valueTreeState.getParameter("cabinet")->getAllValueStrings(), 1);
        cabinetDropAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            valueTreeState, "cabinet", cabinetDrop);
        cabinetDrop.setTooltip(juce::String::fromUTF8("Cabinet (Jensen, Bludotone)"));
        addAndMakeVisible(qualityDrop);
        qualityDrop.addItemList(valueTreeState.getParameter("quality")->getAllValueStrings(), 1);
        qualityDropAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            valueTreeState, "quality", qualityDrop);
        qualityDrop.setTooltip(juce::String::fromUTF8("Reverb quality (Off, Econ, High)"));
        addAndMakeVisible(cpuGauge);
        cpuGauge.setLabelText(juce::String::fromUTF8("CPU"));
        cpuGauge.setTooltip(juce::String::fromUTF8("CPU (0 to 100 %)"));
        addAndMakeVisible(levelMeterGauge);
        levelMeterGauge.setLabelText(juce::String::fromUTF8("Level"));
        levelMeterGauge.setTooltip(juce::String::fromUTF8("Level (0 to 100 %)"));
        addAndMakeVisible(spectrogramGauge);
        spectrogramGauge.setLabelText(juce::String::fromUTF8("Spectrogram"));
        spectrogramGauge.setTooltip(juce::String::fromUTF8("Spectrogram"));
    }


    void parentHierarchyChanged() override
    {
        auto* top = getTopLevelComponent();
        if (top == this)
        {
            return;
        }

        if (m_topLevel != top)
        {
            if (m_topLevel != nullptr)
            {
                m_topLevel->removeComponentListener(this);
            }
            m_topLevel = top;
            m_topLevel->addComponentListener(this);
        }

        if (processorRef.wrapperType == juce::AudioProcessor::wrapperType_Standalone && !m_boundsRestored &&
            m_topLevel->isOnDesktop())
        {
            const auto saved = AppSettings::loadWindowBounds(getWidth(), getHeight());
            m_topLevel->setTopLeftPosition(saved.getX(), saved.getY());
            m_boundsRestored = true;
        }
    }

    void componentMovedOrResized(juce::Component& component, bool /*wasMoved*/, bool /*wasResized*/) override
    {
        if (m_boundsRestored)
        {
            AppSettings::saveWindowBounds(component.getScreenBounds());
        }
    }

    juce::StringArray getMenuBarNames() override
    {
        juce::StringArray names{"Theme"};
        names.add("Patches");

        names.add("About");
        return names;
    }

    juce::PopupMenu getMenuForIndex(int /*menuIndex*/, const juce::String& menuName) override
    {
        if (menuName == "Theme")
        {
            return buildThemeMenu();
        }
        if (menuName == "Patches")
        {
            return buildPatchesMenu();
        }

        if (menuName == "About")
        {
            return buildAboutMenu();
        }
        return {};
    }

    juce::PopupMenu buildThemeMenu()
    {
        juce::PopupMenu colorMenu;
        for (int i = 0; i < Themes::kHueCount; ++i)
        {
            colorMenu.addItem(i + 1, Themes::kHueNames[static_cast<size_t>(i)], true,
                              i == Themes::hueIndex(m_currentTheme));
        }

        juce::PopupMenu baseMenu;
        baseMenu.addItem(kThemeBaseBichromaticId, "Bichromatic", true,
                         Themes::family(m_currentTheme) == ui::ThemeFamily::Bichromatic);
        baseMenu.addItem(kThemeBaseTrichromaticId, "Trichromatic", true,
                         Themes::family(m_currentTheme) == ui::ThemeFamily::Trichromatic);

        juce::PopupMenu modeMenu;
        modeMenu.addItem(kThemeModeLightId, "Light", true, !Themes::isDark(m_currentTheme));
        modeMenu.addItem(kThemeModeDarkId, "Dark", true, Themes::isDark(m_currentTheme));

        juce::PopupMenu menu;
        menu.addSubMenu("Color", colorMenu);
        menu.addSubMenu("Base", baseMenu);
        menu.addSubMenu("Mode", modeMenu);
        return menu;
    }

    juce::PopupMenu buildAboutMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(kAboutShowInfoId, "License Info...");
        return menu;
    }

    void showAboutDialog()
    {
        const juce::String header = juce::String(JucePlugin_Name) + " v" + JucePlugin_VersionString;
        const juce::String body =
            juce::String(JucePlugin_Manufacturer) +
            "\n\n"
            "A Fender Twin Reverb (AB763 blackface, vibrato channel) for guitar: its three preamp triodes, the tone "
            "stack, the bright switch, the phase inverter and the four 6L6GC power tubes with the amp's feedback, the "
            "spring reverb with its driver and recovery tubes, and a 2x12 open-back cabinet, with an optical tremolo "
            "(lamp and photocell) after the dry signal and the reverb return meet, so it chops the reverb tail too.  "
            "Bass, Mid and Treble are the real Twin tone stack (bipolar here: 0 is the pot at noon, the Twin's 5): the "
            "knobs interact and the middle is always scooped. Gain is the amp's volume knob and goes up to eleven. "
            "Reverb 0 is the dry amp. Kick bumps the amp and the springs crash. Tremolo Speed runs from 3.7 to 11.7 "
            "Hz, Intensity 0 is off, and Organic adds a slow variation from cycle to cycle. A compressor sits in front "
            "of the amp, as a guitarist puts a compressor pedal: Threshold, Ratio, Attack and Release, and Makeup, a "
            "gain after it; Ratio 1 with Makeup 0 leaves the signal untouched. A Dimension-style chorus makes the "
            "signal stereo before the output stage, and each speaker has its own power stage, cabinet variant and "
            "spring tank: Speed and Depth, Depth 0 is off. Two delays follow the speakers. Slap is one short echo of "
            "up to 250 ms: Time is signed, positive puts it on the right speaker and negative on the left, Spread lets "
            "the other speaker have a share (0 is a mono slap), Mix crossfades with equal power. Delay is a stereo "
            "echo with a time per side, each from 10 ms to 10 s, a tone filter and a saturation in the loop: Four "
            "feedback knobs set how much of each side's echo returns to each side (Fdbk LL is left into left, Fdbk RL "
            "is right into left, and so on), and with them all at the top the echoes build up until the saturation "
            "holds them. Mix 0 switches either delay off.\n\nPart of the AbacDsp project - core DSP library is MIT "
            "licensed.\n\nBuilt with JUCE, licensed under AGPLv3 (or a commercial JUCE licence).\n\nFull third-party "
            "license details: THIRD-PARTY-LICENSES.md in the AbacDsp repository.";

        auto* aboutComponent = new AboutWindow();
        aboutComponent->setAboutText(body);

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned(aboutComponent);
        options.dialogTitle = header;
        options.dialogBackgroundColour = juce::Colour(GuiConstants::instance().colors.background);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.launchAsync();
    }

    void menuItemSelected(int menuItemID, int /*topLevelMenuIndex*/) override
    {
        if (menuItemID == kAboutShowInfoId)
        {
            showAboutDialog();
            return;
        }
        if (menuItemID >= 1 && menuItemID <= Themes::kHueCount)
        {
            applyTheme(Themes::withHue(m_currentTheme, menuItemID - 1));
            return;
        }
        if (menuItemID == kThemeModeLightId || menuItemID == kThemeModeDarkId)
        {
            applyTheme(Themes::withMode(m_currentTheme, menuItemID == kThemeModeDarkId));
            return;
        }
        if (menuItemID == kThemeBaseBichromaticId || menuItemID == kThemeBaseTrichromaticId)
        {
            const auto family =
                menuItemID == kThemeBaseTrichromaticId ? ui::ThemeFamily::Trichromatic : ui::ThemeFamily::Bichromatic;
            applyTheme(Themes::withFamily(m_currentTheme, family));
            return;
        }
        handlePatchMenuSelection(menuItemID);
    }

    void applyTheme(GuiConstants::Theme preset)
    {
        m_currentTheme = preset;
        AppSettings::saveTheme(preset);
        GuiConstants::setPreset(preset);
        setLookAndFeel(nullptr);
        m_laf = std::make_unique<GuiLookAndFeel>();
        setLookAndFeel(m_laf.get());
        juce::LookAndFeel::setDefaultLookAndFeel(m_laf.get());
        backgroundApp = juce::Colour(GuiConstants::instance().colors.background);
        cpuGauge.updateColors();
        levelMeterGauge.updateColors();
        spectrogramGauge.setGradientPreset(preset);

        repaint();
    }

    // AlertWindow::addTextEditor() copies ComboBox::outlineColourId onto the editor
    // (transparent in this LookAndFeel), leaving it invisible until it gains focus;
    // restore a visible outline and hand it keyboard focus so typing works immediately.
    void focusNameEditor(juce::AlertWindow& dialog)
    {
        if (auto* editor = dialog.getTextEditor("name"))
        {
            editor->setColour(juce::TextEditor::outlineColourId,
                              juce::Colour(GuiConstants::instance().colors.statusOutline));
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    // Joins a folder ("" means root) and a leaf name into the "folder/leaf" form
    // FileIo/LoopStorageService use on disk.
    [[nodiscard]] static juce::String combineFolderAndName(const juce::String& folder, const juce::String& name)
    {
        return folder.isEmpty() ? name : folder + "/" + name;
    }

    // Splits "folder/sub/leaf" back into {"folder/sub", "leaf"} to prefill a rename
    // dialog's two fields; folder is empty for a root-level name.
    [[nodiscard]] static std::pair<juce::String, juce::String> splitFolderAndName(const juce::String& fullName)
    {
        const int slashIndex = fullName.lastIndexOfChar('/');
        if (slashIndex < 0)
        {
            return {juce::String(), fullName};
        }
        return {fullName.substring(0, slashIndex), fullName.substring(slashIndex + 1)};
    }

    // The unique, sorted set of folder prefixes already used by an existing name list
    // (each entry "folder/leaf" or a root-level "leaf"), for a Save/Rename dialog's
    // folder dropdown.
    [[nodiscard]] static juce::StringArray collectFolderNames(const std::vector<juce::String>& names)
    {
        juce::StringArray folders;
        for (const auto& fullName : names)
        {
            const int slashIndex = fullName.lastIndexOfChar('/');
            if (slashIndex >= 0)
            {
                folders.addIfNotAlreadyThere(fullName.substring(0, slashIndex));
            }
        }
        folders.sort(false);
        return folders;
    }

    // Adds an editable folder dropdown to a Save/Rename dialog: existing folders to
    // pick from, or type a new one in the same box. currentValue empty means root.
    static void addFolderComboBox(juce::AlertWindow& dialog, const std::vector<juce::String>& existingNames,
                                  const juce::String& currentValue)
    {
        juce::StringArray items{"(none)"};
        items.addArray(collectFolderNames(existingNames));
        dialog.addComboBox("folder", items, "Folder:");
        if (auto* combo = dialog.getComboBoxComponent("folder"))
        {
            combo->setEditableText(true);
            combo->setText(currentValue.isEmpty() ? "(none)" : currentValue, juce::dontSendNotification);
        }
    }

    // Reads back addFolderComboBox()'s current value (picked or freely typed),
    // mapping the "(none)" placeholder back to root/empty.
    [[nodiscard]] static juce::String readFolderComboBox(const juce::AlertWindow& dialog)
    {
        if (auto* combo = dialog.getComboBoxComponent("folder"))
        {
            const auto text = combo->getText().trim();
            return text == "(none)" ? juce::String() : text;
        }
        return {};
    }

    // A "/" in a name (e.g. "chorus/classic tri chorus") groups it under a folder
    // submenu; root-level entries stay directly in the returned menu. Shared by the
    // patches and (when present) loops menus.
    juce::PopupMenu buildGroupedMenu(const std::vector<juce::String>& names, int idBase,
                                     const juce::String& tickedName = {})
    {
        juce::PopupMenu rootMenu;
        std::map<juce::String, juce::PopupMenu> folderMenus;
        for (size_t i = 0; i < names.size(); ++i)
        {
            const auto& fullName = names[i];
            const int itemId = idBase + static_cast<int>(i);
            const int slashIndex = fullName.lastIndexOfChar('/');
            if (slashIndex < 0)
            {
                rootMenu.addItem(itemId, fullName, true, fullName == tickedName);
            }
            else
            {
                const auto folder = fullName.substring(0, slashIndex);
                const auto leaf = fullName.substring(slashIndex + 1);
                folderMenus[folder].addItem(itemId, leaf, true, fullName == tickedName);
            }
        }
        for (auto& [folder, menu] : folderMenus)
        {
            rootMenu.addSubMenu(folder, menu);
        }
        return rootMenu;
    }

    juce::PopupMenu buildGroupedPatchMenu(int idBase, const juce::String& tickedName = {})
    {
        return buildGroupedMenu(m_patchMenuNames, idBase, tickedName);
    }

    juce::PopupMenu buildPatchesMenu()
    {
        m_patchMenuNames = processorRef.listPatchNames();
        const auto currentName = processorRef.getCurrentPatchName();

        auto loadMenu = buildGroupedPatchMenu(kPatchLoadIdBase, currentName);
        auto deleteMenu = buildGroupedPatchMenu(kPatchDeleteIdBase);
        auto renameMenu = buildGroupedPatchMenu(kPatchRenameIdBase);

        juce::PopupMenu patches;
        patches.addSubMenu("Load", loadMenu, !m_patchMenuNames.empty());
        patches.addItem(kPatchSaveId, "Save");
        patches.addItem(kPatchSaveAsId, "Save As...");
        patches.addSubMenu("Delete", deleteMenu, !m_patchMenuNames.empty());
        patches.addSubMenu("Rename", renameMenu, !m_patchMenuNames.empty());
        return patches;
    }

    void handlePatchMenuSelection(int menuItemID)
    {
        if (menuItemID == kPatchSaveId)
        {
            savePatchWithPrompt();
        }
        else if (menuItemID == kPatchSaveAsId)
        {
            promptSaveAs();
        }
        else if (menuItemID >= kPatchLoadIdBase &&
                 menuItemID < kPatchLoadIdBase + static_cast<int>(m_patchMenuNames.size()))
        {
            const auto& name = m_patchMenuNames[static_cast<size_t>(menuItemID - kPatchLoadIdBase)];
            processorRef.requestLoadPatch(name);
            m_statusBar.showMessage("Loaded '" + name + "'");
        }
        else if (menuItemID >= kPatchDeleteIdBase &&
                 menuItemID < kPatchDeleteIdBase + static_cast<int>(m_patchMenuNames.size()))
        {
            confirmAndDeletePatch(m_patchMenuNames[static_cast<size_t>(menuItemID - kPatchDeleteIdBase)]);
        }
        else if (menuItemID >= kPatchRenameIdBase &&
                 menuItemID < kPatchRenameIdBase + static_cast<int>(m_patchMenuNames.size()))
        {
            promptRename(m_patchMenuNames[static_cast<size_t>(menuItemID - kPatchRenameIdBase)]);
        }
    }

    void savePatchWithPrompt()
    {
        const auto currentName = processorRef.getCurrentPatchName();
        if (currentName.isEmpty())
        {
            promptSaveAs();
            return;
        }
        if (processorRef.saveCurrentPatchAs(currentName))
        {
            m_statusBar.showMessage("Saved '" + currentName + "'");
        }
        else
        {
            m_statusBar.showMessage("Save failed");
        }
    }

    void promptSaveAs()
    {
        const auto [folder, name] = splitFolderAndName(processorRef.getCurrentPatchName());
        m_patchNameDialog =
            std::make_unique<juce::AlertWindow>("Save Patch", juce::String(), juce::MessageBoxIconType::NoIcon);
        addFolderComboBox(*m_patchNameDialog, m_patchMenuNames, folder);
        m_patchNameDialog->addTextEditor("name", name, "Name:");
        m_patchNameDialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        m_patchNameDialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        m_patchNameDialog->enterModalState(true,
                                           juce::ModalCallbackFunction::create(
                                               [this](int result)
                                               {
                                                   const auto folderText = readFolderComboBox(*m_patchNameDialog);
                                                   const auto nameText =
                                                       m_patchNameDialog->getTextEditorContents("name").trim();
                                                   m_patchNameDialog.reset();
                                                   if (result != 1 || nameText.isEmpty())
                                                   {
                                                       return;
                                                   }
                                                   const auto fullName = combineFolderAndName(folderText, nameText);
                                                   if (processorRef.saveCurrentPatchAs(fullName))
                                                   {
                                                       m_statusBar.showMessage("Saved '" + fullName + "'");
                                                   }
                                                   else
                                                   {
                                                       m_statusBar.showMessage("Save failed");
                                                   }
                                               }),
                                           false);
        focusNameEditor(*m_patchNameDialog);
    }

    void promptRename(const juce::String& oldName)
    {
        const auto [folder, name] = splitFolderAndName(oldName);
        m_patchNameDialog = std::make_unique<juce::AlertWindow>("Rename Patch \"" + oldName + "\"", juce::String(),
                                                                juce::MessageBoxIconType::NoIcon);
        addFolderComboBox(*m_patchNameDialog, m_patchMenuNames, folder);
        m_patchNameDialog->addTextEditor("name", name, "Name:");
        m_patchNameDialog->addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
        m_patchNameDialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        m_patchNameDialog->enterModalState(true,
                                           juce::ModalCallbackFunction::create(
                                               [this, oldName](int result)
                                               {
                                                   const auto folderText = readFolderComboBox(*m_patchNameDialog);
                                                   const auto nameText =
                                                       m_patchNameDialog->getTextEditorContents("name").trim();
                                                   m_patchNameDialog.reset();
                                                   if (result != 1 || nameText.isEmpty())
                                                   {
                                                       return;
                                                   }
                                                   const auto newName = combineFolderAndName(folderText, nameText);
                                                   if (newName == oldName)
                                                   {
                                                       return;
                                                   }
                                                   if (processorRef.renamePatch(oldName, newName))
                                                   {
                                                       m_statusBar.showMessage("Renamed to '" + newName + "'");
                                                   }
                                                   else
                                                   {
                                                       m_statusBar.showMessage("Rename failed");
                                                   }
                                               }),
                                           false);
        focusNameEditor(*m_patchNameDialog);
    }

    void confirmAndDeletePatch(const juce::String& name)
    {
        juce::NativeMessageBox::showForOptionsAsync(juce::MessageBoxOptions()
                                                        .withIconType(juce::MessageBoxIconType::WarningIcon)
                                                        .withTitle("Delete Patch")
                                                        .withMessage("Delete patch \"" + name + "\"?")
                                                        .withButton("Yes", 0)
                                                        .withButton("No", 1),
                                                    [this, name](int result)
                                                    {
                                                        if (result != 0)
                                                        {
                                                            return;
                                                        }
                                                        if (processorRef.deletePatchNamed(name))
                                                        {
                                                            m_statusBar.showMessage("Deleted '" + name + "'");
                                                        }
                                                        else
                                                        {
                                                            m_statusBar.showMessage("Delete failed");
                                                        }
                                                    });
    }


  private:
    AudioPluginAudioProcessor& processorRef;
    juce::AudioProcessorValueTreeState& valueTreeState;
    std::unique_ptr<GuiLookAndFeel> m_laf;
    juce::Colour backgroundApp;
    juce::MenuBarComponent m_menuBar;
    StatusBar m_statusBar;
    juce::TooltipWindow m_tooltipWindow{this};
    juce::Component* m_topLevel{nullptr};
    bool m_boundsRestored{false};
    GuiConstants::Theme m_currentTheme{AppSettings::loadTheme()};
    static constexpr int kThemeModeLightId = 9000;
    static constexpr int kThemeModeDarkId = 9001;
    static constexpr int kThemeBaseBichromaticId = 9002;
    static constexpr int kThemeBaseTrichromaticId = 9003;
    static constexpr int kAboutShowInfoId = 14000;
    static constexpr int kPatchSaveId = 1000;
    static constexpr int kPatchSaveAsId = 1001;
    static constexpr int kPatchLoadIdBase = 2000;
    static constexpr int kPatchDeleteIdBase = 3000;
    static constexpr int kPatchRenameIdBase = 4000;
    std::unique_ptr<juce::AlertWindow> m_patchNameDialog;
    std::vector<juce::String> m_patchMenuNames;


    CustomRotaryDial bassDial{this};
    CustomRotaryDial midDial{this};
    CustomRotaryDial trebleDial{this};
    CustomRotaryDial gainDial{this};
    CustomRotaryDial levelDial{this};
    juce::ToggleButton brightSwitch{juce::String::fromUTF8("Bright")};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> brightSwitchAttachment;
    CustomRotaryDial reverbDial{this};
    MomentaryToggleButton kickSwitch{juce::String::fromUTF8("Kick")};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> kickSwitchAttachment;
    juce::ComboBox springDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> springDropAttachment;
    CustomRotaryDial decayDial{this};
    CustomRotaryDial dwellDial{this};
    CustomRotaryDial tremoloSpeedDial{this};
    CustomRotaryDial tremoloIntensityDial{this};
    CustomRotaryDial tremoloOrganicDial{this};
    CustomRotaryDial compressorThresholdDial{this};
    CustomRotaryDial compressorRatioDial{this};
    CustomRotaryDial compressorAttackDial{this};
    CustomRotaryDial compressorReleaseDial{this};
    CustomRotaryDial compressorMakeupDial{this};
    CustomRotaryDial chorusSpeedDial{this};
    CustomRotaryDial chorusDepthDial{this};
    CustomRotaryDial slapTimeDial{this};
    CustomRotaryDial slapMixDial{this};
    CustomRotaryDial slapSpreadDial{this};
    CustomRotaryDial delayLeftDial{this};
    CustomRotaryDial delayRightDial{this};
    CustomRotaryDial delayToneDial{this};
    CustomRotaryDial delayMixDial{this};
    CustomRotaryDial feedbackLeftToLeftDial{this};
    CustomRotaryDial feedbackRightToLeftDial{this};
    CustomRotaryDial feedbackLeftToRightDial{this};
    CustomRotaryDial feedbackRightToRightDial{this};
    SectionDivider divider1Divider{};
    SectionDivider divider2Divider{};
    SectionDivider divider3Divider{};
    SectionDivider divider4Divider{};
    juce::ComboBox cabinetDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cabinetDropAttachment;
    juce::ComboBox qualityDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityDropAttachment;
    CpuGauge cpuGauge{};
    Gauge levelMeterGauge{};
    SpectrogramDisplay spectrogramGauge{AppSettings::loadTheme()};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioPluginAudioProcessorEditor)
};
