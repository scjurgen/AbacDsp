#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../inc/LuaScriptEngineBase.h"
#include "BeakPercussion.h"
#include "BirdEngine.h"
#include "BirdEventQueue.h"
#include "BirdLuaSpec.h"
#include "BirdScaling.h"
#include "Numbers/Random.h"

/// Receives what a script sings: BirdPlayer forwards to its BirdEngine, tests record.
class BirdEventSink
{
  public:
    BirdEventSink() = default;
    BirdEventSink(const BirdEventSink&) = delete;
    BirdEventSink& operator=(const BirdEventSink&) = delete;
    BirdEventSink(BirdEventSink&&) = delete;
    BirdEventSink& operator=(BirdEventSink&&) = delete;
    virtual ~BirdEventSink() = default;

    [[nodiscard]] virtual bool push(const BirdEvent& event) noexcept = 0;
    /// The output sample the next rendered block starts at.
    [[nodiscard]] virtual uint64_t position() const noexcept = 0;
};

enum class BirdElementKind
{
    Syllable,
    Noise,
    Beak
};

struct BirdElementName
{
    std::string name;
    BirdElementKind kind{BirdElementKind::Syllable};
    size_t index{0};
};

/// Everything a script defines while it loads. Element names share one name space across the three kinds.
struct BirdProgram
{
    static constexpr size_t kMaxNoises{16};
    static constexpr size_t kMaxBeaks{16};

    ParsedBird bird{};
    PreparedBird prepared{};
    SyllableLibrary syllables{};
    size_t syllableCount{0};
    std::array<NoiseSpec, kMaxNoises> noises{};
    size_t noiseCount{0};
    std::array<BeakSpec, kMaxBeaks> beaks{};
    size_t beakCount{0};
    std::vector<BirdElementName> names{};
};

/**
 * The birdsynth script API on top of LuaScriptEngineBase. DefineBird/DefineSyllable/DefineNoise/DefineBeak run while
 * a script loads (load(), message thread, may allocate) and build a BirdProgram, which becomes active when the load
 * succeeds. Sing/Noise/Beak run in callbacks on the audio thread: they read numbers from the optional mods table, push
 * one event into the sink and return the element's length in seconds (nil for an unknown name), also when the sink
 * refuses the event. Every event carries a seed drawn from a stream restarted by reseed(), as is math.random, so a
 * script renders the same for the same seed.
 */
class BirdScriptEngine : public LuaScriptEngineBase<BirdScriptEngine>
{
  public:
    // clang-format off
    static constexpr std::string_view kStubScript =
"-- Birdsynth script: define the bird and its calls at load time, sing them from callbacks.\n"
"DefineBird{ mass_kg = 0.1 }\n"
"\n"
"DefineSyllable(\"whistle\", {\n"
"    duration = 0.3, tonality = 0.8,\n"
"    pitch = { points = { { 0, 1.0 }, { 0.5, 1.2 }, { 1, 0.9 } }, curve = \"smooth\" },\n"
"})\n"
"\n"
"local timer = nil\n"
"\n"
"function OnStart()\n"
"    Sing(\"whistle\")\n"
"    timer = Timer.Every(1500, function()\n"
"        Sing(\"whistle\", { pitch_semitones = math.random(-2, 2) })\n"
"    end)\n"
"end\n"
"\n"
"function OnStop()\n"
"    if timer then\n"
"        Timer.Cancel(timer)\n"
"        timer = nil\n"
"    end\n"
"end\n";

