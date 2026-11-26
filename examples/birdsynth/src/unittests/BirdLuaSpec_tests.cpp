#include <array>
#include <format>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <string>
#include <string_view>

#include "impl/BirdLuaSpec.h"

namespace
{
enum class Kind
{
    Bird,
    Syllable,
    Noise,
    Beak
};

struct ErrorCase
{
    Kind kind;
    std::string_view table;
    std::string_view message;
};

class BirdLuaSpecTest : public ::testing::Test
{
  protected:
    [[nodiscard]] sol::object eval(const std::string_view table)
    {
        return m_lua.script(std::format("return {}", table));
    }

    [[nodiscard]] std::string errorOf(const Kind kind, const std::string_view table)
    {
        try
        {
            const sol::object value{eval(table)};
            switch (kind)
            {
                case Kind::Bird:
                    static_cast<void>(parseBirdTable(value));
                    break;
                case Kind::Syllable:
                    static_cast<void>(parseSyllableTable(value, "caw"));
                    break;
                case Kind::Noise:
                    static_cast<void>(parseNoiseTable(value, "hiss"));
                    break;
                case Kind::Beak:
                    static_cast<void>(parseBeakTable(value, "clap"));
                    break;
            }
        }
        catch (const BirdSpecError& e)
        {
            return e.what();
        }
        return "no error";
    }

    sol::state m_lua{};
};
}

TEST_F(BirdLuaSpecTest, CrowBirdParses)
{
    const auto bird = parseBirdTable(eval(R"({
        mass_kg = 0.5, trim_db = -3.1,
        units = { time = "relative", pitch = "hz" },
        syrinx = { source = "velocity", turbulence = 0.03, roughness = 0.06, roughness_bandwidth = 3.0 },
        tract = { reflection = 0.1, oec = { mix = 0.0, tracks_pitch = false },
                  formants = { { freq = 0.6, q = 2.5, gain_db = -6 }, { freq = 1200, unit = "hz" } },
                  eq = { unit = "relative", points = { { 2.5, 0 }, { 2.7, -4.6 } } } },
        beak = { gape = 1.0, gape_tracks_pitch = false, radiation = 1.0, pouch_hz = 300 } })"));
    EXPECT_FLOAT_EQ(bird.spec.massKg, 0.5f);
    EXPECT_FLOAT_EQ(bird.spec.trimDb, -3.1f);
    EXPECT_EQ(bird.timeUnit, BirdUnit::Relative);
    EXPECT_EQ(bird.pitchUnit, BirdUnit::Absolute);
    EXPECT_EQ(bird.spec.syrinx.source, AbacDsp::SyrinxSource::Velocity);
    EXPECT_FLOAT_EQ(bird.spec.syrinx.roughnessBandwidth, 3.f);
    EXPECT_FLOAT_EQ(bird.spec.tract.reflection, 0.1f);
    EXPECT_FALSE(bird.spec.tract.oec.tracksPitch);
    ASSERT_EQ(bird.spec.tract.formants.size(), 2u);
    EXPECT_FLOAT_EQ(bird.spec.tract.formants.items()[0].gainDb, -6.f);
    EXPECT_EQ(bird.spec.tract.formants.items()[1].unit, BirdUnit::Absolute);
    EXPECT_FLOAT_EQ(bird.spec.tract.formants.items()[1].q, 5.f);
    EXPECT_EQ(bird.spec.tract.eqUnit, BirdUnit::Relative);
    ASSERT_EQ(bird.spec.tract.eq.size(), 2u);
    EXPECT_FLOAT_EQ(bird.spec.tract.eq.items()[1].db, -4.6f);
    EXPECT_FALSE(bird.spec.beak.gapeTracksPitch);
    EXPECT_FLOAT_EQ(bird.spec.beak.pouchHz, 300.f);
    EXPECT_FALSE(bird.spec.baseFrequencyHz.has_value());
}

TEST_F(BirdLuaSpecTest, EmptyBirdKeepsTheDefaults)
{
    const auto bird = parseBirdTable(eval("{}"));
    const BirdSpec defaults{};
    EXPECT_FLOAT_EQ(bird.spec.massKg, defaults.massKg);
    EXPECT_FLOAT_EQ(bird.spec.tract.reflection, defaults.tract.reflection);
    EXPECT_EQ(bird.timeUnit, BirdUnit::Relative);
    EXPECT_EQ(bird.pitchUnit, BirdUnit::Relative);
}

