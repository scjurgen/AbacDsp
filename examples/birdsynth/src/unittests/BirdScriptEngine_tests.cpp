#include <cmath>
#include <cstdint>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <string>
#include <variant>
#include <vector>

#include "BirdTestSink.h"
#include "impl/BirdScriptEngine.h"

namespace
{
constexpr float kFs{48000.f};
constexpr double kCrowTimeScale{1.9036539387158786};

constexpr std::string_view kCrowDefinitions = R"(
DefineBird{ mass_kg = 0.5 }
DefineSyllable("caw", { duration = 0.24 })
DefineSyllable("chip", { duration = 0.1, time_unit = "s" })
DefineNoise("hiss", { kind = "hiss", duration = 0.3 })
DefineBeak("clatter", { kind = "clatter", count = 6, rate_hz = 10, jitter = 0.3 })
)";

class BirdScriptEngineTest : public ::testing::Test
{
  protected:
    BirdScriptEngineTest()
    {
        engine.attach(&sink);
    }

    [[nodiscard]] bool load(const std::string_view onStart)
    {
        return engine.load(std::string{kCrowDefinitions} + "function OnStart()\n" + std::string{onStart} + "\nend\n");
    }

    void start(const std::string_view onStart)
    {
        ASSERT_TRUE(load(onStart)) << engine.lastError();
        engine.notifyStart();
    }

    [[nodiscard]] uint64_t samples(const double seconds) const
    {
        return static_cast<uint64_t>(std::llround(seconds * kFs));
    }

    RecordingSink sink{};
    BirdScriptEngine engine{kFs};
};
}

TEST_F(BirdScriptEngineTest, StubScriptLoadsAndDefinesItsBird)
{
    const BirdScriptEngine fresh{kFs};
    EXPECT_FALSE(fresh.hasError()) << fresh.lastError();
    EXPECT_EQ(fresh.program().syllableCount, 1u);
    ASSERT_EQ(fresh.program().names.size(), 1u);
    EXPECT_EQ(fresh.program().names[0].name, "whistle");
}

TEST_F(BirdScriptEngineTest, DefinitionsBuildTheProgram)
{
    ASSERT_TRUE(load(""));
    const BirdProgram& p{engine.program()};
    EXPECT_FLOAT_EQ(p.bird.spec.massKg, 0.5f);
    EXPECT_NEAR(p.prepared.params.timeScale, kCrowTimeScale, 1e-5);
    EXPECT_EQ(p.syllableCount, 2u);
    EXPECT_EQ(p.noiseCount, 1u);
    EXPECT_EQ(p.beakCount, 1u);
    EXPECT_EQ(p.names.size(), 4u);
    EXPECT_TRUE(engine.takeProgramChange());
    EXPECT_FALSE(engine.takeProgramChange());
}

TEST_F(BirdScriptEngineTest, DefinitionsOnlyAtLoadTime)
{
    start(R"(DefineSyllable("late", { duration = 0.1 }))");
    EXPECT_THAT(engine.lastError(), ::testing::HasSubstr("DefineSyllable: only at load time"));
}

TEST_F(BirdScriptEngineTest, SingingWhileLoadingFails)
{
    EXPECT_FALSE(engine.load(std::string{kCrowDefinitions} + "Sing(\"caw\")\n"));
    EXPECT_THAT(engine.lastError(), ::testing::HasSubstr("not while loading"));
}

TEST_F(BirdScriptEngineTest, ASchemaErrorFailsTheLoadAndKeepsTheProgram)
{
    ASSERT_TRUE(load(""));
    EXPECT_TRUE(engine.takeProgramChange());
    EXPECT_FALSE(engine.load("DefineSyllable(\"x\", { duration = 0.1, pitch = { from = 1, to = -1 } })"));
    EXPECT_THAT(engine.lastError(), ::testing::HasSubstr("x.pitch: values must be > 0"));
    EXPECT_FALSE(engine.takeProgramChange());
    EXPECT_EQ(engine.program().names.size(), 4u);
}

TEST_F(BirdScriptEngineTest, NamesAreUniqueAcrossKinds)
{
    EXPECT_FALSE(engine.load("DefineSyllable(\"a\", { duration = 0.1 })\nDefineNoise(\"a\", { kind = \"hiss\", "
                             "duration = 0.1 })"));
    EXPECT_THAT(engine.lastError(), ::testing::HasSubstr("DefineNoise: the name 'a' is empty or already defined"));
}

TEST_F(BirdScriptEngineTest, SingStartsAfterTheDelayAndReturnsTheLength)
{
    sink.now = 4800;
    start(R"(local length = Sing("caw", { delay = 10 })
             Sing("caw", { time = Now() + length }))");
    ASSERT_EQ(sink.events.size(), 2u);
    EXPECT_EQ(sink.events[0].startSample, 4800u + 480u);
    EXPECT_EQ(sink.events[1].startSample, 4800u + samples(0.24 * kCrowTimeScale));
    EXPECT_TRUE(std::holds_alternative<SyllableRef>(sink.events[0].element));
}

