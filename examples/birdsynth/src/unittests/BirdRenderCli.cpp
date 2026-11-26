// Headless render of a birdsynth Lua script through BirdPlayer, the path the plugin uses.
// BirdRenderCli <script.lua> <seconds> <out.wav> [--seed N] [--environment none|open|forest|reed_bed|cave]
//               [--distance M] [--mix X] [--pan P] [--channels 1|2] [--normalize-dbfs DB] [--base-scripts DIR]

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <numbers>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "AudioFile/SaveWav.h"

#include "impl/BirdPlayer.h"

namespace
{
constexpr float kSampleRate{48000.f};
constexpr size_t kBlockSize{16};

struct Options
{
    std::string script;
    double seconds{0.0};
    std::string output;
    uint64_t seed{1};
    BirdEnvironment environment{BirdEnvironment::None};
    float distanceM{0.f};
    float mix{0.25f};
    float pan{0.f};
    int channels{1};
    std::optional<float> normalizeDbfs{};
    std::string baseScripts{BIRDSYNTH_BASE_SCRIPTS_DIR};
};

[[nodiscard]] std::optional<double> parseNumber(const std::string_view text)
{
    double value{0.0};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size() ? std::optional{value} : std::nullopt;
}

[[nodiscard]] std::optional<BirdEnvironment> parseEnvironment(const std::string_view name)
{
    constexpr auto kNames = std::to_array<std::string_view>({"none", "open", "forest", "reed_bed", "cave"});
    const auto found = std::ranges::find(kNames, name);
    return found == kNames.end() ? std::nullopt : std::optional{static_cast<BirdEnvironment>(found - kNames.begin())};
}

[[nodiscard]] bool applyOption(Options& o, const std::string_view key, const std::string_view value)
{
    const auto number = parseNumber(value);
    if (key == "--environment")
    {
        const auto environment = parseEnvironment(value);
        o.environment = environment.value_or(o.environment);
        return environment.has_value();
    }
    if (key == "--base-scripts")
    {
        o.baseScripts = value;
        return true;
    }
    if (!number)
    {
        return false;
    }
    if (key == "--seed")
    {
        o.seed = static_cast<uint64_t>(*number);
    }
    else if (key == "--distance")
    {
        o.distanceM = static_cast<float>(*number);
    }
    else if (key == "--mix")
    {
        o.mix = static_cast<float>(*number);
    }
    else if (key == "--pan")
    {
        o.pan = static_cast<float>(*number);
    }
    else if (key == "--channels")
    {
        o.channels = *number == 2.0 ? 2 : 1;
    }
    else if (key == "--normalize-dbfs")
    {
        o.normalizeDbfs = static_cast<float>(*number);
    }
    else
    {
        return false;
    }
    return true;
}

[[nodiscard]] std::optional<Options> parseOptions(const std::span<char*> args)
{
    if (args.size() < 4 || (args.size() - 4) % 2 != 0)
    {
        return std::nullopt;
    }
    Options o{};
    o.script = args[1];
    o.output = args[3];
    const auto seconds = parseNumber(args[2]);
    if (!seconds || *seconds <= 0.0)
    {
        return std::nullopt;
    }
    o.seconds = *seconds;
    for (size_t i = 4; i < args.size(); i += 2)
    {
        if (!applyOption(o, args[i], args[i + 1]))
        {
            std::cerr << std::format("invalid option {} {}\n", args[i], args[i + 1]);
            return std::nullopt;
        }
    }
    return o;
}

[[nodiscard]] std::optional<std::string> readFile(const std::filesystem::path& path)
{
    std::ifstream file{path};
    if (!file)
    {
        return std::nullopt;
    }
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

[[nodiscard]] BirdScriptEngine::ImportResolver resolverFor(const std::filesystem::path& dir)
{
    return [dir](const std::string_view name) -> ImportLookup
    {
        const auto path = dir / std::format("{}.lua", name);
        if (auto source = readFile(path))
        {
            return {std::move(source), {}};
        }
        return {std::nullopt, std::format("looked in {}", path.string())};
    };
}

struct Render
{
    std::vector<float> left;
    std::vector<float> right;
};

[[nodiscard]] Render render(BirdPlayer& player, const double seconds)
{
    Render out{};
    const auto total = static_cast<size_t>(std::llround(seconds * kSampleRate));
    out.left.resize(total);
    out.right.resize(total);
    player.start();
    for (size_t offset = 0; offset < total; offset += kBlockSize)
    {
        const size_t n{std::min(kBlockSize, total - offset)};
        player.processBlock(std::span{out.left}.subspan(offset, n), std::span{out.right}.subspan(offset, n));
    }
    return out;
}

[[nodiscard]] float peakOf(const Render& r)
{
    const auto absMax = [](const std::vector<float>& v)
    { return v.empty() ? 0.f : std::abs(std::ranges::max(v, {}, [](const float x) { return std::abs(x); })); };
    return std::max(absMax(r.left), absMax(r.right));
}

void scale(Render& r, const float gain)
{
    std::ranges::transform(r.left, r.left.begin(), [gain](const float x) { return gain * x; });
    std::ranges::transform(r.right, r.right.begin(), [gain](const float x) { return gain * x; });
}

void save(const Options& o, const Render& r)
{
    if (o.channels == 2)
    {
        AudioUtility::SaveWav::saveStereoAs(o.output, r.left, r.right, kSampleRate);
        return;
    }
    std::vector<float> mono(r.left.size());
    std::ranges::transform(r.left, r.right, mono.begin(),
                           [](const float a, const float b) { return (a + b) / std::numbers::sqrt2_v<float>; });
    AudioUtility::SaveWav::saveMonoAs(o.output, mono, kSampleRate);
}
} // namespace

int main(int argc, char** argv)
{
    const auto options = parseOptions(std::span{argv, static_cast<size_t>(argc)});
    if (!options)
    {
        std::cerr << "usage: BirdRenderCli <script.lua> <seconds> <out.wav> [--seed N] [--environment "
                     "none|open|forest|reed_bed|cave] [--distance M] [--mix X] [--pan P] [--channels 1|2] "
                     "[--normalize-dbfs DB] [--base-scripts DIR]\n";
        return 2;
    }
    const auto source = readFile(options->script);
    if (!source)
    {
        std::cerr << std::format("cannot read {}\n", options->script);
        return 1;
    }
    BirdPlayer player{kSampleRate, kBlockSize, options->seed};
    player.setSeed(options->seed);
    player.setImportResolver(resolverFor(options->baseScripts));
    if (!player.setScript(*source))
    {
        std::cerr << std::format("script error: {}\n", player.script().lastError());
        return 1;
    }
    player.engine().setEnvironment(options->environment);
    player.engine().setReverbMix(options->mix);
    player.engine().setDistance(options->distanceM);
    player.engine().setPan(options->pan);
    Render out = render(player, options->seconds);
    const float peak{peakOf(out)};
    if (options->normalizeDbfs && peak > 0.f)
    {
        scale(out, std::pow(10.f, *options->normalizeDbfs / 20.f) / peak);
    }
    save(*options, out);
    std::cout << std::format("{}: {:.2f} s, peak {:.1f} dBFS before normalizing, {} dropped events\n", options->output,
                             options->seconds, 20.f * std::log10(std::max(peak, 1e-12f)),
                             player.script().droppedEvents());
    if (player.script().hasError())
    {
        std::cerr << std::format("script error while playing: {}\n", player.script().lastError());
        return 1;
    }
    return 0;
}
