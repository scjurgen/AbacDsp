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
        bass                , // dial
        mid                 , // dial
        treble              , // dial
        gain                , // dial
        level               , // dial
        bright              , // switch
        reverb              , // dial
        kick                , // switch
        spring              , // drop
        decay               , // dial
        dwell               , // dial
        tremoloSpeed        , // dial
        tremoloIntensity    , // dial
        tremoloOrganic      , // dial
        compressorThreshold , // dial
        compressorRatio     , // dial
        compressorAttack    , // dial
        compressorRelease   , // dial
        compressorMakeup    , // dial
        chorusSpeed         , // dial
        chorusDepth         , // dial
        slapTime            , // dial
        slapMix             , // dial
        slapSpread          , // dial
        delayLeft           , // dial
        delayRight          , // dial
        delayTone           , // dial
        delayMix            , // dial
        feedbackLeftToLeft  , // dial
        feedbackRightToLeft , // dial
        feedbackLeftToRight , // dial
        feedbackRightToRight, // dial
        cabinet             , // drop
        quality              // drop
    };
float bass{0.0f};
float mid{0.0f};
float treble{0.0f};
float gain{3.0f};
float level{0.0f};
bool bright{false};
float reverb{2.0f};
bool kick{false};
size_t spring{0};
float decay{3.4f};
float dwell{0.0f};
float tremoloSpeed{5.0f};
float tremoloIntensity{0.0f};
float tremoloOrganic{0.0f};
float compressorThreshold{0.0f};
float compressorRatio{1.0f};
float compressorAttack{20.0f};
float compressorRelease{100.0f};
float compressorMakeup{0.0f};
float chorusSpeed{5.0f};
float chorusDepth{0.0f};
float slapTime{0.0f};
float slapMix{0.0f};
float slapSpread{10.0f};
float delayLeft{320.0f};
float delayRight{480.0f};
float delayTone{6.0f};
float delayMix{0.0f};
float feedbackLeftToLeft{0.0f};
float feedbackRightToLeft{0.0f};
float feedbackLeftToRight{0.0f};
float feedbackRightToRight{0.0f};
size_t cabinet{0};
size_t quality{2};


    static constexpr auto paramNames = std::to_array<std::string_view>({
        "bass",
"mid",
"treble",
"gain",
"level",
"bright",
"reverb",
"kick",
"spring",
"decay",
"dwell",
"tremoloSpeed",
"tremoloIntensity",
"tremoloOrganic",
"compressorThreshold",
"compressorRatio",
"compressorAttack",
"compressorRelease",
"compressorMakeup",
"chorusSpeed",
"chorusDepth",
"slapTime",
"slapMix",
"slapSpread",
"delayLeft",
"delayRight",
"delayTone",
"delayMix",
"feedbackLeftToLeft",
"feedbackRightToLeft",
"feedbackLeftToRight",
"feedbackRightToRight",
"cabinet",
"quality"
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
        if constexpr (ParamId == Id::bass) return bass;
        else if constexpr (ParamId == Id::mid) return mid;
        else if constexpr (ParamId == Id::treble) return treble;
        else if constexpr (ParamId == Id::gain) return gain;
        else if constexpr (ParamId == Id::level) return level;
        else if constexpr (ParamId == Id::bright) return bright;
        else if constexpr (ParamId == Id::reverb) return reverb;
        else if constexpr (ParamId == Id::kick) return kick;
        else if constexpr (ParamId == Id::spring) return spring;
        else if constexpr (ParamId == Id::decay) return decay;
        else if constexpr (ParamId == Id::dwell) return dwell;
        else if constexpr (ParamId == Id::tremoloSpeed) return tremoloSpeed;
        else if constexpr (ParamId == Id::tremoloIntensity) return tremoloIntensity;
        else if constexpr (ParamId == Id::tremoloOrganic) return tremoloOrganic;
        else if constexpr (ParamId == Id::compressorThreshold) return compressorThreshold;
        else if constexpr (ParamId == Id::compressorRatio) return compressorRatio;
        else if constexpr (ParamId == Id::compressorAttack) return compressorAttack;
        else if constexpr (ParamId == Id::compressorRelease) return compressorRelease;
        else if constexpr (ParamId == Id::compressorMakeup) return compressorMakeup;
        else if constexpr (ParamId == Id::chorusSpeed) return chorusSpeed;
        else if constexpr (ParamId == Id::chorusDepth) return chorusDepth;
        else if constexpr (ParamId == Id::slapTime) return slapTime;
        else if constexpr (ParamId == Id::slapMix) return slapMix;
        else if constexpr (ParamId == Id::slapSpread) return slapSpread;
        else if constexpr (ParamId == Id::delayLeft) return delayLeft;
        else if constexpr (ParamId == Id::delayRight) return delayRight;
        else if constexpr (ParamId == Id::delayTone) return delayTone;
        else if constexpr (ParamId == Id::delayMix) return delayMix;
        else if constexpr (ParamId == Id::feedbackLeftToLeft) return feedbackLeftToLeft;
        else if constexpr (ParamId == Id::feedbackRightToLeft) return feedbackRightToLeft;
        else if constexpr (ParamId == Id::feedbackLeftToRight) return feedbackLeftToRight;
        else if constexpr (ParamId == Id::feedbackRightToRight) return feedbackRightToRight;
        else if constexpr (ParamId == Id::cabinet) return cabinet;
        else if constexpr (ParamId == Id::quality) return quality;

    }

    static constexpr std::string_view getName(const Id id)
    {
        return paramNames[static_cast<size_t>(id)];
    }

    void updateById(const Id id, const float value)
    {
        switch (id)
        {
 case Id::bass: if (!isEqual(get<Id::bass>(), value)) {get<Id::bass>() = value;m_modified = true;}
break;
 case Id::mid: if (!isEqual(get<Id::mid>(), value)) {get<Id::mid>() = value;m_modified = true;}
break;
 case Id::treble: if (!isEqual(get<Id::treble>(), value)) {get<Id::treble>() = value;m_modified = true;}
break;
 case Id::gain: if (!isEqual(get<Id::gain>(), value)) {get<Id::gain>() = value;m_modified = true;}
break;
 case Id::level: if (!isEqual(get<Id::level>(), value)) {get<Id::level>() = value;m_modified = true;}
break;
 case Id::bright: if (!isEqual(get<Id::bright>(), value)) {get<Id::bright>() = static_cast<bool>(value) ;m_modified = true;}
break;
 case Id::reverb: if (!isEqual(get<Id::reverb>(), value)) {get<Id::reverb>() = value;m_modified = true;}
break;
 case Id::kick: if (!isEqual(get<Id::kick>(), value)) {get<Id::kick>() = static_cast<bool>(value) ;m_modified = true;}
break;
 case Id::spring: if (!isEqual(get<Id::spring>(), value)) {get<Id::spring>() = static_cast<size_t>(value) ;m_modified = true;}
break;
 case Id::decay: if (!isEqual(get<Id::decay>(), value)) {get<Id::decay>() = value;m_modified = true;}
break;
 case Id::dwell: if (!isEqual(get<Id::dwell>(), value)) {get<Id::dwell>() = value;m_modified = true;}
break;
 case Id::tremoloSpeed: if (!isEqual(get<Id::tremoloSpeed>(), value)) {get<Id::tremoloSpeed>() = value;m_modified = true;}
break;
 case Id::tremoloIntensity: if (!isEqual(get<Id::tremoloIntensity>(), value)) {get<Id::tremoloIntensity>() = value;m_modified = true;}
break;
 case Id::tremoloOrganic: if (!isEqual(get<Id::tremoloOrganic>(), value)) {get<Id::tremoloOrganic>() = value;m_modified = true;}
break;
 case Id::compressorThreshold: if (!isEqual(get<Id::compressorThreshold>(), value)) {get<Id::compressorThreshold>() = value;m_modified = true;}
break;
 case Id::compressorRatio: if (!isEqual(get<Id::compressorRatio>(), value)) {get<Id::compressorRatio>() = value;m_modified = true;}
break;
 case Id::compressorAttack: if (!isEqual(get<Id::compressorAttack>(), value)) {get<Id::compressorAttack>() = value;m_modified = true;}
break;
 case Id::compressorRelease: if (!isEqual(get<Id::compressorRelease>(), value)) {get<Id::compressorRelease>() = value;m_modified = true;}
break;
 case Id::compressorMakeup: if (!isEqual(get<Id::compressorMakeup>(), value)) {get<Id::compressorMakeup>() = value;m_modified = true;}
break;
 case Id::chorusSpeed: if (!isEqual(get<Id::chorusSpeed>(), value)) {get<Id::chorusSpeed>() = value;m_modified = true;}
break;
 case Id::chorusDepth: if (!isEqual(get<Id::chorusDepth>(), value)) {get<Id::chorusDepth>() = value;m_modified = true;}
break;
 case Id::slapTime: if (!isEqual(get<Id::slapTime>(), value)) {get<Id::slapTime>() = value;m_modified = true;}
break;
 case Id::slapMix: if (!isEqual(get<Id::slapMix>(), value)) {get<Id::slapMix>() = value;m_modified = true;}
break;
 case Id::slapSpread: if (!isEqual(get<Id::slapSpread>(), value)) {get<Id::slapSpread>() = value;m_modified = true;}
break;
 case Id::delayLeft: if (!isEqual(get<Id::delayLeft>(), value)) {get<Id::delayLeft>() = value;m_modified = true;}
break;
 case Id::delayRight: if (!isEqual(get<Id::delayRight>(), value)) {get<Id::delayRight>() = value;m_modified = true;}
break;
 case Id::delayTone: if (!isEqual(get<Id::delayTone>(), value)) {get<Id::delayTone>() = value;m_modified = true;}
break;
 case Id::delayMix: if (!isEqual(get<Id::delayMix>(), value)) {get<Id::delayMix>() = value;m_modified = true;}
break;
 case Id::feedbackLeftToLeft: if (!isEqual(get<Id::feedbackLeftToLeft>(), value)) {get<Id::feedbackLeftToLeft>() = value;m_modified = true;}
break;
 case Id::feedbackRightToLeft: if (!isEqual(get<Id::feedbackRightToLeft>(), value)) {get<Id::feedbackRightToLeft>() = value;m_modified = true;}
break;
 case Id::feedbackLeftToRight: if (!isEqual(get<Id::feedbackLeftToRight>(), value)) {get<Id::feedbackLeftToRight>() = value;m_modified = true;}
break;
 case Id::feedbackRightToRight: if (!isEqual(get<Id::feedbackRightToRight>(), value)) {get<Id::feedbackRightToRight>() = value;m_modified = true;}
break;
 case Id::cabinet: if (!isEqual(get<Id::cabinet>(), value)) {get<Id::cabinet>() = static_cast<size_t>(value) ;m_modified = true;}
break;
 case Id::quality: if (!isEqual(get<Id::quality>(), value)) {get<Id::quality>() = static_cast<size_t>(value) ;m_modified = true;}
break;

            default:
                break;
        }
    }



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
        bass                , // dial
        mid                 , // dial
        treble              , // dial
        gain                , // dial
        level               , // dial
        bright              , // switch
        reverb              , // dial
        kick                , // switch
        spring              , // drop
        decay               , // dial
        dwell               , // dial
        tremoloSpeed        , // dial
        tremoloIntensity    , // dial
        tremoloOrganic      , // dial
        compressorThreshold , // dial
        compressorRatio     , // dial
        compressorAttack    , // dial
        compressorRelease   , // dial
        compressorMakeup    , // dial
        chorusSpeed         , // dial
        chorusDepth         , // dial
        slapTime            , // dial
        slapMix             , // dial
        slapSpread          , // dial
        delayLeft           , // dial
        delayRight          , // dial
        delayTone           , // dial
        delayMix            , // dial
        feedbackLeftToLeft  , // dial
        feedbackRightToLeft , // dial
        feedbackLeftToRight , // dial
        feedbackRightToRight, // dial
        cabinet             , // drop
        quality              // drop
)
