// Renders the crow-caw timeline exported from the Python reference (compare_engine.py export) through BirdEngine,
// and measures the CPU load of the engine with four overlapping syllables plus percussion and noise.
// Usage: EngineExplore <events-file> <output-dir>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "BirdEngine.h"
#include "CrowPreset.h"

namespace
{
constexpr float kFs{48000.f};
constexpr size_t kBlock{512};

[[nodiscard]] std::unique_ptr<BirdEngine> crowEngine()
{
    auto engine = std::make_unique<BirdEngine>(kFs, kBlock, 16);
    engine->setBird(prepareBird(crowBird(), BirdUnit::Relative, kFs));
    engine->setSyllable(0, cawSyllable());
    return engine;
}

void render(BirdEngine& engine, const size_t samples, std::vector<float>& mono)
{
    std::vector<float> left(kBlock);
    std::vector<float> right(kBlock);
    for (size_t done = 0; done < samples; done += kBlock)
    {
        engine.processBlock(left, right);
        for (const float v : left)
        {
            mono.push_back(v * std::sqrt(2.f));
        }
    }
}

void renderTimeline(const std::string& eventsPath, const std::string& outPath)
{
    auto engine = crowEngine();
    std::ifstream in{eventsPath};
    double start{0.0};
    double end{0.0};
    ElementModifiers mods{};
    while (in >> start >> mods.pitchMult >> mods.effortMult >> mods.durationMult >> mods.gain)
    {
        static_cast<void>(engine->push({static_cast<uint64_t>(std::lround(start * kFs)), SyllableRef{0}, mods}));
        end = std::max(end, start + 0.24 * static_cast<double>(engine->bird().timeScale * mods.durationMult));
    }
    std::vector<float> mono;
    render(*engine, static_cast<size_t>((end + 1.0) * kFs), mono);
    std::ofstream out{outPath, std::ios::binary};
    out.write(reinterpret_cast<const char*>(mono.data()), static_cast<std::streamsize>(mono.size() * sizeof(float)));
}

// Four caws always overlapping (a new one every 0.12 s), a clatter every second and a hiss every 0.7 s.
void measureLoad()
{
    auto engine = crowEngine();
    engine->setEnvironment(BirdEnvironment::Forest);
    engine->setDistance(40.f);
    BeakSpec clatter{};
    clatter.kind = BeakKind::Clatter;
    NoiseSpec hiss{};
    hiss.duration = 0.3f;
    constexpr float seconds{10.f};
    std::vector<float> left(kBlock);
    std::vector<float> right(kBlock);
    const auto begin = std::chrono::steady_clock::now();
    for (size_t done = 0; done < static_cast<size_t>(seconds * kFs); done += kBlock)
    {
        const uint64_t now{engine->position()};
        for (uint64_t t = now; t < now + kBlock; ++t)
        {
            if (t % 5760 == 0)
            {
                static_cast<void>(engine->push({t, SyllableRef{0}, {}}));
            }
            if (t % 48000 == 100)
            {
                static_cast<void>(engine->push({t, clatter, {}}));
            }
            if (t % 33600 == 200)
            {
                static_cast<void>(engine->push({t, hiss, {}}));
            }
        }
        engine->processBlock(left, right);
    }
    const double elapsed{std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count()};
    std::printf("load: %.1f s rendered in %.2f s, %.1f %% of one core at 48 kHz\n", seconds, elapsed,
                100.0 * elapsed / static_cast<double>(seconds));
}
}

int main(const int argc, char** argv)
{
    if (argc != 3)
    {
        std::fprintf(stderr, "usage: %s <events-file> <output-dir>\n", argv[0]);
        return 2;
    }
    renderTimeline(argv[1], std::string{argv[2]} + "/engine_crow.f32");
    measureLoad();
    return 0;
}
