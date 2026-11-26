#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "BirdTestSink.h"
#include "impl/BirdScriptEngine.h"

namespace
{
constexpr float kFs{48000.f};
constexpr size_t kBlock{480};

enum class Leaf
{
    Caw,
    Chip,
    Hiss,
    Clatter,
    Clap
};

struct Expected
{
    double start;
    double pitch;
    double effort;
    double gain;
    Leaf leaf;
};

// The events of the same score expanded by the Python reference (compose._expand, timeline seed 0).
constexpr auto kPythonExpansion = std::to_array<Expected>({
    {0.0, 1.0, 1.0, 1.0, Leaf::Caw},
    {0.5710961816147636, 1.0, 1.0, 1.0, Leaf::Caw},
    {0.7995346542606689, 0.9885140203528962, 1.0, 1.0, Leaf::Caw},
    {1.6310506946917647, 0.9771599684342459, 1.0, 1.0, Leaf::Caw},
    {2.4958273767401042, 0.9659363289248456, 1.0, 1.0, Leaf::Caw},
    {4.28526207913303, 1.0, 1.0, 0.7079457843841379, Leaf::Caw},
    {4.475627473004618, 1.0, 1.0, 0.7079457843841379, Leaf::Clatter},
    {4.8373217213606345, 1.0, 1.0, 0.7079457843841379, Leaf::Hiss},
    {5.4084179029753985, 1.0, 1.0, 1.0, Leaf::Chip},
    {5.698783296846986, 1.0, 0.9, 1.0, Leaf::Chip},
    {5.989148690718573, 1.0, 0.81, 1.0, Leaf::Chip},
    {6.184331387654367, 1.0, 1.0, 1.0, Leaf::Clap},
});
constexpr double kPythonEnd{6.222404466428684};

constexpr std::string_view kReferenceScore = R"(import "birdtalk"
DefineBird{ mass_kg = 0.5, units = { time = "relative", pitch = "relative" } }
DefineSyllable("caw", { duration = 0.24 })
DefineSyllable("chip", { duration = 0.1, time_unit = "s" })
DefineNoise("hiss", { kind = "hiss", duration = 0.3 })
DefineBeak("clatter", { kind = "clatter", count = 5, rate_hz = 10, jitter = 0 })
DefineBeak("clap", { kind = "clap" })

local song = Sequence{
    Repeat{ count = 4, interval = 0.42, accelerando = 1.04, pitch_step_semitones = -0.2, Syllable("caw") },
    Silence(0.5),
    Group{ gap = 0.2, gain_db = -3, Syllable("caw"), NoiseItem("hiss", { gap = 0.05 }),
           BeakItem("clatter", { at = 0.1 }) },
    Repeat{ count = 3, spacing = 0.1, effort_step = 0.9, Syllable("chip") },
    BeakItem("clap", { gap = 0.05 }),
    Syllable("caw", { at = 0.3 }),
}

function OnStart()
    Play(song, { on_done = function(finish) Sing("chip", { time = finish, gain = 0.5 }) end })
end

function OnStop()
    StopPatterns()
end
)";

constexpr std::string_view kBoutScore = R"(import "birdtalk"
DefineBird{ mass_kg = 0.5 }
DefineSyllable("chip", { duration = 0.1, time_unit = "s" })

function OnStart()
    Play(Bouts{ body = "chip", count = { 3, 5 }, interval = { 0.2, 0.3 }, time_unit = "s",
                pause_s = { 2, 4 }, drift_semitones = 1 })
end

function OnStop()
    StopPatterns()
end
)";

class BirdTalkTest : public ::testing::Test
{
  protected:
    BirdTalkTest()
    {
        engine.attach(&sink);
        engine.setImportResolver(baseScriptImport);
    }

    void start(const std::string_view script)
    {
        ASSERT_TRUE(engine.load(script)) << engine.lastError();
        engine.notifyStart();
        ASSERT_FALSE(engine.hasError()) << engine.lastError();
    }

    void advance(const double seconds)
    {
        const auto blocks = static_cast<size_t>(seconds * kFs / static_cast<double>(kBlock));
        for (size_t i = 0; i < blocks; ++i)
        {
            sink.now += kBlock;
            engine.tickBlock(kBlock);
        }
    }

    [[nodiscard]] static double seconds(const BirdEvent& e)
    {
        return static_cast<double>(e.startSample) / kFs;
    }

