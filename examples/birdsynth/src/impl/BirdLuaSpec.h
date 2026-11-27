#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <sol/sol.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BirdDefinition.h"

/// A bird, syllable, noise or beak table that breaks the score schema; what() starts with the path of the value.
class BirdSpecError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

struct ParsedBird
{
    BirdSpec spec{};
    BirdUnit timeUnit{BirdUnit::Relative};
    BirdUnit pitchUnit{BirdUnit::Relative};
};

namespace BirdLuaSpecDetail
{
using Keys = std::span<const std::string_view>;

inline constexpr auto kTimeUnits = std::to_array<std::string_view>({"relative", "s"});
inline constexpr auto kPitchUnits = std::to_array<std::string_view>({"relative", "hz"});
inline constexpr auto kModels = std::to_array<std::string_view>({"normal_form", "tonal"});
inline constexpr auto kCurveShapes = std::to_array<std::string_view>({"linear", "exp", "smooth", "step"});
inline constexpr auto kModShapes = std::to_array<std::string_view>({"sine", "triangle", "saw", "saw_down", "square"});
inline constexpr auto kSources = std::to_array<std::string_view>({"position", "velocity"});
inline constexpr auto kNoiseKinds = std::to_array<std::string_view>({"hiss", "breath", "turbulent"});
inline constexpr auto kBeakKinds = std::to_array<std::string_view>({"clap", "snap", "click", "clatter", "rattle"});

inline constexpr auto kVoiceKeys =
    std::to_array<std::string_view>({"pitch", "effort", "tonality", "roughness", "fm", "am", "gain_db"});
inline constexpr auto kSyllableKeys = std::to_array<std::string_view>(
    {"pitch", "effort", "tonality", "roughness", "fm", "am", "gain_db", "duration", "turbulence", "gape", "voices",
     "coupling", "model", "jitter", "time_unit", "label"});
inline constexpr auto kNoiseKeys = std::to_array<std::string_view>(
    {"kind", "duration", "effort", "center", "bandwidth", "level", "gape", "time_unit", "gain_db", "label"});
inline constexpr auto kBeakKeys = std::to_array<std::string_view>(
    {"kind", "count", "duration", "rate_hz", "jitter", "strength", "pouch", "time_unit", "gain_db", "label"});
inline constexpr auto kModKeys =
    std::to_array<std::string_view>({"rate_hz", "depth_semitones", "depth", "shape", "phase"});
inline constexpr auto kCurveKeys = std::to_array<std::string_view>({"points", "curve", "from", "to", "value"});
inline constexpr auto kUnitCurveKeys =
    std::to_array<std::string_view>({"points", "curve", "from", "to", "value", "unit"});
inline constexpr auto kBirdKeys = std::to_array<std::string_view>(
    {"mass_kg", "base_frequency_hz", "time_scale", "scaling", "syrinx", "tract", "beak", "trim_db", "units"});
inline constexpr auto kUnitsKeys = std::to_array<std::string_view>({"time", "pitch"});
inline constexpr auto kScalingKeys = std::to_array<std::string_view>(
    {"frequency_exponent", "time_exponent", "reference_mass_kg", "reference_frequency_hz"});
inline constexpr auto kSyrinxKeys =
    std::to_array<std::string_view>({"model", "source", "coupling", "turbulence", "roughness", "roughness_bandwidth"});
inline constexpr auto kTractKeys = std::to_array<std::string_view>(
    {"trachea_length_m", "elongation", "reflection", "loss_hz", "oec", "formants", "eq"});
inline constexpr auto kOecKeys = std::to_array<std::string_view>({"hz", "q", "mix", "tracks_pitch", "ratio"});
inline constexpr auto kFormantKeys = std::to_array<std::string_view>({"freq", "unit", "q", "gain_db"});
inline constexpr auto kEqKeys = std::to_array<std::string_view>({"unit", "points"});
inline constexpr auto kBeakAnatomyKeys = std::to_array<std::string_view>(
    {"length_m", "resonance_hz", "gape", "rest_gape", "gape_tracks_pitch", "radiation", "mode_hz", "pouch_hz"});

struct Range
{
    std::optional<double> lo{};
    std::optional<double> hi{};
};

[[noreturn]] inline void fail(const std::string_view path, const std::string_view message)
{
    throw BirdSpecError{std::format("{}: {}", path, message)};
}

[[nodiscard]] inline std::string_view typeName(const sol::type type) noexcept
{
    switch (type)
    {
        case sol::type::lua_nil:
            return "nil";
        case sol::type::boolean:
            return "boolean";
        case sol::type::number:
            return "number";
        case sol::type::string:
            return "string";
        case sol::type::table:
            return "table";
        case sol::type::function:
            return "function";
        case sol::type::none:
        case sol::type::thread:
        case sol::type::userdata:
        case sol::type::lightuserdata:
        case sol::type::poly:
            return "other";
    }
    return "other";
}

[[nodiscard]] inline std::string joined(std::vector<std::string> names)
{
    std::ranges::sort(names);
    std::string out;
    for (const auto& name : names)
    {
        out += out.empty() ? name : ", " + name;
    }
    return out;
}

[[nodiscard]] inline std::string joined(const Keys keys)
{
    return joined(std::vector<std::string>(keys.begin(), keys.end()));
}

/// A Lua sequence {a, b, ...}: only the integer keys 1..n.
[[nodiscard]] inline bool isList(const sol::table& table)
{
    size_t pairs{0};
    for (const auto& entry : table)
    {
        if (entry.first.get_type() != sol::type::number)
        {
            return false;
        }
        ++pairs;
    }
    return pairs == table.size();
}

[[nodiscard]] inline std::optional<std::array<double, 2>> numberPair(const sol::object& value)
{
    if (value.get_type() != sol::type::table)
    {
        return std::nullopt;
    }
    const auto table = value.as<sol::table>();
    if (!isList(table) || table.size() != 2)
    {
        return std::nullopt;
    }
    const sol::object a{table[1]};
    const sol::object b{table[2]};
    if (a.get_type() != sol::type::number || b.get_type() != sol::type::number)
    {
        return std::nullopt;
    }
    return std::array{a.as<double>(), b.as<double>()};
}

/// Typed, range-checked access to the named keys of one table; every failure names the path of the value.
class TableReader
{
  public:
    [[nodiscard]] static TableReader of(const sol::object& value, std::string path, const Keys allowed)
    {
        if (value.get_type() != sol::type::table)
        {
            fail(path, std::format("expected a table, got {}", typeName(value.get_type())));
        }
        TableReader reader{value.as<sol::table>(), std::move(path)};
        reader.allowOnly(allowed);
        return reader;
    }