    static constexpr std::string_view kBirdSkeletonHooks =
"-- Birdsynth script skeleton. See the README for every key of the tables below.\n"
"-- import \"birdtalk\" -- Sequence, Group, Repeat, Bouts, Play, StopPatterns\n"
"--\n"
"-- At load time (top level of the script):\n"
"--   DefineBird{ mass_kg = 0.5, syrinx = {...}, tract = {...}, beak = {...}, trim_db = 0 }\n"
"--   DefineSyllable(name, { duration = 0.2, pitch = ..., effort = ..., tonality = ... })\n"
"--   DefineNoise(name, { kind = \"hiss\", duration = 0.5 })\n"
"--   DefineBeak(name, { kind = \"clatter\", count = 12 })\n"
"-- In callbacks (OnStart, timers, MIDI); each returns the element length in seconds:\n"
"--   Sing(name, mods), Noise(name, mods), Beak(name, mods)\n"
"--   mods: delay (ms) or time (s on the Now() clock), pitch, pitch_semitones, effort,\n"
"--         duration, gain, gain_db, seed\n"
"DefineBird{ mass_kg = 0.1 }\n"
"\n";
    // clang-format on

    static const std::string kFullSkeletonScript;

    explicit BirdScriptEngine(float sampleRate, size_t poolBytes = 1024 * 1024);

    void attach(BirdEventSink* sink) noexcept
    {
        m_sink = sink;
    }

    void setSeed(const uint64_t seed) noexcept
    {
        m_seed = seed;
    }

    /// Restarts math.random and the event seeds from the seed.
    void reseed() noexcept;

    /// Compiles and runs source (message thread); on success its program replaces the active one.
    bool load(std::string_view source);

    /// True once after each successful load().
    [[nodiscard]] bool takeProgramChange() noexcept
    {
        return std::exchange(m_programChanged, false);
    }

    /// Body mass factor of the next load (bendBirdSpec); setBentBird() changes it for the active program.
    void setMassFactor(const float factor) noexcept
    {
        m_massFactor = factor;
    }

    [[nodiscard]] float massFactor() const noexcept
    {
        return m_massFactor;
    }

    /// Counts successful loads, so a bird prepared outside the caller's lock can tell it is stale.
    [[nodiscard]] uint64_t generation() const noexcept
    {
        return m_generation;
    }

    /// Replaces the active bird by one prepared for factor; the syllables and queued events stay.
    void setBentBird(float factor, const PreparedBird& prepared) noexcept;

    /// True once after each setBentBird().
    [[nodiscard]] bool takeBirdChange() noexcept
    {
        return std::exchange(m_birdChanged, false);
    }

    [[nodiscard]] const BirdProgram& program() const noexcept
    {
        return *m_program;
    }

    [[nodiscard]] size_t droppedEvents() const noexcept
    {
        return m_dropped;
    }

  private:
    friend class LuaScriptEngineBase<BirdScriptEngine>;

    struct Occurrence
    {
        std::optional<double> timeS{};
        double delayMs{0.0};
        ElementModifiers mods{};
        std::optional<uint64_t> seed{};
    };

    void bindScriptFunctions() noexcept {}
    void bindDefinitions();
    void bindPlayback();
    void bindQueries();

    void requireLoading(std::string_view function) const;
    [[nodiscard]] BirdProgram& defining() noexcept
    {
        return *m_pending;
    }
    [[nodiscard]] const BirdProgram& active() const noexcept
    {
        return m_loading ? *m_pending : *m_program;
    }
    [[nodiscard]] BirdContext context() const noexcept;

    void define(std::string_view name, BirdElementKind kind, const sol::object& table);
    [[nodiscard]] const BirdElementName* find(std::string_view name) const noexcept;
    [[nodiscard]] static Occurrence readOccurrence(const sol::optional<sol::table>& mods) noexcept;
    [[nodiscard]] double lengthOf(const BirdElementName& element, const ElementModifiers& mods,
                                  uint64_t seed) const noexcept;
    [[nodiscard]] double timeFactorOf(const BirdElementName& element) const noexcept;
    [[nodiscard]] BirdElement elementOf(const BirdElementName& element) const noexcept;
    [[nodiscard]] sol::optional<double> push(BirdElementKind kind, std::string_view name,
                                             const sol::optional<sol::table>& mods);

