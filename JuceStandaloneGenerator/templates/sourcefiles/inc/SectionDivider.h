#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Thin vertical line between two sections of a row. Decorative only: it takes no mouse input and is
// hidden from screen readers.
class SectionDivider final : public juce::Component
{
  public:
    SectionDivider()
    {
        setInterceptsMouseClicks(false, false);
        setAccessible(false);
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const float inset = bounds.getHeight() * kEndInsetFraction;
        g.setColour(juce::Colour(GuiConstants::instance().colors.labelColour).withAlpha(kAlpha));
        g.fillRect(bounds.getCentreX() - 0.5f * kLineWidth, bounds.getY() + inset, kLineWidth,
                   bounds.getHeight() - 2.0f * inset);
    }

  private:
    static constexpr float kLineWidth{1.5f};
    static constexpr float kAlpha{0.35f};
    static constexpr float kEndInsetFraction{0.08f};
};
