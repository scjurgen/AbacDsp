#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "impl/BirdScriptEngine.h"

/// Records what a script sings; position() is the test's clock.
class RecordingSink final : public BirdEventSink
{
  public:
    RecordingSink()
    {
        events.reserve(4096);
    }

    [[nodiscard]] bool push(const BirdEvent& event) noexcept override
    {
        if (events.size() >= capacity)
        {
            return false;
        }
        events.push_back(event);
        return true;
    }

    [[nodiscard]] uint64_t position() const noexcept override
    {
        return now;
    }

    std::vector<BirdEvent> events;
    size_t capacity{4096};
    uint64_t now{0};
};

[[nodiscard]] inline std::optional<std::string> readTextFile(const std::filesystem::path& path)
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

/// Resolves imports from the example's base-scripts folder.
[[nodiscard]] inline ImportLookup baseScriptImport(const std::string_view name)
{
    const auto path = std::filesystem::path{BIRDSYNTH_BASE_SCRIPTS_DIR} / std::format("{}.lua", name);
    return {readTextFile(path), path.string()};
}