    std::unique_ptr<BirdProgram> m_program{std::make_unique<BirdProgram>()};
    std::unique_ptr<BirdProgram> m_pending{std::make_unique<BirdProgram>()};
    float m_sampleRate;
    BirdContext m_context{};
    BirdEventSink* m_sink{nullptr};
    uint64_t m_seed{1};
    AbacDsp::Random m_eventRandom{1};
    sol::protected_function m_randomSeedFn{};
    size_t m_dropped{0};
    uint64_t m_generation{0};
    float m_massFactor{1.f};
    bool m_loading{false};
    bool m_programChanged{false};
    bool m_birdChanged{false};
};

inline const std::string BirdScriptEngine::kFullSkeletonScript =
    std::string(kBirdSkeletonHooks) + std::string(kCommonSkeletonScript);

inline BirdScriptEngine::BirdScriptEngine(const float sampleRate, const size_t poolBytes)
    : LuaScriptEngineBase<BirdScriptEngine>(poolBytes)
    , m_sampleRate{sampleRate}
{
    setSampleRate(sampleRate);
    m_randomSeedFn = m_lua["math"]["randomseed"];
    bindDefinitions();
    bindPlayback();
    bindQueries();
    m_context = context();
    load(kStubScript);
}

inline void BirdScriptEngine::reseed() noexcept
{
    m_eventRandom.seed(m_seed);
    if (m_randomSeedFn.valid())
    {
        static_cast<void>(m_randomSeedFn(static_cast<lua_Integer>(m_seed)));
    }
}

inline bool BirdScriptEngine::load(const std::string_view source)
{
    m_pending = std::make_unique<BirdProgram>();
    reseed();
    m_loading = true;
    const bool ok{loadScript(source)};
    m_loading = false;
    if (!ok)
    {
        return false;
    }
    m_pending->prepared =
        prepareBird(bendBirdSpec(m_pending->bird.spec, m_massFactor), m_pending->bird.pitchUnit, m_sampleRate);
    std::swap(m_program, m_pending);
    m_context = context();
    ++m_generation;
    m_programChanged = true;
    m_birdChanged = false;
    return true;
}

inline void BirdScriptEngine::setBentBird(const float factor, const PreparedBird& prepared) noexcept
{
    m_massFactor = factor;
    m_program->prepared = prepared;
    m_context = context();
    m_birdChanged = true;
}

inline BirdContext BirdScriptEngine::context() const noexcept
{
    const BirdProgram& program{active()};
    BirdContext ctx{};
    ctx.bird = m_loading ? resolveBird(bendBirdSpec(program.bird.spec, m_massFactor), program.bird.pitchUnit)
                         : program.prepared.params;
    ctx.timeUnit = program.bird.timeUnit;
    ctx.pitchUnit = program.bird.pitchUnit;
    ctx.outputRate = m_sampleRate;
    ctx.internalRate = m_sampleRate * static_cast<float>(BirdEngine::kOversampling);
    return ctx;
}

inline void BirdScriptEngine::requireLoading(const std::string_view function) const
{
    if (!m_loading)
    {
        throw BirdSpecError{std::format("{}: only at load time (top level of the script)", function)};
    }
}

inline void BirdScriptEngine::bindDefinitions()
{
    m_lua.set_function("DefineBird",
                       [this](const sol::object& table)
                       {
                           requireLoading("DefineBird");
                           defining().bird = parseBirdTable(table);
                       });
    m_lua.set_function("DefineSyllable", [this](const std::string_view name, const sol::object& table)
                       { define(name, BirdElementKind::Syllable, table); });
    m_lua.set_function("DefineNoise", [this](const std::string_view name, const sol::object& table)
                       { define(name, BirdElementKind::Noise, table); });
    m_lua.set_function("DefineBeak", [this](const std::string_view name, const sol::object& table)
                       { define(name, BirdElementKind::Beak, table); });
}