    [[nodiscard]] Leaf leafOf(const BirdEvent& e) const
    {
        if (const auto* ref = std::get_if<SyllableRef>(&e.element))
        {
            return ref->index == 0 ? Leaf::Caw : Leaf::Chip;
        }
        if (std::holds_alternative<NoiseSpec>(e.element))
        {
            return Leaf::Hiss;
        }
        return std::get<BeakSpec>(e.element).kind == BeakKind::Clatter ? Leaf::Clatter : Leaf::Clap;
    }

    RecordingSink sink{};
    BirdScriptEngine engine{kFs};
};
}

TEST_F(BirdTalkTest, TimelineMatchesThePythonExpansion)
{
    start(kReferenceScore);
    advance(7.0);
    ASSERT_EQ(sink.events.size(), kPythonExpansion.size() + 1);
    for (size_t i = 0; i < kPythonExpansion.size(); ++i)
    {
        const auto& want = kPythonExpansion[i];
        const BirdEvent& got = sink.events[i];
        EXPECT_NEAR(seconds(got), want.start, 1.0 / kFs) << i;
        EXPECT_NEAR(got.modifiers.pitchMult, want.pitch, 1e-5) << i;
        EXPECT_NEAR(got.modifiers.effortMult, want.effort, 1e-5) << i;
        EXPECT_NEAR(got.modifiers.gain, want.gain, 1e-5) << i;
        EXPECT_EQ(leafOf(got), want.leaf) << i;
    }
    EXPECT_NEAR(seconds(sink.events.back()), kPythonEnd, 1.0 / kFs);
    EXPECT_FLOAT_EQ(sink.events.back().modifiers.gain, 0.5f);
}

TEST_F(BirdTalkTest, EventsArrivePushedAheadButNotTooEarly)
{
    start(kReferenceScore);
    EXPECT_EQ(sink.events.size(), 1u);
    advance(1.0);
    EXPECT_EQ(sink.events.size(), 3u);
    EXPECT_TRUE(std::ranges::all_of(sink.events, [&](const BirdEvent& e) { return seconds(e) <= 1.0 + 0.3; }));
}

TEST_F(BirdTalkTest, UndefinedElementsReportAnError)
{
    ASSERT_TRUE(engine.load(R"(import "birdtalk"
        function OnStart() Play(Sequence{ Syllable("nope") }) end)"))
        << engine.lastError();
    engine.notifyStart();
    EXPECT_THAT(engine.lastError(), ::testing::HasSubstr("'nope' is not defined"));
}

TEST_F(BirdTalkTest, BoutsStayInsideTheirRanges)
{
    start(kBoutScore);
    advance(120.0);
    std::vector<std::vector<const BirdEvent*>> bouts;
    for (const auto& e : sink.events)
    {
        if (bouts.empty() || seconds(e) - seconds(*bouts.back().back()) > 1.0)
        {
            bouts.emplace_back();
        }
        bouts.back().push_back(&e);
    }
    ASSERT_GE(bouts.size(), 20u);
    std::vector<size_t> counts;
    std::vector<double> offsets;
    for (size_t b = 0; b < bouts.size(); ++b)
    {
        const auto& calls = bouts[b];
        counts.push_back(calls.size());
        if (b + 1 < bouts.size())
        {
            EXPECT_GE(calls.size(), 3u) << b;
            const double pause{seconds(*bouts[b + 1].front()) - seconds(*calls.back()) - 0.1};
            EXPECT_GE(pause, 2.0 - 2.0 / kFs) << b;
            EXPECT_LE(pause, 4.0 + 2.0 / kFs) << b;
        }
        EXPECT_LE(calls.size(), 5u) << b;
        const double offset{12.0 * std::log2(calls.front()->modifiers.pitchMult)};
        EXPECT_LE(std::abs(offset), 1.0 + 1e-4) << b;
        offsets.push_back(offset);
        for (size_t i = 1; i < calls.size(); ++i)
        {
            const double interval{seconds(*calls[i]) - seconds(*calls[i - 1])};
            EXPECT_GE(interval, 0.2 - 1.0 / kFs) << b;
            EXPECT_LE(interval, 0.3 + 1.0 / kFs) << b;
            EXPECT_FLOAT_EQ(calls[i]->modifiers.pitchMult, calls.front()->modifiers.pitchMult) << b;
        }
    }
    EXPECT_NE(std::ranges::min(counts), std::ranges::max(counts));
    EXPECT_NE(std::ranges::min(offsets), std::ranges::max(offsets));
}

TEST_F(BirdTalkTest, StopPatternsEndsTheBouts)
{
    start(kBoutScore);
    advance(10.0);
    engine.notifyStop();
    const size_t sung{sink.events.size()};
    advance(30.0);
    EXPECT_EQ(sink.events.size(), sung);
}
