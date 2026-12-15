#pragma once
/*
 * AUTO GENERATED,
 * NOT A GOOD IDEA TO CHANGE STUFF HERE
 * Keep the file readonly
 */

#include <map>

#include "TapedelayProcessor.h"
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

            std::vector<juce::Rectangle<int>> areas(6);
            const auto colWidth = area.getWidth() / 13;
            const auto rowHeight = area.getHeight() / 6;
            areas[0] = area.removeFromLeft(colWidth * 1).reduced(Constants::Margins::small);
            areas[1] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[2] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[3] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[4] = area.removeFromTop(rowHeight * 1).reduced(Constants::Margins::small);
            areas[5] = area.reduced(Constants::Margins::small);

            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::column;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(feedGainDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(levelGauge).withHeight(500).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(cpuGauge).withHeight(200).withMargin(knobMarginSmall));
                box.performLayout(areas[0].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(tapeSpeedDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(wowDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(saturationDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[1].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(hysteresisDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(noiseFloorDial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(noiseDistributionDial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[2].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(delayTime1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayLevel1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedback1Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayTime2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayLevel2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedback2Dial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[3].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(delayTime3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayLevel3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedback3Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayTime4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(delayLevel4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(feedback4Dial).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[4].toFloat());
            }
            {
                juce::FlexBox box;
                box.flexWrap = juce::FlexBox::Wrap::noWrap;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.justifyContent = juce::FlexBox::JustifyContent::spaceAround;
                box.items.add(juce::FlexItem(spectrogramGauge).withFlex(1).withMargin(knobMarginSmall));
                box.items.add(juce::FlexItem(signalGauge).withFlex(1).withMargin(knobMarginSmall));
                box.performLayout(areas[5].toFloat());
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
            signalGauge.update(processorRef.getWaveDataToShow());
        }
    }

    void initWidgets()
    {
        addAndMakeVisible(feedGainDial);
        feedGainDial.reset(valueTreeState, "feedGain");
        feedGainDial.setLabelText(juce::String::fromUTF8("Feed"));
        feedGainDial.setTooltip(juce::String::fromUTF8("Feed (-60 to 12 dB)"));
        addAndMakeVisible(tapeSpeedDial);
        tapeSpeedDial.reset(valueTreeState, "tapeSpeed");
        tapeSpeedDial.setLabelText(juce::String::fromUTF8("Tape speed"));
        tapeSpeedDial.setTooltip(juce::String::fromUTF8("Tape speed (0.5 to 60.0 IPS)"));
        addAndMakeVisible(wowDial);
        wowDial.reset(valueTreeState, "wow");
        wowDial.setLabelText(juce::String::fromUTF8("WOW"));
        wowDial.setTooltip(juce::String::fromUTF8("WOW (0 to 1)"));
        addAndMakeVisible(hysteresisDial);
        hysteresisDial.reset(valueTreeState, "hysteresis");
        hysteresisDial.setLabelText(juce::String::fromUTF8("Hysteresis"));
        hysteresisDial.setTooltip(juce::String::fromUTF8("Hysteresis (0 to 1)"));
        addAndMakeVisible(saturationDial);
        saturationDial.reset(valueTreeState, "saturation");
        saturationDial.setLabelText(juce::String::fromUTF8("Saturation"));
        saturationDial.setTooltip(juce::String::fromUTF8("Saturation (0 to 1)"));
        addAndMakeVisible(noiseFloorDial);
        noiseFloorDial.reset(valueTreeState, "noiseFloor");
        noiseFloorDial.setLabelText(juce::String::fromUTF8("Noise floor"));
        noiseFloorDial.setTooltip(juce::String::fromUTF8("Noise floor (0 to 1)"));
        addAndMakeVisible(noiseDistributionDial);
        noiseDistributionDial.reset(valueTreeState, "noiseDistribution");
        noiseDistributionDial.setLabelText(juce::String::fromUTF8("Noise distribution"));
        noiseDistributionDial.setTooltip(juce::String::fromUTF8("Noise distribution (0 to 1)"));
        addAndMakeVisible(delayTime1Dial);
        delayTime1Dial.reset(valueTreeState, "delayTime1");
        delayTime1Dial.setLabelText(juce::String::fromUTF8("Delay time 1"));
        delayTime1Dial.setTooltip(juce::String::fromUTF8("Delay time 1 (0 to 1000 ms)"));
        addAndMakeVisible(delayTime2Dial);
        delayTime2Dial.reset(valueTreeState, "delayTime2");
        delayTime2Dial.setLabelText(juce::String::fromUTF8("Delay time 2"));
        delayTime2Dial.setTooltip(juce::String::fromUTF8("Delay time 2 (0 to 1000 ms)"));
        addAndMakeVisible(delayTime3Dial);
        delayTime3Dial.reset(valueTreeState, "delayTime3");
        delayTime3Dial.setLabelText(juce::String::fromUTF8("Delay time 3"));
        delayTime3Dial.setTooltip(juce::String::fromUTF8("Delay time 3 (0 to 1000 ms)"));
        addAndMakeVisible(delayTime4Dial);
        delayTime4Dial.reset(valueTreeState, "delayTime4");
        delayTime4Dial.setLabelText(juce::String::fromUTF8("Tape time 4"));
        delayTime4Dial.setTooltip(juce::String::fromUTF8("Tape time 4 (1000 to 10000 ms)"));
        addAndMakeVisible(delayLevel1Dial);
        delayLevel1Dial.reset(valueTreeState, "delayLevel1");
        delayLevel1Dial.setLabelText(juce::String::fromUTF8("Delay level 1"));
        delayLevel1Dial.setTooltip(juce::String::fromUTF8("Delay level 1 (-72 to 12 dB)"));
        addAndMakeVisible(delayLevel2Dial);
        delayLevel2Dial.reset(valueTreeState, "delayLevel2");
        delayLevel2Dial.setLabelText(juce::String::fromUTF8("Delay level 2"));
        delayLevel2Dial.setTooltip(juce::String::fromUTF8("Delay level 2 (-72 to 12 dB)"));
        addAndMakeVisible(delayLevel3Dial);
        delayLevel3Dial.reset(valueTreeState, "delayLevel3");
        delayLevel3Dial.setLabelText(juce::String::fromUTF8("Delay level 3"));
        delayLevel3Dial.setTooltip(juce::String::fromUTF8("Delay level 3 (-72 to 12 dB)"));
        addAndMakeVisible(delayLevel4Dial);
        delayLevel4Dial.reset(valueTreeState, "delayLevel4");
        delayLevel4Dial.setLabelText(juce::String::fromUTF8("Delay level 4"));
        delayLevel4Dial.setTooltip(juce::String::fromUTF8("Delay level 4 (-72 to 12 dB)"));
        addAndMakeVisible(feedback1Dial);
        feedback1Dial.reset(valueTreeState, "feedback1");
        feedback1Dial.setLabelText(juce::String::fromUTF8("Feedback 1"));
        feedback1Dial.setTooltip(juce::String::fromUTF8("Feedback 1 (0 to 1)"));
        addAndMakeVisible(feedback2Dial);
        feedback2Dial.reset(valueTreeState, "feedback2");
        feedback2Dial.setLabelText(juce::String::fromUTF8("Feedback 2"));
        feedback2Dial.setTooltip(juce::String::fromUTF8("Feedback 2 (0 to 1)"));
        addAndMakeVisible(feedback3Dial);
        feedback3Dial.reset(valueTreeState, "feedback3");
        feedback3Dial.setLabelText(juce::String::fromUTF8("Feedback 3"));
        feedback3Dial.setTooltip(juce::String::fromUTF8("Feedback 3 (0 to 1)"));
        addAndMakeVisible(feedback4Dial);
        feedback4Dial.reset(valueTreeState, "feedback4");
        feedback4Dial.setLabelText(juce::String::fromUTF8("Feedback 4"));
        feedback4Dial.setTooltip(juce::String::fromUTF8("Feedback 4 (0 to 1)"));
        addAndMakeVisible(cpuGauge);
        cpuGauge.setLabelText(juce::String::fromUTF8("CPU"));
        cpuGauge.setTooltip(juce::String::fromUTF8("CPU"));
        addAndMakeVisible(levelGauge);
        levelGauge.setLabelText(juce::String::fromUTF8("Level"));
        levelGauge.setTooltip(juce::String::fromUTF8("Level (0 to 100 %)"));
        addAndMakeVisible(spectrogramGauge);
        spectrogramGauge.setLabelText(juce::String::fromUTF8("Spectrogram"));
        spectrogramGauge.setTooltip(juce::String::fromUTF8("Spectrogram"));
        addAndMakeVisible(signalGauge);
        signalGauge.setLabelText(juce::String::fromUTF8("Signal"));
        signalGauge.setTooltip(juce::String::fromUTF8("Signal"));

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
            feedGainDial.setVisible(false);
            tapeSpeedDial.setVisible(false);
            wowDial.setVisible(false);
            hysteresisDial.setVisible(false);
            saturationDial.setVisible(false);
            noiseFloorDial.setVisible(false);
            noiseDistributionDial.setVisible(false);
            delayTime1Dial.setVisible(false);
            delayTime2Dial.setVisible(false);
            delayTime3Dial.setVisible(false);
            delayTime4Dial.setVisible(false);
            delayLevel1Dial.setVisible(false);
            delayLevel2Dial.setVisible(false);
            delayLevel3Dial.setVisible(false);
            delayLevel4Dial.setVisible(false);
            feedback1Dial.setVisible(false);
            feedback2Dial.setVisible(false);
            feedback3Dial.setVisible(false);
            feedback4Dial.setVisible(false);
            cpuGauge.setVisible(false);
            levelGauge.setVisible(true);
            spectrogramGauge.setVisible(false);
            signalGauge.setVisible(false);
        }
        else
        {
            feedGainDial.setVisible(true);
            tapeSpeedDial.setVisible(true);
            wowDial.setVisible(true);
            hysteresisDial.setVisible(true);
            saturationDial.setVisible(true);
            noiseFloorDial.setVisible(true);
            noiseDistributionDial.setVisible(true);
            delayTime1Dial.setVisible(true);
            delayTime2Dial.setVisible(true);
            delayTime3Dial.setVisible(true);
            delayTime4Dial.setVisible(true);
            delayLevel1Dial.setVisible(true);
            delayLevel2Dial.setVisible(true);
            delayLevel3Dial.setVisible(true);
            delayLevel4Dial.setVisible(true);
            feedback1Dial.setVisible(true);
            feedback2Dial.setVisible(true);
            feedback3Dial.setVisible(true);
            feedback4Dial.setVisible(true);
            cpuGauge.setVisible(true);
            levelGauge.setVisible(true);
            spectrogramGauge.setVisible(true);
            signalGauge.setVisible(true);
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
            "Tape delay\n\nPart of the AbacDsp project - core DSP library is MIT licensed.\n\nBuilt with JUCE, "
            "licensed under AGPLv3 (or a commercial JUCE licence).\n\nFull third-party license details: "
            "THIRD-PARTY-LICENSES.md in the AbacDsp repository.";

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
        signalGauge.updateColors();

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


    CustomRotaryDial feedGainDial{this};
    CustomRotaryDial tapeSpeedDial{this};
    CustomRotaryDial wowDial{this};
    CustomRotaryDial hysteresisDial{this};
    CustomRotaryDial saturationDial{this};
    CustomRotaryDial noiseFloorDial{this};
    CustomRotaryDial noiseDistributionDial{this};
    CustomRotaryDial delayTime1Dial{this};
    CustomRotaryDial delayTime2Dial{this};
    CustomRotaryDial delayTime3Dial{this};
    CustomRotaryDial delayTime4Dial{this};
    CustomRotaryDial delayLevel1Dial{this};
    CustomRotaryDial delayLevel2Dial{this};
    CustomRotaryDial delayLevel3Dial{this};
    CustomRotaryDial delayLevel4Dial{this};
    CustomRotaryDial feedback1Dial{this};
    CustomRotaryDial feedback2Dial{this};
    CustomRotaryDial feedback3Dial{this};
    CustomRotaryDial feedback4Dial{this};
    CpuGauge cpuGauge{};
    Gauge levelGauge{};
    SpectrogramDisplay spectrogramGauge{AppSettings::loadTheme()};
    WaveformGauge signalGauge{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioPluginAudioProcessorEditor)
};