TEST_F(BirdScriptEngineTest, ModsBecomeTheModifiers)
{
    start(R"(Sing("chip", { pitch = 2, pitch_semitones = 12, effort = 0.5, duration = 1.5, gain = 2,
                            gain_db = 6.0206, seed = 77 }))");
    ASSERT_EQ(sink.events.size(), 1u);
    const BirdEvent& e{sink.events[0]};
    EXPECT_FLOAT_EQ(e.modifiers.pitchMult, 4.f);
    EXPECT_FLOAT_EQ(e.modifiers.effortMult, 0.5f);
    EXPECT_FLOAT_EQ(e.modifiers.durationMult, 1.5f);
    EXPECT_NEAR(e.modifiers.gain, 4.f, 1e-4f);
    EXPECT_EQ(e.seed, 77u);
    EXPECT_EQ(std::get<SyllableRef>(e.element).index, 1u);
}

TEST_F(BirdScriptEngineTest, UnknownNamesAndOtherKindsGiveNil)
{
    start(R"(if Sing("nope") == nil and Sing("hiss") == nil and Beak("caw") == nil then
                 Noise("hiss")
             end)");
    ASSERT_EQ(sink.events.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<NoiseSpec>(sink.events[0].element));
}

TEST_F(BirdScriptEngineTest, BeakLengthIsTheTrainOfThatSeed)
{
    start(R"(local length = Beak("clatter", { seed = 5 })
             Sing("caw", { time = Now() + length }))");
    ASSERT_EQ(sink.events.size(), 2u);
    const BirdProgram& p{engine.program()};
    BirdContext ctx{};
    ctx.bird = p.prepared.params;
    const double expected{beakTrainSeconds(p.beaks[0], ctx, {}, 5) + 0.02 * kCrowTimeScale};
    EXPECT_GT(expected, 0.4);
    EXPECT_EQ(sink.events[1].startSample, samples(expected));
    EXPECT_EQ(sink.events[0].seed, 5u);
}

TEST_F(BirdScriptEngineTest, LengthQueriesWithoutSinging)
{
    start(R"(Sing("caw", { time = Length("caw", { duration = 2 }) + Length("chip") + Length("hiss") }))");
    ASSERT_EQ(sink.events.size(), 1u);
    EXPECT_EQ(sink.events[0].startSample, samples(0.48 * kCrowTimeScale + 0.1 + 0.3 * kCrowTimeScale));
}

TEST_F(BirdScriptEngineTest, TimeQueries)
{
    ASSERT_TRUE(engine.load(R"(
        DefineBird{ mass_kg = 0.5 }
        DefineSyllable("scaled", { duration = 0.1 * BirdTimeScale() * BirdTimeFactor("s") })
        DefineSyllable("fixed", { duration = 0.1, time_unit = "s" })
        function OnStart()
            Sing("fixed", { time = ElementTimeFactor("fixed") + ElementTimeFactor("scaled") })
            Sing("fixed", { time = BirdBaseFrequency() / 1000 })
            Sing("fixed", { time = BirdTimeFactor() })
        end)"))
        << engine.lastError();
    EXPECT_NEAR(engine.program().syllables[0].duration, 0.1 * kCrowTimeScale, 1e-6);
    engine.notifyStart();
    ASSERT_EQ(sink.events.size(), 3u);
    EXPECT_EQ(sink.events[0].startSample, samples(1.0 + kCrowTimeScale));
    EXPECT_EQ(sink.events[2].startSample, samples(kCrowTimeScale));
    EXPECT_EQ(sink.events[1].startSample,
              samples(static_cast<double>(engine.program().prepared.params.baseFrequencyHz) / 1000.0));
}

TEST_F(BirdScriptEngineTest, SameSeedSameEvents)
{
    const auto run = [](const uint64_t seed)
    {
        RecordingSink s{};
        BirdScriptEngine e{kFs};
        e.attach(&s);
        e.setSeed(seed);
        EXPECT_TRUE(e.load(std::string{kCrowDefinitions} + R"(
            local offset = math.random(-3, 3)
            function OnStart()
                for i = 1, 3 do
                    Sing("caw", { delay = 100 * i, pitch_semitones = offset + math.random() })
                end
            end)"));
        e.reseed();
        e.notifyStart();
        std::vector<std::pair<float, uint64_t>> out;
        for (const auto& ev : s.events)
        {
            out.emplace_back(ev.modifiers.pitchMult, ev.seed.value_or(0));
        }
        return out;
    };
    EXPECT_EQ(run(3), run(3));
    EXPECT_NE(run(3), run(4));
}

TEST_F(BirdScriptEngineTest, ARefusedEventStillReturnsItsLength)
{
    sink.capacity = 0;
    start(R"(local length = Sing("caw")
             Sing("caw", { time = Now() + length }))");
    EXPECT_FALSE(engine.hasError()) << engine.lastError();
    EXPECT_EQ(engine.droppedEvents(), 2u);
}