inline void BirdScriptEngine::define(const std::string_view name, const BirdElementKind kind, const sol::object& table)
{
    static constexpr auto kFunctions = std::to_array<std::string_view>({"DefineSyllable", "DefineNoise", "DefineBeak"});
    const std::string_view function{kFunctions[static_cast<size_t>(kind)]};
    requireLoading(function);
    BirdProgram& program{defining()};
    const std::string path{name};
    if (name.empty() || std::ranges::any_of(program.names, [name](const BirdElementName& n) { return n.name == name; }))
    {
        throw BirdSpecError{std::format("{}: the name '{}' is empty or already defined", function, name)};
    }
    const auto full = [&](const size_t count, const size_t capacity)
    {
        if (count >= capacity)
        {
            throw BirdSpecError{std::format("{}: at most {} of this kind", function, capacity)};
        }
    };
    size_t index{0};
    switch (kind)
    {
        case BirdElementKind::Syllable:
            full(program.syllableCount, program.syllables.size());
            program.syllables[program.syllableCount] = parseSyllableTable(table, path);
            index = program.syllableCount++;
            break;
        case BirdElementKind::Noise:
            full(program.noiseCount, program.noises.size());
            program.noises[program.noiseCount] = parseNoiseTable(table, path);
            index = program.noiseCount++;
            break;
        case BirdElementKind::Beak:
            full(program.beakCount, program.beaks.size());
            program.beaks[program.beakCount] = parseBeakTable(table, path);
            index = program.beakCount++;
            break;
    }
    program.names.push_back({std::string{name}, kind, index});
}

inline const BirdElementName* BirdScriptEngine::find(const std::string_view name) const noexcept
{
    const auto& names = active().names;
    const auto found = std::ranges::find_if(names, [name](const BirdElementName& n) { return n.name == name; });
    return found == names.end() ? nullptr : &*found;
}

inline BirdScriptEngine::Occurrence BirdScriptEngine::readOccurrence(const sol::optional<sol::table>& mods) noexcept
{
    Occurrence o{};
    if (!mods)
    {
        return o;
    }
    const sol::table& m{*mods};
    const double pitch{m.get_or("pitch", 1.0) * std::exp2(m.get_or("pitch_semitones", 0.0) / 12.0)};
    o.mods.pitchMult = static_cast<float>(pitch);
    o.mods.effortMult = static_cast<float>(std::max(m.get_or("effort", 1.0), 0.0));
    o.mods.durationMult = static_cast<float>(std::max(m.get_or("duration", 1.0), 0.0));
    o.mods.gain = static_cast<float>(m.get_or("gain", 1.0) * std::pow(10.0, m.get_or("gain_db", 0.0) / 20.0));
    o.delayMs = std::max(m.get_or("delay", 0.0), 0.0);
    if (const auto time = m.get<sol::optional<double>>("time"))
    {
        o.timeS = *time;
    }
    if (const auto seed = m.get<sol::optional<lua_Integer>>("seed"))
    {
        o.seed = static_cast<uint64_t>(*seed);
    }
    return o;
}

inline double BirdScriptEngine::timeFactorOf(const BirdElementName& element) const noexcept
{
    const BirdProgram& program{active()};
    const BirdContext ctx{m_loading ? context() : m_context};
    switch (element.kind)
    {
        case BirdElementKind::Syllable:
            return ctx.timeFactor(program.syllables[element.index].timeUnit);
        case BirdElementKind::Noise:
            return ctx.timeFactor(program.noises[element.index].timeUnit);
        case BirdElementKind::Beak:
            return ctx.timeFactor(program.beaks[element.index].timeUnit);
    }
    return 1.0;
}

inline double BirdScriptEngine::lengthOf(const BirdElementName& element, const ElementModifiers& mods,
                                         const uint64_t seed) const noexcept
{
    const BirdProgram& program{active()};
    const BirdContext ctx{m_loading ? context() : m_context};
    const double durationMult{mods.durationMult};
    switch (element.kind)
    {
        case BirdElementKind::Syllable:
            return program.syllables[element.index].duration * timeFactorOf(element) * durationMult;
        case BirdElementKind::Noise:
            return program.noises[element.index].duration * timeFactorOf(element) * durationMult;
        case BirdElementKind::Beak:
            return beakTrainSeconds(program.beaks[element.index], ctx, mods, seed) + 0.02 * ctx.bird.timeScale;
    }
    return 0.0;
}

