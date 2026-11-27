#pragma once

#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

using json = nlohmann::json;

// clang-format off
struct PatchParameters
{
    enum class Id : int
    {
        playStop   , // switch
        seed       , // dial
        massFactor , // dial
        distance   , // dial
        environment, // drop
        reverbMix  , // dial
        reverbSize , // dial
        reverbDecay, // dial
        reverbTone , // dial
        pan        , // dial
        vol        , // dial
        luaParam1  , // dial
        luaParam2  , // dial
        luaParam3  , // dial
        luaParam4  , // dial
        luaParam5  , // dial
        luaParam6  , // dial
        luaParam7  , // dial
        luaParam8  , // dial
        script      // script
    };
bool playStop{false};
float seed{1.0f};
float massFactor{1.0f};
float distance{10.0f};
size_t environment{2};
float reverbMix{30.0f};
float reverbSize{1.0f};
float reverbDecay{1.0f};
float reverbTone{0.0f};
float pan{0.0f};
float vol{0.0f};
float luaParam1{0.0f};
float luaParam2{0.0f};
float luaParam3{0.0f};
float luaParam4{0.0f};
float luaParam5{0.0f};
float luaParam6{0.0f};
float luaParam7{0.0f};
float luaParam8{0.0f};
std::string script{};


    static constexpr auto paramNames = std::to_array<std::string_view>({
        "playStop",
"seed",
"massFactor",
"distance",
"environment",
"reverbMix",
"reverbSize",
"reverbDecay",
"reverbTone",
"pan",
"vol",
"luaParam1",
"luaParam2",
"luaParam3",
"luaParam4",
"luaParam5",
"luaParam6",
"luaParam7",
"luaParam8"
    });
//        "onOff", "patch", "input", "modulationDepth", "mix", "density", "threshold", "knee"});

    static size_t count()
    {
        return paramNames.size();
    }

    template<Id ParamId>
    [[nodiscard]] const auto& get() const
    {
        return const_cast<std::remove_const_t<decltype(std::as_const(*this).get<ParamId>())>&>(
            std::as_const(*this).get<ParamId>());
    }

    template<Id ParamId>
    auto& get()
    {
        if constexpr (ParamId == Id::playStop) return playStop;
        else if constexpr (ParamId == Id::seed) return seed;
        else if constexpr (ParamId == Id::massFactor) return massFactor;
        else if constexpr (ParamId == Id::distance) return distance;
        else if constexpr (ParamId == Id::environment) return environment;
        else if constexpr (ParamId == Id::reverbMix) return reverbMix;
        else if constexpr (ParamId == Id::reverbSize) return reverbSize;
        else if constexpr (ParamId == Id::reverbDecay) return reverbDecay;
        else if constexpr (ParamId == Id::reverbTone) return reverbTone;
        else if constexpr (ParamId == Id::pan) return pan;
        else if constexpr (ParamId == Id::vol) return vol;
        else if constexpr (ParamId == Id::luaParam1) return luaParam1;
        else if constexpr (ParamId == Id::luaParam2) return luaParam2;
        else if constexpr (ParamId == Id::luaParam3) return luaParam3;
        else if constexpr (ParamId == Id::luaParam4) return luaParam4;
        else if constexpr (ParamId == Id::luaParam5) return luaParam5;
        else if constexpr (ParamId == Id::luaParam6) return luaParam6;
        else if constexpr (ParamId == Id::luaParam7) return luaParam7;
        else if constexpr (ParamId == Id::luaParam8) return luaParam8;
        else if constexpr (ParamId == Id::script) return script;

    }

    static constexpr std::string_view getName(const Id id)
    {
        return paramNames[static_cast<size_t>(id)];
    }

