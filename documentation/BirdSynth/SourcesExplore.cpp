// Renders birdsynth sources and percussion as raw float32 files for the comparison with the Python reference
// (compare_sources.py): three syllables without noise (sample by sample), and 20 renders each of noisy elements
// (by spectrum; 200 for the single clap). Usage: SourcesExplore <output-dir>

#include <array>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "BeakPercussion.h"
#include "BirdSources.h"

namespace
{
constexpr float kFs{192000.f};
constexpr int kRuns{20};

[[nodiscard]] BirdCurve curve(const std::vector<CurvePoint>& points, const CurveShape shape = CurveShape::Linear)
{
    return BirdCurve::create(points, shape).value_or(BirdCurve{});
}

[[nodiscard]] BirdContext context(const float massKg, const AbacDsp::SyrinxSource source, const float turbulence,
                                  const float roughness, const float roughnessBandwidth, const bool crowBeak = false)
{
    BirdSpec spec{};
    if (crowBeak)
    {
        spec.beak.gape = 1.f;
        spec.beak.gapeTracksPitch = false;
        spec.beak.radiation = 1.f;
    }
    spec.massKg = massKg;
    spec.syrinx.source = source;
    spec.syrinx.turbulence = turbulence;
    spec.syrinx.roughness = roughness;
    spec.syrinx.roughnessBandwidth = roughnessBandwidth;
    BirdContext ctx{};
    ctx.bird = resolveBird(spec);
    ctx.internalRate = kFs;
    return ctx;
}

[[nodiscard]] SyllableSpec caw()
{
    SyllableSpec s{};
    s.duration = 0.24f;
    s.common.tonality = BirdCurve{0.15f};
    s.common.effort = curve({{0.f, 0.f}, {0.08f, 1.f}, {0.5f, 0.95f}, {0.85f, 0.7f}, {1.f, 0.f}}, CurveShape::Smooth);
    s.common.pitch = curve({{0.f, 0.29f}, {0.15f, 0.322f}, {0.35f, 0.318f}, {1.f, 0.25f}}, CurveShape::Smooth);
    return s;
}

[[nodiscard]] SyllableSpec amSyllable()
{
    SyllableSpec s{};
    s.duration = 0.2f;
    s.common.tonality = BirdCurve{0.8f};
    s.common.pitch = curve({{0.f, 0.88f}, {1.f, 0.84f}});
    s.common.am = ModulationSpec{28.f, 0.9f, ModShape::Sine, 0.f};
    return s;
}

[[nodiscard]] SyllableSpec twoHalves(const float turbulence)
{
    SyllableSpec s{};
    s.duration = 0.25f;
    s.turbulence = turbulence;
    VoiceSpec first{};
    first.pitch = curve({{0.f, 2.6f}, {0.3f, 1.6f}, {0.6f, 2.9f}, {1.f, 3.6f}}, CurveShape::Smooth);
    first.tonality = BirdCurve{0.55f};
    first.fm = ModulationSpec{35.f, 2.f, ModShape::Sine, 0.f};
    VoiceSpec second{};
    second.pitch = curve({{0.f, 1.4f}, {1.f, 1.9f}}, CurveShape::Exp);
    second.tonality = BirdCurve{0.35f};
    second.gainDb = -4.f;
    second.effort = curve({{0.f, 0.f}, {0.2f, 0.f}, {0.35f, 1.f}, {0.9f, 1.f}, {1.f, 0.f}});
    s.voices.push(first);
    s.voices.push(second);
    return s;
}

void writeRaw(const std::string& path, const std::vector<float>& x)
{
    std::ofstream out{path, std::ios::binary};
    out.write(reinterpret_cast<const char*>(x.data()), static_cast<std::streamsize>(x.size() * sizeof(float)));
}

void syllable(const std::string& dir, const std::string& name, const SyllableSpec& spec, const BirdContext& ctx,
              const int runs)
{
    const SyrinxPeaks peaks{kFs};
    std::vector<float> signal;
    std::vector<float> oec;
    std::vector<float> gape;
    for (int run = 0; run < runs; ++run)
    {
        SyllableSource source{kFs};
        source.start(spec, ctx, {}, peaks, static_cast<uint64_t>(run + 1));
        while (source.active())
        {
            const auto s = source.step();
            signal.push_back(s.signal);
            oec.push_back(s.oecHz);
            gape.push_back(s.gape);
        }
    }
    writeRaw(dir + "/src_" + name + ".f32", signal);
    if (runs == 1)
    {
        writeRaw(dir + "/src_" + name + "_oec.f32", oec);
        writeRaw(dir + "/src_" + name + "_gape.f32", gape);
    }
}

void hiss(const std::string& dir)
{
    const auto ctx = context(3.3f, AbacDsp::SyrinxSource::Position, 0.f, 0.f, 0.5f);
    NoiseSpec spec{};
    spec.kind = NoiseKind::Hiss;
    spec.duration = 0.45f;
    std::vector<float> signal;
    for (int run = 0; run < kRuns; ++run)
    {
        NoiseSource source{kFs};
        source.start(spec, ctx, {}, static_cast<uint64_t>(run + 1));
        while (source.active())
        {
            signal.push_back(source.step().signal);
        }
    }
    writeRaw(dir + "/src_hiss.f32", signal);
}

void beak(const std::string& dir, const std::string& name, const BeakSpec& spec, const BirdContext& ctx, const int runs)
{
    std::vector<float> signal;
    for (int run = 0; run < runs; ++run)
    {
        PercussionSlot slot{kFs};
        slot.start(spec, ctx, {}, static_cast<uint64_t>(run + 1));
        while (slot.active())
        {
            signal.push_back(slot.step());
        }
    }
    writeRaw(dir + "/src_" + name + ".f32", signal);
}
}

int main(const int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf(stderr, "usage: %s <output-dir>\n", argv[0]);
        return 2;
    }
    const std::string dir{argv[1]};
    const auto quietCrow = context(0.5f, AbacDsp::SyrinxSource::Velocity, 0.f, 0.f, 3.f, true);
    const auto quietSong = context(0.1f, AbacDsp::SyrinxSource::Position, 0.f, 0.f, 0.5f);
    syllable(dir, "caw", caw(), quietCrow, 1);
    syllable(dir, "am", amSyllable(), quietSong, 1);
    syllable(dir, "two", twoHalves(0.f), quietSong, 1);
    syllable(dir, "caw_noisy", caw(), context(0.5f, AbacDsp::SyrinxSource::Velocity, 0.03f, 0.06f, 3.f, true), kRuns);
    syllable(dir, "two_noisy", twoHalves(0.05f), quietSong, kRuns);
    hiss(dir);
    BeakSpec clap{};
    beak(dir, "clap", clap, context(0.5f, AbacDsp::SyrinxSource::Position, 0.f, 0.f, 0.5f), 10 * kRuns);
    BirdSpec stork{};
    stork.massKg = 3.5f;
    stork.beak.lengthM = 0.19f;
    stork.beak.modeHz = 1700.f;
    BirdContext storkContext{};
    storkContext.bird = resolveBird(stork);
    storkContext.internalRate = kFs;
    BeakSpec clatter{};
    clatter.kind = BeakKind::Clatter;
    clatter.timeUnit = BirdUnit::Absolute;
    clatter.count = 12;
    clatter.rateStartHz = 13.f;
    clatter.rateEndHz = 6.f;
    clatter.pouch = 0.3f;
    beak(dir, "clatter", clatter, storkContext, kRuns);
    std::printf("wrote source renders to %s\n", dir.c_str());
    return 0;
}
