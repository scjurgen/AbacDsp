#pragma once
/*
 * AUTO GENERATED,
 * NOT A GOOD IDEA TO CHANGE STUFF HERE
 * Keep the file readonly
 */

#include <map>

#include "SamplePlayerProcessor.h"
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
        auto pageSwitchArea = area.removeFromTop(static_cast<int>(Constants::Text::labelHeight));
        m_pagePerformanceButton.setBounds(pageSwitchArea.removeFromLeft(pageSwitchArea.getWidth() / 2));
        m_pageSettingsButton.setBounds(pageSwitchArea);
        area = area.reduced(static_cast<int>(Constants::Margins::big));
        if (m_currentPage == Page::Performance)
        {
            // auto generated
            // const juce::FlexItem::Margin knobMargin = juce::FlexItem::Margin(Constants::Margins::small);
            const juce::FlexItem::Margin knobMarginSmall = juce::FlexItem::Margin(Constants::Margins::medium);
            std::vector<juce::Rectangle<int>> areas(1);
            areas[0] = area.reduced(Constants::Margins::small);

            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(levelGauge).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[0].toFloat());
            }
        }
        else
        {
            // auto generated
            // const juce::FlexItem::Margin knobMargin = juce::FlexItem::Margin(Constants::Margins::small);
            const juce::FlexItem::Margin knobMarginSmall = juce::FlexItem::Margin(Constants::Margins::medium);

            std::vector<juce::Rectangle<int>> areas(5);
            const auto colWidth = area.getWidth() / 10;
            const auto rowHeight = area.getHeight() / 6;
            areas[0] = area.removeFromLeft(colWidth * 1).reduced(Constants::Margins::small);
            areas[1] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[2] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[3] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[4] = area.reduced(Constants::Margins::small);

            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::column;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(typeDrop)
                                  .withFlex(0)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(subsetDrop)
                                  .withFlex(0)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(soloDrop)
                                  .withFlex(0)
                                  .withHeight(Constants::Text::labelHeight)
                                  .withAlignSelf(juce::FlexItem::AlignSelf::stretch)
                                  .withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(volDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(reverbLevelWetDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(reverbDecayDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(reverbShimmerDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(levelGauge).withHeight(100).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(cpuGauge).withHeight(100).withMargin(knobMarginSmall));
                box.performLayout(areas[0].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(vol1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol5Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol6Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol7Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol8Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol9Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(vol10Dial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[1].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(pitch1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch5Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch6Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch7Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch8Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch9Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(pitch10Dial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[2].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(revFeed1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed5Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed6Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed7Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed8Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed9Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(revFeed10Dial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[3].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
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
            levelGauge.update(processorRef.getInputDbLoad(), processorRef.getOutputDbLoad());
            spectrogramGauge.update(processorRef.getSpectrogram());
        }
    }

    void initWidgets()
    {
        addAndMakeVisible(typeDrop);
        typeDrop.addItemList(valueTreeState.getParameter("type")->getAllValueStrings(), 1);
        typeDropAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(valueTreeState, "type", typeDrop);
        typeDrop.setTooltip(
            juce::String::fromUTF8("Type (PITCHONLY, DOLPHINS, WIND, RAINFOREST, FOREST, RAIN, THUNDER, TANPURA, "
                                   "STREAM, OCEAN, BOWLS, CAFE, RPGFOREST, WHITEBURSTS)"));
        addAndMakeVisible(subsetDrop);
        subsetDrop.addItemList(valueTreeState.getParameter("subset")->getAllValueStrings(), 1);
        subsetDropAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            valueTreeState, "subset", subsetDrop);
        subsetDrop.setTooltip(juce::String::fromUTF8("Subset (#1, #2, #3, #4, #5, #6, #7, #8, #9, #10)"));
        addAndMakeVisible(soloDrop);
        soloDrop.addItemList(valueTreeState.getParameter("solo")->getAllValueStrings(), 1);
        soloDropAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(valueTreeState, "solo", soloDrop);
        soloDrop.setTooltip(juce::String::fromUTF8(
            "Solo (None, Track 1, Track 2, Track 3, Track 4, Track 5, Track 6, Track 7, Track 8, Track 9, Track 10)"));
        addAndMakeVisible(volDial);
        volDial.reset(valueTreeState, "vol");
        volDial.setLabelText(juce::String::fromUTF8("Vol"));
        volDial.setTooltip(juce::String::fromUTF8("Vol (-100 to 12 dB)"));
        addAndMakeVisible(reverbLevelWetDial);
        reverbLevelWetDial.reset(valueTreeState, "reverbLevelWet");
        reverbLevelWetDial.setLabelText(juce::String::fromUTF8("Reverb Wet"));
        reverbLevelWetDial.setTooltip(juce::String::fromUTF8("Reverb Wet (-120 to 0 dB)"));
        addAndMakeVisible(reverbDecayDial);
        reverbDecayDial.reset(valueTreeState, "reverbDecay");
        reverbDecayDial.setLabelText(juce::String::fromUTF8("Rev Decay"));
        reverbDecayDial.setTooltip(juce::String::fromUTF8("Rev Decay (100 to 100000 ms)"));
        addAndMakeVisible(reverbShimmerDial);
        reverbShimmerDial.reset(valueTreeState, "reverbShimmer");
        reverbShimmerDial.setLabelText(juce::String::fromUTF8("Rev Shimmer"));
        reverbShimmerDial.setTooltip(juce::String::fromUTF8("Rev Shimmer (0 to 100 %)"));
        addAndMakeVisible(vol1Dial);
        vol1Dial.reset(valueTreeState, "vol1");
        vol1Dial.setLabelText(juce::String::fromUTF8("Vol 1"));
        vol1Dial.setTooltip(juce::String::fromUTF8("Vol 1 (-100 to 0 dB)"));
        addAndMakeVisible(vol2Dial);
        vol2Dial.reset(valueTreeState, "vol2");
        vol2Dial.setLabelText(juce::String::fromUTF8("Vol 2"));
        vol2Dial.setTooltip(juce::String::fromUTF8("Vol 2 (-100 to 0 dB)"));
        addAndMakeVisible(vol3Dial);
        vol3Dial.reset(valueTreeState, "vol3");
        vol3Dial.setLabelText(juce::String::fromUTF8("Vol 3"));
        vol3Dial.setTooltip(juce::String::fromUTF8("Vol 3 (-100 to 0 dB)"));
        addAndMakeVisible(vol4Dial);
        vol4Dial.reset(valueTreeState, "vol4");
        vol4Dial.setLabelText(juce::String::fromUTF8("Vol 4"));
        vol4Dial.setTooltip(juce::String::fromUTF8("Vol 4 (-100 to 0 dB)"));
        addAndMakeVisible(vol5Dial);
        vol5Dial.reset(valueTreeState, "vol5");
        vol5Dial.setLabelText(juce::String::fromUTF8("Vol 5"));
        vol5Dial.setTooltip(juce::String::fromUTF8("Vol 5 (-100 to 0 dB)"));
        addAndMakeVisible(vol6Dial);
        vol6Dial.reset(valueTreeState, "vol6");
        vol6Dial.setLabelText(juce::String::fromUTF8("Vol 6"));
        vol6Dial.setTooltip(juce::String::fromUTF8("Vol 6 (-100 to 0 dB)"));
        addAndMakeVisible(vol7Dial);
        vol7Dial.reset(valueTreeState, "vol7");
        vol7Dial.setLabelText(juce::String::fromUTF8("Vol 7"));
        vol7Dial.setTooltip(juce::String::fromUTF8("Vol 7 (-100 to 0 dB)"));
        addAndMakeVisible(vol8Dial);
        vol8Dial.reset(valueTreeState, "vol8");
        vol8Dial.setLabelText(juce::String::fromUTF8("Vol 8"));
        vol8Dial.setTooltip(juce::String::fromUTF8("Vol 8 (-100 to 0 dB)"));
        addAndMakeVisible(vol9Dial);
        vol9Dial.reset(valueTreeState, "vol9");
        vol9Dial.setLabelText(juce::String::fromUTF8("Vol 9"));
        vol9Dial.setTooltip(juce::String::fromUTF8("Vol 9 (-100 to 0 dB)"));
        addAndMakeVisible(vol10Dial);
        vol10Dial.reset(valueTreeState, "vol10");
        vol10Dial.setLabelText(juce::String::fromUTF8("Vol 10"));
        vol10Dial.setTooltip(juce::String::fromUTF8("Vol 10 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed1Dial);
        revFeed1Dial.reset(valueTreeState, "revFeed1");
        revFeed1Dial.setLabelText(juce::String::fromUTF8("Rev 1"));
        revFeed1Dial.setTooltip(juce::String::fromUTF8("Rev 1 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed2Dial);
        revFeed2Dial.reset(valueTreeState, "revFeed2");
        revFeed2Dial.setLabelText(juce::String::fromUTF8("Rev 2"));
        revFeed2Dial.setTooltip(juce::String::fromUTF8("Rev 2 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed3Dial);
        revFeed3Dial.reset(valueTreeState, "revFeed3");
        revFeed3Dial.setLabelText(juce::String::fromUTF8("Rev 3"));
        revFeed3Dial.setTooltip(juce::String::fromUTF8("Rev 3 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed4Dial);
        revFeed4Dial.reset(valueTreeState, "revFeed4");
        revFeed4Dial.setLabelText(juce::String::fromUTF8("Rev 4"));
        revFeed4Dial.setTooltip(juce::String::fromUTF8("Rev 4 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed5Dial);
        revFeed5Dial.reset(valueTreeState, "revFeed5");
        revFeed5Dial.setLabelText(juce::String::fromUTF8("Rev 5"));
        revFeed5Dial.setTooltip(juce::String::fromUTF8("Rev 5 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed6Dial);
        revFeed6Dial.reset(valueTreeState, "revFeed6");
        revFeed6Dial.setLabelText(juce::String::fromUTF8("Rev 6"));
        revFeed6Dial.setTooltip(juce::String::fromUTF8("Rev 6 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed7Dial);
        revFeed7Dial.reset(valueTreeState, "revFeed7");
        revFeed7Dial.setLabelText(juce::String::fromUTF8("Rev 7"));
        revFeed7Dial.setTooltip(juce::String::fromUTF8("Rev 7 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed8Dial);
        revFeed8Dial.reset(valueTreeState, "revFeed8");
        revFeed8Dial.setLabelText(juce::String::fromUTF8("Rev 8"));
        revFeed8Dial.setTooltip(juce::String::fromUTF8("Rev 8 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed9Dial);
        revFeed9Dial.reset(valueTreeState, "revFeed9");
        revFeed9Dial.setLabelText(juce::String::fromUTF8("Rev 9"));
        revFeed9Dial.setTooltip(juce::String::fromUTF8("Rev 9 (-100 to 0 dB)"));
        addAndMakeVisible(revFeed10Dial);
        revFeed10Dial.reset(valueTreeState, "revFeed10");
        revFeed10Dial.setLabelText(juce::String::fromUTF8("Rev 10"));
        revFeed10Dial.setTooltip(juce::String::fromUTF8("Rev 10 (-100 to 0 dB)"));
        addAndMakeVisible(pitch1Dial);
        pitch1Dial.reset(valueTreeState, "pitch1");
        pitch1Dial.setLabelText(juce::String::fromUTF8("Pch 1"));
        pitch1Dial.setTooltip(juce::String::fromUTF8("Pch 1 (-48 to 48)"));
        addAndMakeVisible(pitch2Dial);
        pitch2Dial.reset(valueTreeState, "pitch2");
        pitch2Dial.setLabelText(juce::String::fromUTF8("Pch 2"));
        pitch2Dial.setTooltip(juce::String::fromUTF8("Pch 2 (-48 to 48)"));
        addAndMakeVisible(pitch3Dial);
        pitch3Dial.reset(valueTreeState, "pitch3");
        pitch3Dial.setLabelText(juce::String::fromUTF8("Pch 3"));
        pitch3Dial.setTooltip(juce::String::fromUTF8("Pch 3 (-48 to 48)"));
        addAndMakeVisible(pitch4Dial);
        pitch4Dial.reset(valueTreeState, "pitch4");
        pitch4Dial.setLabelText(juce::String::fromUTF8("Pch 4"));
        pitch4Dial.setTooltip(juce::String::fromUTF8("Pch 4 (-48 to 48)"));
        addAndMakeVisible(pitch5Dial);
        pitch5Dial.reset(valueTreeState, "pitch5");
        pitch5Dial.setLabelText(juce::String::fromUTF8("Pch 5"));
        pitch5Dial.setTooltip(juce::String::fromUTF8("Pch 5 (-48 to 48)"));
        addAndMakeVisible(pitch6Dial);
        pitch6Dial.reset(valueTreeState, "pitch6");
        pitch6Dial.setLabelText(juce::String::fromUTF8("Pch 6"));
        pitch6Dial.setTooltip(juce::String::fromUTF8("Pch 6 (-48 to 48)"));
        addAndMakeVisible(pitch7Dial);
        pitch7Dial.reset(valueTreeState, "pitch7");
        pitch7Dial.setLabelText(juce::String::fromUTF8("Pch 7"));
        pitch7Dial.setTooltip(juce::String::fromUTF8("Pch 7 (-48 to 48)"));
        addAndMakeVisible(pitch8Dial);
        pitch8Dial.reset(valueTreeState, "pitch8");
        pitch8Dial.setLabelText(juce::String::fromUTF8("Pch 8"));
        pitch8Dial.setTooltip(juce::String::fromUTF8("Pch 8 (-48 to 48)"));
        addAndMakeVisible(pitch9Dial);
        pitch9Dial.reset(valueTreeState, "pitch9");
        pitch9Dial.setLabelText(juce::String::fromUTF8("Pch 9"));
        pitch9Dial.setTooltip(juce::String::fromUTF8("Pch 9 (-48 to 48)"));
        addAndMakeVisible(pitch10Dial);
        pitch10Dial.reset(valueTreeState, "pitch10");
        pitch10Dial.setLabelText(juce::String::fromUTF8("Pch 10"));
        pitch10Dial.setTooltip(juce::String::fromUTF8("Pch 10 (-48 to 48)"));
        addAndMakeVisible(cpuGauge);
        cpuGauge.setLabelText(juce::String::fromUTF8("CPU"));
        cpuGauge.setTooltip(juce::String::fromUTF8("CPU (0 to 100 %)"));
        addAndMakeVisible(levelGauge);
        levelGauge.setLabelText(juce::String::fromUTF8("Level"));
        levelGauge.setTooltip(juce::String::fromUTF8("Level (0 to 100 %)"));
        addAndMakeVisible(spectrogramGauge);
        spectrogramGauge.setLabelText(juce::String::fromUTF8("Spectrogram"));
        spectrogramGauge.setTooltip(juce::String::fromUTF8("Spectrogram"));

        addAndMakeVisible(m_pagePerformanceButton);
        addAndMakeVisible(m_pageSettingsButton);
        m_pagePerformanceButton.onClick = [this] { switchPage(Page::Performance); };
        m_pageSettingsButton.onClick = [this] { switchPage(Page::Settings); };
        switchPage(Page::Performance);
    }

    enum class Page
    {
        Performance,
        Settings
    };

    void switchPage(Page page)
    {
        m_currentPage = page;
        m_pagePerformanceButton.setToggleState(page == Page::Performance, juce::dontSendNotification);
        m_pageSettingsButton.setToggleState(page == Page::Settings, juce::dontSendNotification);
        if (page == Page::Performance)
        {
            typeDrop.setVisible(false);
            subsetDrop.setVisible(false);
            soloDrop.setVisible(false);
            volDial.setVisible(false);
            reverbLevelWetDial.setVisible(false);
            reverbDecayDial.setVisible(false);
            reverbShimmerDial.setVisible(false);
            vol1Dial.setVisible(false);
            vol2Dial.setVisible(false);
            vol3Dial.setVisible(false);
            vol4Dial.setVisible(false);
            vol5Dial.setVisible(false);
            vol6Dial.setVisible(false);
            vol7Dial.setVisible(false);
            vol8Dial.setVisible(false);
            vol9Dial.setVisible(false);
            vol10Dial.setVisible(false);
            revFeed1Dial.setVisible(false);
            revFeed2Dial.setVisible(false);
            revFeed3Dial.setVisible(false);
            revFeed4Dial.setVisible(false);
            revFeed5Dial.setVisible(false);
            revFeed6Dial.setVisible(false);
            revFeed7Dial.setVisible(false);
            revFeed8Dial.setVisible(false);
            revFeed9Dial.setVisible(false);
            revFeed10Dial.setVisible(false);
            pitch1Dial.setVisible(false);
            pitch2Dial.setVisible(false);
            pitch3Dial.setVisible(false);
            pitch4Dial.setVisible(false);
            pitch5Dial.setVisible(false);
            pitch6Dial.setVisible(false);
            pitch7Dial.setVisible(false);
            pitch8Dial.setVisible(false);
            pitch9Dial.setVisible(false);
            pitch10Dial.setVisible(false);
            cpuGauge.setVisible(false);
            levelGauge.setVisible(true);
            spectrogramGauge.setVisible(false);
        }
        else
        {
            typeDrop.setVisible(true);
            subsetDrop.setVisible(true);
            soloDrop.setVisible(true);
            volDial.setVisible(true);
            reverbLevelWetDial.setVisible(true);
            reverbDecayDial.setVisible(true);
            reverbShimmerDial.setVisible(true);
            vol1Dial.setVisible(true);
            vol2Dial.setVisible(true);
            vol3Dial.setVisible(true);
            vol4Dial.setVisible(true);
            vol5Dial.setVisible(true);
            vol6Dial.setVisible(true);
            vol7Dial.setVisible(true);
            vol8Dial.setVisible(true);
            vol9Dial.setVisible(true);
            vol10Dial.setVisible(true);
            revFeed1Dial.setVisible(true);
            revFeed2Dial.setVisible(true);
            revFeed3Dial.setVisible(true);
            revFeed4Dial.setVisible(true);
            revFeed5Dial.setVisible(true);
            revFeed6Dial.setVisible(true);
            revFeed7Dial.setVisible(true);
            revFeed8Dial.setVisible(true);
            revFeed9Dial.setVisible(true);
            revFeed10Dial.setVisible(true);
            pitch1Dial.setVisible(true);
            pitch2Dial.setVisible(true);
            pitch3Dial.setVisible(true);
            pitch4Dial.setVisible(true);
            pitch5Dial.setVisible(true);
            pitch6Dial.setVisible(true);
            pitch7Dial.setVisible(true);
            pitch8Dial.setVisible(true);
            pitch9Dial.setVisible(true);
            pitch10Dial.setVisible(true);
            cpuGauge.setVisible(true);
            levelGauge.setVisible(true);
            spectrogramGauge.setVisible(true);
        }
        resized();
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
            "Just an explorer for MPE reso synth.\n\nPart of the AbacDsp project - core DSP library is MIT "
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
        levelGauge.updateColors();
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
    Page m_currentPage{Page::Performance};
    juce::TextButton m_pagePerformanceButton{"Performance"};
    juce::TextButton m_pageSettingsButton{"Settings"};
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


    juce::ComboBox typeDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeDropAttachment;
    juce::ComboBox subsetDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> subsetDropAttachment;
    juce::ComboBox soloDrop{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soloDropAttachment;
    CustomRotaryDial volDial{this};
    CustomRotaryDial reverbLevelWetDial{this};
    CustomRotaryDial reverbDecayDial{this};
    CustomRotaryDial reverbShimmerDial{this};
    CustomRotaryDial vol1Dial{this};
    CustomRotaryDial vol2Dial{this};
    CustomRotaryDial vol3Dial{this};
    CustomRotaryDial vol4Dial{this};
    CustomRotaryDial vol5Dial{this};
    CustomRotaryDial vol6Dial{this};
    CustomRotaryDial vol7Dial{this};
    CustomRotaryDial vol8Dial{this};
    CustomRotaryDial vol9Dial{this};
    CustomRotaryDial vol10Dial{this};
    CustomRotaryDial revFeed1Dial{this};
    CustomRotaryDial revFeed2Dial{this};
    CustomRotaryDial revFeed3Dial{this};
    CustomRotaryDial revFeed4Dial{this};
    CustomRotaryDial revFeed5Dial{this};
    CustomRotaryDial revFeed6Dial{this};
    CustomRotaryDial revFeed7Dial{this};
    CustomRotaryDial revFeed8Dial{this};
    CustomRotaryDial revFeed9Dial{this};
    CustomRotaryDial revFeed10Dial{this};
    CustomRotaryDial pitch1Dial{this};
    CustomRotaryDial pitch2Dial{this};
    CustomRotaryDial pitch3Dial{this};
    CustomRotaryDial pitch4Dial{this};
    CustomRotaryDial pitch5Dial{this};
    CustomRotaryDial pitch6Dial{this};
    CustomRotaryDial pitch7Dial{this};
    CustomRotaryDial pitch8Dial{this};
    CustomRotaryDial pitch9Dial{this};
    CustomRotaryDial pitch10Dial{this};
    CpuGauge cpuGauge{};
    Gauge levelGauge{};
    SpectrogramDisplay spectrogramGauge{AppSettings::loadTheme()};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioPluginAudioProcessorEditor)
};