    [[nodiscard]] const std::string& path() const noexcept
    {
        return m_path;
    }

    [[nodiscard]] std::string child(const std::string_view key) const
    {
        return std::format("{}.{}", m_path, key);
    }

    [[nodiscard]] sol::object get(const std::string_view key) const
    {
        return m_table[key];
    }

    [[nodiscard]] bool has(const std::string_view key) const
    {
        return get(key).get_type() != sol::type::lua_nil;
    }

    [[nodiscard]] std::optional<double> number(const std::string_view key, const Range range = {},
                                               const bool required = false) const
    {
        const sol::object value{get(key)};
        if (value.get_type() == sol::type::lua_nil)
        {
            if (required)
            {
                fail(child(key), "is required");
            }
            return std::nullopt;
        }
        if (value.get_type() != sol::type::number)
        {
            fail(child(key), std::format("expected a number, got {}", typeName(value.get_type())));
        }
        const double v{value.as<double>()};
        if (range.lo && v < *range.lo)
        {
            fail(child(key), std::format("must be >= {}, got {}", *range.lo, v));
        }
        if (range.hi && v > *range.hi)
        {
            fail(child(key), std::format("must be <= {}, got {}", *range.hi, v));
        }
        return v;
    }

    [[nodiscard]] std::optional<float> real(const std::string_view key, const Range range = {},
                                            const bool required = false) const
    {
        const auto v = number(key, range, required);
        return v ? std::optional<float>{static_cast<float>(*v)} : std::nullopt;
    }

    [[nodiscard]] std::optional<int> integer(const std::string_view key, const Range range = {}) const
    {
        const auto v = number(key, range);
        if (v && std::floor(*v) != *v)
        {
            fail(child(key), "expected an integer");
        }
        return v ? std::optional<int>{static_cast<int>(*v)} : std::nullopt;
    }

    [[nodiscard]] std::optional<bool> boolean(const std::string_view key) const
    {
        const sol::object value{get(key)};
        if (value.get_type() == sol::type::lua_nil)
        {
            return std::nullopt;
        }
        if (value.get_type() != sol::type::boolean)
        {
            fail(child(key), "expected true or false");
        }
        return value.as<bool>();
    }