TEST_F(BirdLuaSpecTest, ErrorsNameThePath)
{
    const auto cases = std::to_array<ErrorCase>({
        {Kind::Syllable, "{ duration = 0.1, pitchh = 1 }", "caw: unknown key(s) pitchh; allowed: am, coupling"},
        {Kind::Syllable, "{}", "caw.duration: is required"},
        {Kind::Syllable, "{ duration = 0.1, pitch = { from = 1, to = -1 } }", "caw.pitch: values must be > 0"},
        {Kind::Bird, "{ tract = { oec = { q = 0 } } }", "bird.tract.oec.q: must be >= 0.3, got 0"},
        {Kind::Bird, "{ syrinx = { source = 'flow' } }",
         "bird.syrinx.source: must be one of position, velocity, got 'flow'"},
        {Kind::Bird, "{ syrinx = { roughness_bandwidth = 0 } }", "bird.syrinx.roughness_bandwidth: must be >="},
        {Kind::Bird, "{ tract = { eq = { { 2, 0 }, { 1, -3 } } } }",
         "bird.tract.eq[2]: frequencies must be > 0 and increasing"},
        {Kind::Bird, "{ tract = { eq = { { 2, 0, 1 } } } }", "bird.tract.eq[1]: expected a {frequency, dB} pair"},
        {Kind::Bird, "{ tract = { eq = { { 2, -99 } } } }", "bird.tract.eq[1]: dB must be within -80..24"},
        {Kind::Bird, "{ tract = { eq = { points = {} } } }", "bird.tract.eq.points: must be a non-empty list"},
        {Kind::Bird, "{ tract = { formants = { { q = 3 } } } }", "bird.tract.formants[1].freq: is required"},
        {Kind::Bird, "{ tract = { formants = { { freq = 1, bw = 3 } } } }",
         "bird.tract.formants[1]: unknown key(s) bw"},
        {Kind::Bird, "{ mass_kg = 'heavy' }", "bird.mass_kg: expected a number, got string"},
        {Kind::Bird, "{ beak = { gape_tracks_pitch = 1 } }", "bird.beak.gape_tracks_pitch: expected true or false"},
        {Kind::Bird, "{ tract = 'long' }", "bird.tract: expected a table, got string"},
        {Kind::Bird, "{ units = { time = 'ms' } }", "bird.units.time: must be one of relative, s, got 'ms'"},
        {Kind::Bird, "{ syrinx = { model = 'tonal' } }", "bird.syrinx.model: the tonal model is not part"},
        {Kind::Syllable, "{ duration = 0.1, model = 'tonal' }", "caw.model: the tonal model is not part"},
        {Kind::Syllable, "{ duration = 0.1, voices = { {}, {}, {} } }", "caw.voices: at most 2 entries"},
        {Kind::Syllable, "{ duration = 0.1, voices = {} }", "caw.voices: must be a list of one or two"},
        {Kind::Syllable, "{ duration = 0.1, voices = { { pitchh = 1 } } }", "caw.voices[1]: unknown key(s) pitchh"},
        {Kind::Syllable, "{ duration = 0.1, pitch = { points = { { 0, 1 }, { 0.5 } } } }",
         "caw.pitch: points must be {t, value} number pairs"},
        {Kind::Syllable, "{ duration = 0.1, effort = { { 0.5, 1 }, { 0.2, 1 } } }",
         "caw.effort: point times must be non-decreasing"},
        {Kind::Syllable, "{ duration = 0.1, tonality = { from = 0.1, to = 0.5, curve = 'exp2' } }",
         "caw.tonality.curve: must be one of linear, exp, smooth, step"},
        {Kind::Syllable, "{ duration = 0.1, effort = { from = 0, to = 1, curve = 'exp' } }",
         "caw.effort: 'exp' interpolation needs values > 0"},
        {Kind::Syllable, "{ duration = 0.1, gape = { curve = 'smooth' } }",
         "caw.gape: needs 'points', 'from'/'to' or 'value'"},
        {Kind::Syllable, "{ duration = 0.1, fm = { depth_semitones = 1 } }", "caw.fm.rate_hz: is required"},
        {Kind::Syllable, "{ duration = 0.1, tonality = true }", "caw.tonality: expected a number, list or table"},
        {Kind::Noise, "{ kind = 'roar', duration = 0.1 }", "hiss.kind: must be one of hiss, breath, turbulent, got"},
        {Kind::Noise, "{ kind = 'hiss' }", "hiss.duration: is required"},
        {Kind::Beak, "{ kind = 'clap', count = 1.5 }", "clap.count: expected an integer"},
        {Kind::Beak, "{ kind = 'clap', rate_hz = { 1, 2, 3 } }", "clap.rate_hz: must be a positive number or"},
        {Kind::Beak, "{ kind = 'clap', rate_hz = -4 }", "clap.rate_hz: must be a positive number or"},
        {Kind::Beak, "{ kind = 'clap', strength = 'loud' }", "clap.strength: must be a number or a list"},
        {Kind::Beak, "{ count = 3 }", "clap.kind: must be one of clap, snap, click, clatter, rattle, got nil"},
    });
    for (const auto& [kind, table, message] : cases)
    {
        EXPECT_THAT(errorOf(kind, table), ::testing::StartsWith(std::string{message})) << table;
    }
}

