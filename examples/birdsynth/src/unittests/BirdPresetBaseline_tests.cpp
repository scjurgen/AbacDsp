#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

#include "BirdPresetBaseline.h"

using namespace BirdBaseline;

namespace
{
[[nodiscard]] std::vector<std::string> presetNames()
{
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator{BIRDSYNTH_BASE_SCRIPTS_DIR})
    {
        if (entry.path().extension() == ".lua" && entry.path().stem() != "birdtalk")
        {
            names.push_back(entry.path().stem().string());
        }
    }
    std::ranges::sort(names);
    return names;
}

[[nodiscard]] std::string scriptOf(const std::string_view name)
{
    return readTextFile(std::filesystem::path{BIRDSYNTH_BASE_SCRIPTS_DIR} / std::format("{}.lua", name)).value_or("");
}

[[nodiscard]] bool updating()
{
    const char* value = std::getenv("BIRDSYNTH_UPDATE_BASELINE");
    return value != nullptr && std::string_view{value} == "1";
}

[[nodiscard]] std::string joined(const std::vector<std::string>& lines)
{
    std::string text;
    for (const auto& line : lines)
    {
        text += "\n  " + line;
    }
    return text;
}

/// The script with its trim_db raised by 1 dB; empty when it has none.
[[nodiscard]] std::string withLouderTrim(const std::string& script)
{
    constexpr std::string_view kKey{"trim_db = "};
    const auto at = script.find(kKey);
    if (at == std::string::npos)
    {
        return {};
    }
    const auto start = at + kKey.size();
    const auto end = script.find_first_of(",\n }", start);
    const float trim{std::stof(script.substr(start, end - start))};
    return script.substr(0, start) + std::format("{}", trim + 1.f) + script.substr(end);
}
} // namespace

TEST(BirdPresetBaselineTest, PresetsMatchTheBaseline)
{
    Baseline actual;
    for (const auto& name : presetNames())
    {
        const auto mono = render(scriptOf(name));
        ASSERT_FALSE(mono.empty()) << name << " does not load";
        actual[name] = extract(mono);
    }
    const std::filesystem::path file{BIRDSYNTH_BASELINE_FILE};
    if (updating())
    {
        std::filesystem::create_directories(file.parent_path());
        std::ofstream{file} << toText(actual);
        GTEST_SKIP() << "baseline written to " << file;
    }
    const auto expected = parse(readTextFile(file).value_or(""));
    ASSERT_TRUE(expected.has_value()) << "unreadable baseline " << file;
    ASSERT_FALSE(expected->empty()) << "no baseline at " << file << ", run with BIRDSYNTH_UPDATE_BASELINE=1";
    for (const auto& [name, features] : actual)
    {
        const auto found = expected->find(name);
        ASSERT_NE(found, expected->end()) << name << " is not in the baseline";
        const auto diffs = differences(features, found->second);
        EXPECT_TRUE(diffs.empty()) << name << joined(diffs);
    }
    EXPECT_EQ(actual.size(), expected->size()) << "the baseline has presets that no longer exist";
}

TEST(BirdPresetBaselineTest, SnapshotRoundTrips)
{
    Features f{};
    f.peakDb = -6.0123f;
    f.bandDb = {-80.f, -70.5f, -60.25f, -50.f, -40.f, -30.f, -20.f, -10.f};
    f.elements = {{0.015f, 0.42f, -20.5f, 1234.56f}, {0.8f, 0.43f, -21.f, 1500.f}};
    const auto parsed = parse(toText(Baseline{{"crow-caw", f}, {"tiny-chip", Features{}}}));
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 2u);
    const auto& back = parsed->at("crow-caw");
    EXPECT_TRUE(differences(back, f).empty()) << joined(differences(back, f));
    EXPECT_NEAR(back.peakDb, f.peakDb, 1e-4f);
    ASSERT_EQ(back.elements.size(), 2u);
    EXPECT_NEAR(back.elements[0].centroidHz, 1234.56f, 0.01f);
    EXPECT_TRUE(parsed->at("tiny-chip").elements.empty());
}

TEST(BirdPresetBaselineTest, MalformedSnapshotIsRejected)
{
    EXPECT_FALSE(parse("peak_db -6\n").has_value());
    EXPECT_FALSE(parse("preset a\nelement 0.1 x\n").has_value());
    EXPECT_FALSE(parse("preset a\nunknown 1\n").has_value());
}

TEST(BirdPresetBaselineTest, ChangedTrimFailsTheComparison)
{
    const auto script = scriptOf("crow-caw");
    const auto louder = withLouderTrim(script);
    ASSERT_FALSE(louder.empty());
    const auto diffs = differences(extract(render(louder)), extract(render(script)));
    ASSERT_FALSE(diffs.empty());
    EXPECT_TRUE(std::ranges::any_of(diffs, [](const std::string& d) { return d.starts_with("peak dB"); }))
        << joined(diffs);
}