inline BirdElement BirdScriptEngine::elementOf(const BirdElementName& element) const noexcept
{
    const BirdProgram& program{active()};
    switch (element.kind)
    {
        case BirdElementKind::Noise:
            return program.noises[element.index];
        case BirdElementKind::Beak:
            return program.beaks[element.index];
        case BirdElementKind::Syllable:
            break;
    }
    return SyllableRef{element.index};
}

inline sol::optional<double> BirdScriptEngine::push(const BirdElementKind kind, const std::string_view name,
                                                    const sol::optional<sol::table>& mods)
{
    if (m_loading)
    {
        throw BirdSpecError{"Sing, Noise and Beak work in callbacks (OnStart, timers, MIDI), not while loading"};
    }
    const BirdElementName* element{find(name)};
    if (element == nullptr || element->kind != kind)
    {
        return sol::nullopt;
    }
    const Occurrence o{readOccurrence(mods)};
    const uint64_t now{m_sink != nullptr ? m_sink->position() : 0};
    const double rate{m_sampleRate};
    const uint64_t start{o.timeS ? static_cast<uint64_t>(std::llround(std::max(*o.timeS, 0.0) * rate))
                                 : now + static_cast<uint64_t>(std::llround(o.delayMs * rate / 1000.0))};
    const uint64_t seed{o.seed.value_or(m_eventRandom.next())};
    const BirdEvent event{start, elementOf(*element), o.mods, seed};
    if (m_sink == nullptr || !m_sink->push(event))
    {
        ++m_dropped;
    }
    return lengthOf(*element, o.mods, seed);
}

inline void BirdScriptEngine::bindPlayback()
{
    m_lua.set_function("Sing", [this](const std::string_view name, const sol::optional<sol::table>& mods)
                       { return push(BirdElementKind::Syllable, name, mods); });
    m_lua.set_function("Noise", [this](const std::string_view name, const sol::optional<sol::table>& mods)
                       { return push(BirdElementKind::Noise, name, mods); });
    m_lua.set_function("Beak", [this](const std::string_view name, const sol::optional<sol::table>& mods)
                       { return push(BirdElementKind::Beak, name, mods); });
}

inline void BirdScriptEngine::bindQueries()
{
    m_lua.set_function(
        "Length",
        [this](const std::string_view name, const sol::optional<sol::table>& mods) -> sol::optional<double>
        {
            const BirdElementName* element{find(name)};
            if (element == nullptr)
            {
                return sol::nullopt;
            }
            const Occurrence o{readOccurrence(mods)};
            return lengthOf(*element, o.mods, o.seed.value_or(0));
        });
    m_lua.set_function("ElementTimeFactor",
                       [this](const std::string_view name) -> sol::optional<double>
                       {
                           const BirdElementName* element{find(name)};
                           return element != nullptr ? sol::optional<double>{timeFactorOf(*element)} : sol::nullopt;
                       });
    m_lua.set_function("BirdTimeFactor",
                       [this](const sol::optional<std::string_view> unit)
                       {
                           const BirdContext ctx{m_loading ? context() : m_context};
                           if (!unit)
                           {
                               return static_cast<double>(ctx.timeFactor(std::nullopt));
                           }
                           if (*unit != "relative" && *unit != "s")
                           {
                               throw BirdSpecError{
                                   std::format("BirdTimeFactor: unit must be relative or s, got '{}'", *unit)};
                           }
                           return *unit == "s" ? 1.0 : static_cast<double>(ctx.bird.timeScale);
                       });
    m_lua.set_function("BirdTimeScale",
                       [this] { return static_cast<double>((m_loading ? context() : m_context).bird.timeScale); });
    m_lua.set_function("BirdBaseFrequency", [this]
                       { return static_cast<double>((m_loading ? context() : m_context).bird.baseFrequencyHz); });
    m_lua.set_function("Now",
                       [this]
                       {
                           const uint64_t position{m_sink != nullptr ? m_sink->position() : 0};
                           return static_cast<double>(position) / static_cast<double>(m_sampleRate);
                       });
    m_lua.set_function("ScriptLoading", [this] { return m_loading; });
}