TEST_F(BirdLuaSpecTest, CurveForms)
{
    const auto curve = [this](const std::string_view text)
    { return BirdLuaSpecDetail::parseCurve(eval(text), "c", false, true); };
    EXPECT_FLOAT_EQ(curve("0.4").curve.at(0.7f), 0.4f);
    EXPECT_FLOAT_EQ(curve("{ { 0, 0 }, { 1, 2 } }").curve.at(0.25f), 0.5f);
    EXPECT_FLOAT_EQ(curve("{ from = 0, to = 2, curve = 'smooth' }").curve.at(0.5f), 1.f);
    EXPECT_FLOAT_EQ(curve("{ value = 3 }").curve.at(0.1f), 3.f);
    EXPECT_FLOAT_EQ(curve("{ points = { { 0, 1 }, { 0.5, 2 } }, curve = 'step' }").curve.at(0.4f), 1.f);
    EXPECT_FLOAT_EQ(curve("{ { 0.3, 5 } }").curve.at(0.9f), 5.f);
    EXPECT_EQ(curve("{ value = 800, unit = 'hz' }").unit, BirdUnit::Absolute);
    EXPECT_FALSE(curve("{ value = 2 }").unit.has_value());
}

TEST_F(BirdLuaSpecTest, SyllableGainIsTheElementAndTheDefaultVoiceGain)
{
    const auto s =
        parseSyllableTable(eval("{ duration = 0.2, gain_db = -4, time_unit = 's', pitch = { value = 900, unit = 'hz' },"
                                "  fm = { rate_hz = 6 }, am = { rate_hz = 3, depth = 0.4, shape = 'square' },"
                                "  voices = { { pitch = 1.5 }, { gain_db = 2 } }, turbulence = 0.2, coupling = 0.5 }"),
                           "caw");
    EXPECT_FLOAT_EQ(s.duration, 0.2f);
    EXPECT_EQ(s.timeUnit, BirdUnit::Absolute);
    EXPECT_FLOAT_EQ(s.gainDb, -4.f);
    EXPECT_EQ(s.common.gainDb, -4.f);
    EXPECT_EQ(s.common.pitchUnit, BirdUnit::Absolute);
    ASSERT_TRUE(s.common.fm.has_value());
    EXPECT_FLOAT_EQ(s.common.fm->depth, 1.f);
    ASSERT_TRUE(s.common.am.has_value());
    EXPECT_FLOAT_EQ(s.common.am->depth, 0.4f);
    EXPECT_EQ(s.common.am->shape, ModShape::Square);
    ASSERT_EQ(s.voices.size(), 2u);
    EXPECT_FLOAT_EQ(s.voices.items()[0].pitch->at(0.5f), 1.5f);
    EXPECT_EQ(s.voices.items()[1].gainDb, 2.f);
    EXPECT_EQ(s.turbulence, 0.2f);
    EXPECT_EQ(s.coupling, 0.5f);
}

TEST_F(BirdLuaSpecTest, NoiseAndBeakFields)
{
    const auto n = parseNoiseTable(eval("{ kind = 'breath', duration = 0.4, center = 1.5, bandwidth = 2,"
                                        "  level = 0.3, gain_db = -6, effort = 0.8 }"),
                                   "hiss");
    EXPECT_EQ(n.kind, NoiseKind::Breath);
    EXPECT_FLOAT_EQ(n.duration, 0.4f);
    EXPECT_EQ(n.center, 1.5f);
    EXPECT_EQ(n.bandwidth, 2.f);
    EXPECT_EQ(n.level, 0.3f);
    EXPECT_FLOAT_EQ(n.gainDb, -6.f);
    EXPECT_FLOAT_EQ(n.effort->at(0.5f), 0.8f);

    const auto train = parseBeakTable(
        eval("{ kind = 'rattle', count = 20, rate_hz = { 30, 18 }, jitter = 0.2, strength = { 0.2, 1 }, pouch = 0.5 }"),
        "clap");
    EXPECT_EQ(train.kind, BeakKind::Rattle);
    EXPECT_EQ(train.count, 20);
    EXPECT_EQ(train.rateStartHz, 30.f);
    EXPECT_EQ(train.rateEndHz, 18.f);
    EXPECT_EQ(train.jitter, 0.2f);
    EXPECT_EQ(train.strength.size(), 2u);
    EXPECT_FLOAT_EQ(train.pouch, 0.5f);

    const auto single = parseBeakTable(eval("{ kind = 'clatter', rate_hz = 12, strength = 0.7 }"), "clap");
    EXPECT_EQ(single.rateStartHz, 12.f);
    EXPECT_FALSE(single.rateEndHz.has_value());
    ASSERT_EQ(single.strength.size(), 1u);
    EXPECT_FLOAT_EQ(single.strength.items()[0], 0.7f);
}