    /// Index of the value among options.
    [[nodiscard]] std::optional<size_t> choice(const std::string_view key, const Keys options,
                                               const bool required = false) const
    {
        const sol::object value{get(key)};
        if (value.get_type() == sol::type::lua_nil && !required)
        {
            return std::nullopt;
        }
        const std::string text{value.get_type() == sol::type::string ? value.as<std::string>() : ""};
        const auto found = std::ranges::find(options, text);
        if (value.get_type() != sol::type::string || found == options.end())
        {
            const std::string got{value.get_type() == sol::type::string ? std::format("'{}'", text)
                                                                        : std::string{typeName(value.get_type())}};
            std::string list;
            for (const auto option : options)
            {
                list += list.empty() ? std::string{option} : std::format(", {}", option);
            }
            fail(child(key), std::format("must be one of {}, got {}", list, got));
        }
        return static_cast<size_t>(found - options.begin());
    }

    [[nodiscard]] std::optional<BirdUnit> unit(const std::string_view key, const Keys units) const
    {
        const auto index = choice(key, units);
        return index ? std::optional<BirdUnit>{*index == 0 ? BirdUnit::Relative : BirdUnit::Absolute} : std::nullopt;
    }

  private:
    TableReader(sol::table table, std::string path)
        : m_table{std::move(table)}
        , m_path{std::move(path)}
    {
    }

    void allowOnly(const Keys allowed) const
    {
        std::vector<std::string> unknown;
        for (const auto& entry : m_table)
        {
            if (entry.first.get_type() != sol::type::string)
            {
                fail(m_path, "expected a table of named keys");
            }
            const auto name = entry.first.as<std::string>();
            if (std::ranges::find(allowed, name) == allowed.end())
            {
                unknown.push_back(name);
            }
        }
        if (!unknown.empty())
        {
            fail(m_path, std::format("unknown key(s) {}; allowed: {}", joined(std::move(unknown)), joined(allowed)));
        }
    }

