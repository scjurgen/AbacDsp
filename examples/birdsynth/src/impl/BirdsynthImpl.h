#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include "Audio/AudioBuffer.h"
#include "BirdEnvironment.h"
#include "BirdPlayer.h"
#include "BirdScriptEngine.h"
#include "EffectBase.h"
#include "Numbers/Convert.h"

/**
 * The plugin around a BirdPlayer. Setters may run on any thread: they only store values, which processBlock() applies
 * at the start of its block. A worker thread applies Mass changes, since a bent bird needs a new eq design. Play
 * fires OnStart/OnStop on its edges; a script loaded while playing gets its OnStart on the next block. Calls into the
 * script (start, stop, Lua parameters) that meet a running load are retried on the next block; MIDI is dropped then.
 */
template <size_t BlockSize>
class BirdsynthImpl final : public EffectBase
{
  public:
    explicit BirdsynthImpl(const float sampleRate)
        : EffectBase(sampleRate)
        , m_player{sampleRate, BlockSize}
        , m_massWorker{[this](const std::stop_token& stop) { applyMassChanges(stop); }}
    {
    }

    void setPlayStop(const bool value) noexcept
    {
        m_playing = value;
    }

    void setSeed(const float value) noexcept
    {
        m_player.setSeed(static_cast<uint64_t>(std::max(1L, std::lround(value))));
    }

    void setMassFactor(const float factor) noexcept
    {
        m_player.setMassFactor(std::clamp(factor, kMinMassFactor, kMaxMassFactor));
    }

    void setDistance(const float meters) noexcept
    {
        m_distance.set(meters);
    }

    void setEnvironment(const size_t index) noexcept
    {
        m_environment.set(static_cast<BirdEnvironment>(std::min(index, static_cast<size_t>(BirdEnvironment::Cave))));
    }

    void setReverbMix(const float percent) noexcept
    {
        m_reverbMix.set(percent * 0.01f);
    }

    void setReverbSize(const float factor) noexcept
    {
        m_reverbSize.set(std::clamp(factor, kMinReverbFactor, kMaxReverbFactor));
    }

    void setReverbDecay(const float factor) noexcept
    {
        m_reverbDecay.set(std::clamp(factor, kMinReverbFactor, kMaxReverbFactor));
    }

    void setReverbTone(const float octaves) noexcept
    {
        m_reverbTone.set(std::clamp(octaves, -kMaxToneOctaves, kMaxToneOctaves));
    }

    void setPan(const float percent) noexcept
    {
        m_pan.set(percent * 0.01f);
    }

    void setVol(const float db) noexcept
    {
        m_level.set(Convert::dbToGain(db));
    }

    bool setScript(const std::string_view source)
    {
        const bool ok{m_player.setScript(source)};
        if (ok)
        {
            for (auto& value : m_luaParams)
            {
                value.touch();
            }
            m_startPending = true;
        }
        return ok;
    }

    void setImportResolver(BirdScriptEngine::ImportResolver resolver)
    {
        m_player.setImportResolver(std::move(resolver));
    }

    [[nodiscard]] bool hasScriptError() const noexcept
    {
        return m_player.script().hasError();
    }

    [[nodiscard]] const std::string& scriptError() const noexcept
    {
        return m_player.script().lastError();
    }

    [[nodiscard]] static std::string scriptSkeleton()
    {
        return BirdScriptEngine::kFullSkeletonScript;
    }

    [[nodiscard]] const BirdScriptEngine::UiParamSlots& uiParamSlots() const noexcept
    {
        return m_player.script().uiParamSlots();
    }

    void setLuaParam1(const float value) noexcept
    {
        m_luaParams[0].set(value);
    }

    void setLuaParam2(const float value) noexcept
    {
        m_luaParams[1].set(value);
    }

    void setLuaParam3(const float value) noexcept
    {
        m_luaParams[2].set(value);
    }

    void setLuaParam4(const float value) noexcept
    {
        m_luaParams[3].set(value);
    }

    void setLuaParam5(const float value) noexcept
    {
        m_luaParams[4].set(value);
    }

    void setLuaParam6(const float value) noexcept
    {
        m_luaParams[5].set(value);
    }

    void setLuaParam7(const float value) noexcept
    {
        m_luaParams[6].set(value);
    }

    void setLuaParam8(const float value) noexcept
    {
        m_luaParams[7].set(value);
    }

    // Channel voice messages only (status 0x80-0xEF), whose length follows from the status byte.
    void processMidi(const uint8_t* msg) override
    {
        const int channel{msg[0] & 0x0F};
        const int data1{msg[1]};
        const int data2{msg[2]};
        m_player.withScript(
            [&](BirdScriptEngine& script)
            {
                switch (msg[0] & 0xF0)
                {
                    case 0x90:
                        if (data2 == 0)
                        {
                            script.notifyNoteOff(channel, data1, data2);
                        }
                        else
                        {
                            script.notifyNoteOn(channel, data1, data2);
                        }
                        break;
                    case 0x80:
                        script.notifyNoteOff(channel, data1, data2);
                        break;
                    case 0xB0:
                        script.notifyCC(channel, data1, data2);
                        break;
                    case 0xC0:
                        script.notifyProgramChange(channel, data1);
                        break;
                    case 0xD0:
                        script.notifyAftertouch(channel, data1);
                        break;
                    case 0xA0:
                        script.notifyPolyPressure(channel, data1, data2);
                        break;
                    case 0xE0:
                        script.notifyPitchBend(channel, ((data2 << 7) | data1) - 8192);
                        break;
                    default:
                        break;
                }
            });
    }

