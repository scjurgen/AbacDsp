#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "BirdEngine.h"
#include "BirdScriptEngine.h"

/**
 * One scripted bird, JUCE-free: a BirdEngine driven by a BirdScriptEngine. setScript() runs on the message thread and
 * holds the script lock while the script loads; the audio-thread calls (processBlock, start, stop, withScript) only
 * try it, so they never wait: during a load the script's timers pause and the engine keeps sounding. A loaded
 * program reaches the engine before the next script call: its syllables, units and bird, and the events the old
 * script had queued are dropped. Timers tick once per processBlock() call. A mass factor set from any thread is
 * applied by applyMassFactor() off the audio thread; the bent bird keeps the syllables and the queued events.
 */
class BirdPlayer
{
  public:
    BirdPlayer(const float sampleRate, const size_t maxBlockSize, const uint64_t seed = 1)
        : m_sampleRate{sampleRate}
        , m_engine{sampleRate, maxBlockSize, seed}
        , m_sink{m_engine}
        , m_script{sampleRate}
        , m_seed{seed}
    {
        m_script.attach(&m_sink);
        m_script.setSeed(seed);
    }

    bool setScript(const std::string_view source)
    {
        const std::lock_guard lock{m_scriptMutex};
        m_script.setSeed(m_seed.load());
        m_script.setMassFactor(m_massFactor.load());
        return m_script.load(source);
    }

    void setImportResolver(BirdScriptEngine::ImportResolver resolver)
    {
        const std::lock_guard lock{m_scriptMutex};
        m_script.setImportResolver(std::move(resolver));
    }

    /// Takes effect at the next start() or setScript().
    void setSeed(const uint64_t seed) noexcept
    {
        m_seed = seed;
    }

    /// Any thread; takes effect with the next applyMassFactor() or setScript().
    void setMassFactor(const float factor) noexcept
    {
        m_massFactor = factor;
    }

    /// Not on the audio thread (designs the eq). The script lock is held only to read and to swap. True on change.
    bool applyMassFactor()
    {
        const float factor{m_massFactor.load()};
        ParsedBird bird{};
        uint64_t generation{0};
        {
            const std::lock_guard lock{m_scriptMutex};
            if (std::bit_cast<uint32_t>(factor) == std::bit_cast<uint32_t>(m_script.massFactor()))
            {
                return false;
            }
            bird = m_script.program().bird;
            generation = m_script.generation();
        }
        const PreparedBird prepared{prepareBird(bendBirdSpec(bird.spec, factor), bird.pitchUnit, m_sampleRate)};
        const std::lock_guard lock{m_scriptMutex};
        if (m_script.generation() != generation)
        {
            return false;
        }
        m_script.setBentBird(factor, prepared);
        return true;
    }

    /// Restarts the random streams from the seed and fires OnStart; false while a load holds the script.
    bool start() noexcept
    {
        return withScript(
            [this](BirdScriptEngine& script)
            {
                script.setSeed(m_seed.load());
                script.reseed();
                script.notifyStart();
            });
    }

    /// Fires OnStop; false while a load holds the script.
    bool stop() noexcept
    {
        return withScript([](BirdScriptEngine& script) { script.notifyStop(); });
    }

    /// Runs fn with the script unless a load holds it (false then); a loaded program reaches the engine first.
    template <typename Fn>
    bool withScript(Fn&& fn) noexcept
    {
        const std::unique_lock lock{m_scriptMutex, std::try_to_lock};
        if (!lock.owns_lock())
        {
            return false;
        }
        applyProgramChange(m_script);
        std::forward<Fn>(fn)(m_script);
        return true;
    }

    void processBlock(const std::span<float> left, const std::span<float> right) noexcept
    {
        withScript([count = left.size()](BirdScriptEngine& script) { script.tickBlock(count); });
        m_engine.processBlock(left, right);
    }

    [[nodiscard]] BirdEngine& engine() noexcept
    {
        return m_engine;
    }

    /// Not while setScript() may run on another thread.
    [[nodiscard]] const BirdScriptEngine& script() const noexcept
    {
        return m_script;
    }

  private:
    class EngineSink final : public BirdEventSink
    {
      public:
        explicit EngineSink(BirdEngine& engine) noexcept
            : m_engine{engine}
        {
        }

        [[nodiscard]] bool push(const BirdEvent& event) noexcept override
        {
            return m_engine.push(event);
        }

        [[nodiscard]] uint64_t position() const noexcept override
        {
            return m_engine.position();
        }

      private:
        BirdEngine& m_engine;
    };

    void applyProgramChange(BirdScriptEngine& script) noexcept
    {
        if (script.takeBirdChange())
        {
            m_engine.setBird(script.program().prepared);
        }
        if (!script.takeProgramChange())
        {
            return;
        }
        const BirdProgram& program{script.program()};
        m_engine.clearQueued();
        m_engine.setUnits(program.bird.timeUnit, program.bird.pitchUnit);
        for (size_t i = 0; i < program.syllableCount; ++i)
        {
            m_engine.setSyllable(i, program.syllables[i]);
        }
        m_engine.setBird(program.prepared);
    }

    float m_sampleRate;
    BirdEngine m_engine;
    EngineSink m_sink;
    BirdScriptEngine m_script;
    std::mutex m_scriptMutex;
    std::atomic<uint64_t> m_seed;
    std::atomic<float> m_massFactor{1.f};
};