    sol::table m_table;
    std::string m_path;
};

struct ParsedCurve
{
    BirdCurve curve{};
    std::optional<BirdUnit> unit{};
};

[[nodiscard]] inline BirdCurve curveFromPoints(const sol::object& value, const std::string& path,
                                               const CurveShape shape)
{
    if (value.get_type() != sol::type::table || !isList(value.as<sol::table>()) || value.as<sol::table>().size() == 0)
    {
        fail(path, "points must be a non-empty list of {t, value} pairs");
    }
    const auto table = value.as<sol::table>();
    if (table.size() > BirdCurve::kMaxPoints)
    {
        fail(path, std::format("at most {} points", BirdCurve::kMaxPoints));
    }
    std::array<CurvePoint, BirdCurve::kMaxPoints> points{};
    for (size_t i = 0; i < table.size(); ++i)
    {
        const auto pair = numberPair(table[i + 1]);
        if (!pair)
        {
            fail(path, "points must be {t, value} number pairs");
        }
        points[i] = {static_cast<float>((*pair)[0]), static_cast<float>((*pair)[1])};
        if (i > 0 && points[i].t < points[i - 1].t)
        {
            fail(path, "point times must be non-decreasing");
        }
    }
    const std::span<const CurvePoint> used{points.data(), table.size()};
    if (shape == CurveShape::Exp && std::ranges::any_of(used, [](const CurvePoint& p) { return !(p.value > 0.f); }))
    {
        fail(path, "'exp' interpolation needs values > 0");
    }
    return *BirdCurve::create(used, shape);
}

[[nodiscard]] inline BirdCurve curveFromTable(const TableReader& r)
{
    const auto shape = static_cast<CurveShape>(r.choice("curve", kCurveShapes).value_or(0));
    if (r.has("points"))
    {
        return curveFromPoints(r.get("points"), r.path(), shape);
    }
    const auto twoPoints = [&](const float a, const float b)
    {
        const std::array<CurvePoint, 2> points{{{0.f, a}, {1.f, b}}};
        if (shape == CurveShape::Exp && !(a > 0.f && b > 0.f))
        {
            fail(r.path(), "'exp' interpolation needs values > 0");
        }
        return *BirdCurve::create(points, shape);
    };
    if (r.has("from") && r.has("to"))
    {
        return twoPoints(*r.real("from"), *r.real("to"));
    }
    if (r.has("value"))
    {
        const float v{*r.real("value")};
        return twoPoints(v, v);
    }
    fail(r.path(), "needs 'points', 'from'/'to' or 'value'");
}

/// A number (constant), a list of {t, value} pairs (linear) or {points|from/to|value, curve, unit}.
[[nodiscard]] inline ParsedCurve parseCurve(const sol::object& value, const std::string& path, const bool positive,
                                            const bool withUnit)
{
    ParsedCurve parsed{};
    if (value.get_type() == sol::type::number)
    {
        parsed.curve = BirdCurve{value.as<float>()};
    }
    else if (value.get_type() == sol::type::table && isList(value.as<sol::table>()))
    {
        parsed.curve = curveFromPoints(value, path, CurveShape::Linear);
    }
    else if (value.get_type() == sol::type::table)
    {
        const auto r = TableReader::of(value, path, withUnit ? Keys{kUnitCurveKeys} : Keys{kCurveKeys});
        parsed.curve = curveFromTable(r);
        parsed.unit = withUnit ? r.unit("unit", kPitchUnits) : std::nullopt;
    }
    else
    {
        fail(path, std::format("expected a number, list or table, got {}", typeName(value.get_type())));
    }
    if (positive && std::ranges::any_of(parsed.curve.points(), [](const CurvePoint& p) { return !(p.value > 0.f); }))
    {
        fail(path, "values must be > 0");
    }
    return parsed;
}

[[nodiscard]] inline std::optional<BirdCurve> optionalCurve(const TableReader& r, const std::string_view key)
{
    return r.has(key) ? std::optional<BirdCurve>{parseCurve(r.get(key), r.child(key), false, false).curve}
                      : std::nullopt;
}

[[nodiscard]] inline std::optional<ModulationSpec> parseModulation(const TableReader& parent,
                                                                   const std::string_view key, const bool frequency)
{
    if (!parent.has(key))
    {
        return std::nullopt;
    }
    const auto r = TableReader::of(parent.get(key), parent.child(key), kModKeys);
    ModulationSpec m{};
    m.rateHz = *r.real("rate_hz", {0.0, {}}, true);
    const auto semitones = r.real("depth_semitones", {0.0, 48.0});
    const auto depth = r.real("depth", {0.0, 1.0});
    m.depth = (frequency ? semitones : depth).value_or(1.f);
    m.phase = r.real("phase").value_or(0.f);
    m.shape = static_cast<ModShape>(r.choice("shape", kModShapes).value_or(0));
    return m;
}

inline void parseVoiceFields(const TableReader& r, VoiceSpec& v)
{
    if (r.has("pitch"))
    {
        const auto pitch = parseCurve(r.get("pitch"), r.child("pitch"), true, true);
        v.pitch = pitch.curve;
        v.pitchUnit = pitch.unit;
    }
    v.effort = optionalCurve(r, "effort");
    v.tonality = optionalCurve(r, "tonality");
    v.roughness = r.real("roughness", {0.0, 4.0});
    v.gainDb = r.real("gain_db", {-96.0, 24.0});
    v.fm = parseModulation(r, "fm", true);
    v.am = parseModulation(r, "am", false);
}

inline void rejectTonalModel(const TableReader& r)
{
    if (r.choice("model", kModels) == 1)
    {
        fail(r.child("model"), "the tonal model is not part of the real-time port, use normal_form");
    }
}

template <size_t N>
[[nodiscard]] inline sol::table listOf(const TableReader& r, const std::string_view key, const std::string_view what)
{
    const sol::object value{r.get(key)};
    if (value.get_type() != sol::type::table || !isList(value.as<sol::table>()))
    {
        fail(r.child(key), std::format("must be a list of {}", what));
    }
    const auto table = value.as<sol::table>();
    if (table.size() > N)
    {
        fail(r.child(key), std::format("at most {} entries", N));
    }
    return table;
}

[[nodiscard]] inline std::string indexed(const std::string& path, const size_t luaIndex)
{
    return std::format("{}[{}]", path, luaIndex);
}

inline void parseFormants(const TableReader& tract, BirdSpec::Tract& out)
{
    const auto list = listOf<BirdSpec::kMaxFormants>(tract, "formants", "formant tables");
    for (size_t i = 1; i <= list.size(); ++i)
    {
        const auto r = TableReader::of(list[i], indexed(tract.child("formants"), i), kFormantKeys);
        FormantSpec f{};
        f.freq = *r.real("freq", {1e-3, {}}, true);
        f.unit = r.unit("unit", kPitchUnits);
        f.q = r.real("q", {0.3, 100.0}).value_or(f.q);
        f.gainDb = r.real("gain_db", {-80.0, 24.0}).value_or(f.gainDb);
        static_cast<void>(out.formants.push(f));
    }
}

inline void parseEq(const TableReader& tract, BirdSpec::Tract& out)
{
    sol::object points{tract.get("eq")};
    std::string path{tract.child("eq")};
    if (points.get_type() == sol::type::table && !isList(points.as<sol::table>()))
    {
        const auto r = TableReader::of(points, path, kEqKeys);
        out.eqUnit = r.unit("unit", kPitchUnits);
        points = r.get("points");
        path = r.child("points");
    }
    if (points.get_type() != sol::type::table || !isList(points.as<sol::table>()) ||
        points.as<sol::table>().size() == 0)
    {
        fail(path, "must be a non-empty list of {frequency, dB} pairs");
    }
    const auto table = points.as<sol::table>();
    if (table.size() > BirdSpec::kMaxEqPoints)
    {
        fail(path, std::format("at most {} points", BirdSpec::kMaxEqPoints));
    }
    double last{0.0};
    for (size_t i = 1; i <= table.size(); ++i)
    {
        const auto pair = numberPair(table[i]);
        if (!pair)
        {
            fail(indexed(path, i), "expected a {frequency, dB} pair of numbers");
        }
        const auto [freq, db] = *pair;
        if (freq <= last)
        {
            fail(indexed(path, i), "frequencies must be > 0 and increasing");
        }
        if (db < -80.0 || db > 24.0)
        {
            fail(indexed(path, i), "dB must be within -80..24");
        }
        last = freq;
        static_cast<void>(out.eq.push({static_cast<float>(freq), static_cast<float>(db)}));
    }
}

inline void parseOec(const TableReader& tract, BirdSpec::Oec& oec)
{
    const auto r = TableReader::of(tract.get("oec"), tract.child("oec"), kOecKeys);
    oec.hz = r.real("hz", {10.0, {}});
    oec.q = r.real("q", {0.3, 30.0}).value_or(oec.q);
    oec.mix = r.real("mix", {0.0, 1.0}).value_or(oec.mix);
    oec.ratio = r.real("ratio", {0.1, 10.0}).value_or(oec.ratio);
    oec.tracksPitch = r.boolean("tracks_pitch").value_or(oec.tracksPitch);
}

inline void parseTract(const TableReader& bird, BirdSpec::Tract& tract)
{
    const auto r = TableReader::of(bird.get("tract"), bird.child("tract"), kTractKeys);
    tract.tracheaLengthM = r.real("trachea_length_m", {0.0, 100.0});
    tract.elongation = r.real("elongation", {0.1, 50.0}).value_or(tract.elongation);
    tract.reflection = r.real("reflection", {0.0, 0.98}).value_or(tract.reflection);
    tract.lossHz = r.real("loss_hz", {10.0, {}});
    if (r.has("oec"))
    {
        parseOec(r, tract.oec);
    }
    if (r.has("formants"))
    {
        parseFormants(r, tract);
    }
    if (r.has("eq"))
    {
        parseEq(r, tract);
    }
}

inline void parseSyrinx(const TableReader& bird, BirdSpec::Syrinx& syrinx)
{
    const auto r = TableReader::of(bird.get("syrinx"), bird.child("syrinx"), kSyrinxKeys);
    rejectTonalModel(r);
    if (const auto source = r.choice("source", kSources))
    {
        syrinx.source = *source == 0 ? AbacDsp::SyrinxSource::Position : AbacDsp::SyrinxSource::Velocity;
    }
    syrinx.coupling = r.real("coupling", {0.0, 2.0}).value_or(syrinx.coupling);
    syrinx.turbulence = r.real("turbulence", {0.0, 4.0}).value_or(syrinx.turbulence);
    syrinx.roughness = r.real("roughness", {0.0, 4.0}).value_or(syrinx.roughness);
    syrinx.roughnessBandwidth = r.real("roughness_bandwidth", {0.05, 20.0}).value_or(syrinx.roughnessBandwidth);
}

inline void parseBeakAnatomy(const TableReader& bird, BirdSpec::Beak& beak)
{
    const auto r = TableReader::of(bird.get("beak"), bird.child("beak"), kBeakAnatomyKeys);
    beak.gape = r.real("gape", {0.0, 1.0}).value_or(beak.gape);
    beak.restGape = r.real("rest_gape", {0.0, 1.0}).value_or(beak.restGape);
    beak.radiation = r.real("radiation", {0.0, 1.0}).value_or(beak.radiation);
    beak.lengthM = r.real("length_m", {0.0, {}});
    beak.resonanceHz = r.real("resonance_hz", {0.0, {}});
    beak.modeHz = r.real("mode_hz", {0.0, {}});
    beak.pouchHz = r.real("pouch_hz", {0.0, {}}).value_or(beak.pouchHz);
    beak.gapeTracksPitch = r.boolean("gape_tracks_pitch").value_or(beak.gapeTracksPitch);
}

inline void parseScaling(const TableReader& bird, BirdSpec::Scaling& scaling)
{
    const auto r = TableReader::of(bird.get("scaling"), bird.child("scaling"), kScalingKeys);
    scaling.frequencyExponent = r.real("frequency_exponent");
    scaling.timeExponent = r.real("time_exponent");
    scaling.referenceMassKg = r.real("reference_mass_kg");
    scaling.referenceFrequencyHz = r.real("reference_frequency_hz");
}

inline void parseUnits(const TableReader& bird, ParsedBird& parsed)
{
    const auto r = TableReader::of(bird.get("units"), bird.child("units"), kUnitsKeys);
    parsed.timeUnit = r.unit("time", kTimeUnits).value_or(parsed.timeUnit);
    parsed.pitchUnit = r.unit("pitch", kPitchUnits).value_or(parsed.pitchUnit);
}
} // namespace BirdLuaSpecDetail