    void processBlock([[maybe_unused]] const AbacDsp::AudioBuffer<2, BlockSize>& in,
                      AbacDsp::AudioBuffer<2, BlockSize>& out)
    {
        applyEngineSettings();
        updatePlayState();
        notifyScript();
        std::array<float, BlockSize> left{};
        std::array<float, BlockSize> right{};
        m_player.processBlock(left, right);
        for (size_t i = 0; i < BlockSize; ++i)
        {
            out(i, 0) = left[i];
            out(i, 1) = right[i];
        }
    }

    /// Unsynchronized with the audio thread: for tests and offline use.
    [[nodiscard]] BirdPlayer& player() noexcept
    {
        return m_player;
    }

  private:
    static constexpr float kMinMassFactor{0.25f};
    static constexpr float kMaxMassFactor{4.f};
    static constexpr float kMinReverbFactor{0.1f};
    static constexpr float kMaxReverbFactor{10.f};
    static constexpr float kMaxToneOctaves{3.f};
    static constexpr auto kMassPollInterval{std::chrono::milliseconds{20}};

    /// A value written from any thread, taken once per change by the audio thread.
    template <typename T>
    class Pending
    {
      public:
        Pending() noexcept = default;

        explicit Pending(const T value) noexcept
            : m_value{value}
        {
        }

        void set(const T value) noexcept
        {
            m_value.store(value);
            m_changed.store(true);
        }

        void touch() noexcept
        {
            m_changed.store(true);
        }

        template <typename Fn>
        void apply(Fn&& fn) noexcept
        {
            if (m_changed.exchange(false))
            {
                std::forward<Fn>(fn)(m_value.load());
            }
        }

      private:
        std::atomic<T> m_value{};
        std::atomic<bool> m_changed{true};
    };

    void applyMassChanges(const std::stop_token& stop)
    {
        while (!stop.stop_requested())
        {
            m_player.applyMassFactor();
            std::this_thread::sleep_for(kMassPollInterval);
        }
    }

    void applyEngineSettings() noexcept
    {
        auto& engine = m_player.engine();
        m_distance.apply([&engine](const float v) { engine.setDistance(v); });
        m_environment.apply([&engine](const BirdEnvironment v) { engine.setEnvironment(v); });
        m_reverbMix.apply([&engine](const float v) { engine.setReverbMix(v); });
        m_pan.apply([&engine](const float v) { engine.setPan(v); });
        m_level.apply([&engine](const float v) { engine.setLevel(v); });
        bool shapeChanged{false};
        m_reverbSize.apply([this, &shapeChanged](const float v) { m_shape.size = v; shapeChanged = true; });
        m_reverbDecay.apply([this, &shapeChanged](const float v) { m_shape.decay = v; shapeChanged = true; });
        m_reverbTone.apply([this, &shapeChanged](const float v) { m_shape.toneOctaves = v; shapeChanged = true; });
        if (shapeChanged)
        {
            engine.setReverbShape(m_shape);
        }
    }

    void updatePlayState() noexcept
    {
        const bool playing{m_playing.load()};
        if (playing && (!m_wasPlaying || m_startPending.load()))
        {
            m_startPending = false;
            if (!m_player.start())
            {
                m_startPending = true;
                return;
            }
            m_wasPlaying = true;
        }
        else if (!playing && m_wasPlaying && m_player.stop())
        {
            m_wasPlaying = false;
        }
    }

    void notifyScript() noexcept
    {
        const auto& transport = hostTransport();
        m_player.withScript(
            [this, &transport](BirdScriptEngine& script)
            {
                for (size_t i = 0; i < m_luaParams.size(); ++i)
                {
                    m_luaParams[i].apply([&script, i](const float value)
                                         { script.notifyUiParameterChanged(i, value); });
                }
                script.notifyTransportSnapshot(transport.bpm, transport.ppqPosition, transport.timeInSeconds,
                                               static_cast<int>(transport.beatsPerBar), transport.timeSigDenominator,
                                               transport.isPlaying, transport.isLooping, transport.isRecording);
            });
    }

    BirdPlayer m_player;
    Pending<float> m_distance{10.f};
    Pending<BirdEnvironment> m_environment{BirdEnvironment::Forest};
    Pending<float> m_reverbMix{0.3f};
    Pending<float> m_reverbSize{1.f};
    Pending<float> m_reverbDecay{1.f};
    Pending<float> m_reverbTone{0.f};
    ReverbShape m_shape{};
    Pending<float> m_pan{0.f};
    Pending<float> m_level{1.f};
    std::array<Pending<float>, BirdScriptEngine::kMaxLuaParams> m_luaParams{};
    std::atomic<bool> m_playing{false};
    std::atomic<bool> m_startPending{false};
    bool m_wasPlaying{false};
    std::jthread m_massWorker;
};