    void updateById(const Id id, const float value)
    {
        switch (id)
        {
 case Id::playStop: if (!isEqual(get<Id::playStop>(), value)) {get<Id::playStop>() = static_cast<bool>(value) ;m_modified = true;}
break;
 case Id::seed: if (!isEqual(get<Id::seed>(), value)) {get<Id::seed>() = value;m_modified = true;}
break;
 case Id::massFactor: if (!isEqual(get<Id::massFactor>(), value)) {get<Id::massFactor>() = value;m_modified = true;}
break;
 case Id::distance: if (!isEqual(get<Id::distance>(), value)) {get<Id::distance>() = value;m_modified = true;}
break;
 case Id::environment: if (!isEqual(get<Id::environment>(), value)) {get<Id::environment>() = static_cast<size_t>(value) ;m_modified = true;}
break;
 case Id::reverbMix: if (!isEqual(get<Id::reverbMix>(), value)) {get<Id::reverbMix>() = value;m_modified = true;}
break;
 case Id::reverbSize: if (!isEqual(get<Id::reverbSize>(), value)) {get<Id::reverbSize>() = value;m_modified = true;}
break;
 case Id::reverbDecay: if (!isEqual(get<Id::reverbDecay>(), value)) {get<Id::reverbDecay>() = value;m_modified = true;}
break;
 case Id::reverbTone: if (!isEqual(get<Id::reverbTone>(), value)) {get<Id::reverbTone>() = value;m_modified = true;}
break;
 case Id::pan: if (!isEqual(get<Id::pan>(), value)) {get<Id::pan>() = value;m_modified = true;}
break;
 case Id::vol: if (!isEqual(get<Id::vol>(), value)) {get<Id::vol>() = value;m_modified = true;}
break;
 case Id::luaParam1: if (!isEqual(get<Id::luaParam1>(), value)) {get<Id::luaParam1>() = value;m_modified = true;}
break;
 case Id::luaParam2: if (!isEqual(get<Id::luaParam2>(), value)) {get<Id::luaParam2>() = value;m_modified = true;}
break;
 case Id::luaParam3: if (!isEqual(get<Id::luaParam3>(), value)) {get<Id::luaParam3>() = value;m_modified = true;}
break;
 case Id::luaParam4: if (!isEqual(get<Id::luaParam4>(), value)) {get<Id::luaParam4>() = value;m_modified = true;}
break;
 case Id::luaParam5: if (!isEqual(get<Id::luaParam5>(), value)) {get<Id::luaParam5>() = value;m_modified = true;}
break;
 case Id::luaParam6: if (!isEqual(get<Id::luaParam6>(), value)) {get<Id::luaParam6>() = value;m_modified = true;}
break;
 case Id::luaParam7: if (!isEqual(get<Id::luaParam7>(), value)) {get<Id::luaParam7>() = value;m_modified = true;}
break;
 case Id::luaParam8: if (!isEqual(get<Id::luaParam8>(), value)) {get<Id::luaParam8>() = value;m_modified = true;}
break;
 case Id::script: break;

            default:
                break;
        }
    }

void updateScript(const std::string& value) { if (script != value) { script = value; m_modified = true; } }


    [[nodiscard]] bool isModified() const
    {
        return m_modified;
    }

    void clearModified()
    {
        m_modified = false;
    }

private:
    static bool isEqual(const float a, const float b)
    {
        return std::abs(a - b) < 1E-6f;
    }
    static bool isEqual(const int a, const float b)
    {
        return a == static_cast<int>(round(b));
    }
    static bool isEqual(const size_t a, const float b)
    {
        return a == static_cast<size_t>(round(b));
    }
    static bool isEqual(const bool a, const float b)
    {
        return a == static_cast<int>(round(b));
    }
    bool m_modified = false;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    PatchParameters,
        playStop   , // switch
        seed       , // dial
        massFactor , // dial
        distance   , // dial
        environment, // drop
        reverbMix  , // dial
        reverbSize , // dial
        reverbDecay, // dial
        reverbTone , // dial
        pan        , // dial
        vol        , // dial
        luaParam1  , // dial
        luaParam2  , // dial
        luaParam3  , // dial
        luaParam4  , // dial
        luaParam5  , // dial
        luaParam6  , // dial
        luaParam7  , // dial
        luaParam8  , // dial
        script      // script
)