/// The score's "bird" object plus the port's trim_db and units (the score's top-level units).
[[nodiscard]] inline ParsedBird parseBirdTable(const sol::object& value)
{
    using namespace BirdLuaSpecDetail;
    const auto r = TableReader::of(value, "bird", kBirdKeys);
    ParsedBird parsed{};
    BirdSpec& spec{parsed.spec};
    spec.massKg = r.real("mass_kg", {1e-5, 1e5}).value_or(spec.massKg);
    spec.baseFrequencyHz = r.real("base_frequency_hz", {1.0, 100000.0});
    spec.timeScale = r.real("time_scale", {0.01, 100.0});
    spec.trimDb = r.real("trim_db", {-60.0, 48.0}).value_or(spec.trimDb);
    const auto section = [&r](const std::string_view key, const auto& parse)
    {
        if (r.has(key))
        {
            parse();
        }
    };
    section("scaling", [&] { parseScaling(r, spec.scaling); });
    section("syrinx", [&] { parseSyrinx(r, spec.syrinx); });
    section("tract", [&] { parseTract(r, spec.tract); });
    section("beak", [&] { parseBeakAnatomy(r, spec.beak); });
    section("units", [&] { parseUnits(r, parsed); });
    return parsed;
}

/// A score syllable; its gain_db is the element gain and the default voice gain, as in the Python reference.
[[nodiscard]] inline SyllableSpec parseSyllableTable(const sol::object& value, const std::string& path)
{
    using namespace BirdLuaSpecDetail;
    const auto r = TableReader::of(value, path, kSyllableKeys);
    SyllableSpec s{};
    s.duration = *r.real("duration", {1e-4, {}}, true);
    s.timeUnit = r.unit("time_unit", kTimeUnits);
    parseVoiceFields(r, s.common);
    s.gainDb = s.common.gainDb.value_or(0.f);
    s.turbulence = r.real("turbulence", {0.0, 4.0});
    s.coupling = r.real("coupling", {0.0, 2.0});
    static_cast<void>(r.real("jitter", {0.0, 4.0}));
    s.gape = optionalCurve(r, "gape");
    rejectTonalModel(r);
    if (r.has("voices"))
    {
        const auto list = listOf<SyllableSpec::kMaxVoices>(r, "voices", "one or two voice tables");
        if (list.size() == 0)
        {
            fail(r.child("voices"), "must be a list of one or two voice tables");
        }
        for (size_t i = 1; i <= list.size(); ++i)
        {
            VoiceSpec voice{};
            parseVoiceFields(TableReader::of(list[i], indexed(r.child("voices"), i), kVoiceKeys), voice);
            static_cast<void>(s.voices.push(voice));
        }
    }
    return s;
}

