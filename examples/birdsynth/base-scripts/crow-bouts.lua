-- Crow bouts: 3 to 5 caws, then 30 to 50 s of silence, each bout a little higher or lower
-- (a bounded random walk of up to 0.5 semitones). Bird and caw as in crow-caw.lua.
import "birdtalk"

DefineBird{
    mass_kg = 0.5,
    syrinx = { source = "velocity", turbulence = 0.03, roughness = 0.06, roughness_bandwidth = 3.0 },
    tract = {
        reflection = 0.1,
        oec = { mix = 0.0 },
        formants = {
            { freq = 0.6, q = 2.5, gain_db = -6 },
            { freq = 1.178, q = 4, gain_db = 1.5 },
            { freq = 1.721, q = 4, gain_db = 0.0 },
            { freq = 2.582, q = 6, gain_db = -2.0 },
            { freq = 5.345, q = 3, gain_db = -3.0 },
            { freq = 6.523, q = 3, gain_db = -8.3 },
        },
        eq = {
            { 2.537, 0.0 },
            { 2.718, -4.6 },
            { 2.944, -12.5 },
            { 3.171, -13.9 },
            { 3.397, -12.4 },
            { 3.624, -11.0 },
            { 3.85, -10.7 },
            { 4.077, -10.2 },
            { 4.303, -8.7 },
            { 4.53, -6.9 },
            { 4.983, -3.1 },
            { 5.436, -2.0 },
            { 5.889, -3.7 },
            { 6.342, -5.1 },
            { 6.795, -7.8 },
            { 7.248, -10.9 },
            { 8.154, -13.1 },
            { 9.06, -13.0 },
        },
    },
    beak = { gape = 1.0, gape_tracks_pitch = false, radiation = 1.0 },
    units = { time = "relative", pitch = "relative" },
    trim_db = 27.5,
}

DefineSyllable("caw", {
    duration = 0.24,
    tonality = 0.15,
    effort = {
        points = { { 0, 0 }, { 0.08, 1.0 }, { 0.5, 0.95 }, { 0.85, 0.7 }, { 1, 0 } },
        curve = "smooth",
    },
    pitch = { points = { { 0, 0.29 }, { 0.15, 0.322 }, { 0.35, 0.318 }, { 1, 0.25 } }, curve = "smooth" },
})

local bouts = Bouts{
    body = "caw",
    count = { 3, 5 },
    interval = { 0.38, 0.46 },
    jitter = 0.04,
    accelerando = 1.04,
    pitch_step_semitones = -0.2,
    vary = { pitch_semitones = 0.4, duration = 0.1, effort = 0.08 },
    pause_s = { 30, 50 },
    drift_semitones = 0.5,
}

function OnStart()
    Play(bouts)
end

function OnStop()
    StopPatterns()
end