[[nodiscard]] inline NoiseSpec parseNoiseTable(const sol::object& value, const std::string& path)
{
    using namespace BirdLuaSpecDetail;
    const auto r = TableReader::of(value, path, kNoiseKeys);
    NoiseSpec n{};
    n.kind = static_cast<NoiseKind>(*r.choice("kind", kNoiseKinds, true));
    n.duration = *r.real("duration", {1e-4, {}}, true);
    n.timeUnit = r.unit("time_unit", kTimeUnits);
    n.effort = optionalCurve(r, "effort");
    n.gape = optionalCurve(r, "gape");
    n.center = r.real("center", {0.01, {}});
    n.bandwidth = r.real("bandwidth", {0.1, 10.0});
    n.level = r.real("level", {0.0, {}});
    n.gainDb = r.real("gain_db", {-96.0, 24.0}).value_or(0.f);
    return n;
}

namespace BirdLuaSpecDetail
{
inline void parseBeakRate(const TableReader& r, BeakSpec& b)
{
    const sol::object rate{r.get("rate_hz")};
    const auto invalid = [&r] { fail(r.child("rate_hz"), "must be a positive number or {start, end}"); };
    if (rate.get_type() == sol::type::lua_nil)
    {
        return;
    }
    std::array<double, 2> values{};
    size_t count{0};
    if (rate.get_type() == sol::type::number)
    {
        values[count++] = rate.as<double>();
    }
    else if (rate.get_type() == sol::type::table && isList(rate.as<sol::table>()))
    {
        const auto list = rate.as<sol::table>();
        if (list.size() < 1 || list.size() > 2)
        {
            invalid();
        }
        for (size_t i = 1; i <= list.size(); ++i)
        {
            const sol::object v{list[i]};
            if (v.get_type() != sol::type::number)
            {
                invalid();
            }
            values[count++] = v.as<double>();
        }
    }
    if (count == 0 || std::ranges::any_of(std::span{values.data(), count}, [](const double v) { return !(v > 0.0); }))
    {
        invalid();
    }
    b.rateStartHz = static_cast<float>(values[0]);
    if (count == 2)
    {
        b.rateEndHz = static_cast<float>(values[1]);
    }
}

inline void parseBeakStrength(const TableReader& r, BeakSpec& b)
{
    const sol::object strength{r.get("strength")};
    const auto invalid = [&r] { fail(r.child("strength"), "must be a number or a list of numbers"); };
    if (strength.get_type() == sol::type::number)
    {
        static_cast<void>(b.strength.push(strength.as<float>()));
        return;
    }
    if (strength.get_type() == sol::type::lua_nil)
    {
        return;
    }
    if (strength.get_type() != sol::type::table || !isList(strength.as<sol::table>()))
    {
        invalid();
    }
    const auto list = strength.as<sol::table>();
    if (list.size() > BeakSpec::kMaxStrengths)
    {
        fail(r.child("strength"), std::format("at most {} values", BeakSpec::kMaxStrengths));
    }
    for (size_t i = 1; i <= list.size(); ++i)
    {
        const sol::object v{list[i]};
        if (v.get_type() != sol::type::number)
        {
            invalid();
        }
        static_cast<void>(b.strength.push(v.as<float>()));
    }
}
} // namespace BirdLuaSpecDetail

[[nodiscard]] inline BeakSpec parseBeakTable(const sol::object& value, const std::string& path)
{
    using namespace BirdLuaSpecDetail;
    const auto r = TableReader::of(value, path, kBeakKeys);
    BeakSpec b{};
    b.kind = static_cast<BeakKind>(*r.choice("kind", kBeakKinds, true));
    b.count = r.integer("count", {1.0, 10000.0});
    b.duration = r.real("duration", {1e-3, {}});
    b.timeUnit = r.unit("time_unit", kTimeUnits);
    b.jitter = r.real("jitter", {0.0, 0.9});
    b.pouch = r.real("pouch", {0.0, 1.0}).value_or(0.f);
    b.gainDb = r.real("gain_db", {-96.0, 24.0}).value_or(0.f);
    parseBeakRate(r, b);
    parseBeakStrength(r, b);
    return b;
}
