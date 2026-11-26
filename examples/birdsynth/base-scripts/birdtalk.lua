-- birdtalk: score timelines and bout patterns for birdsynth (import "birdtalk").
--
-- Items mirror the sequence of the Python birdsynth score, with the same timing rules:
--   Syllable(name, opts), NoiseItem(name, opts), BeakItem(name, opts): an element defined with
--     DefineSyllable / DefineNoise / DefineBeak
--   Silence(duration, opts)
--   Group{ item, item, ... }, Sequence{ ... }: items in order, each after the previous one
--   Repeat{ count = 4, interval = 0.42 (onset to onset) or spacing = 0.1 (end to start),
--           jitter, accelerando, pitch_step_semitones, effort_step,
--           vary = { pitch_semitones, effort, duration }, item, ... }
--   opts and the tables above also take: at (from the start of the enclosing group), gap
--   (after the previous item), time_unit ("relative" scales by the bird, "s"), gain_db.
-- Times are relative to the bird's time scale unless time_unit = "s".
--
-- Play(item, { start = Now() + 1, pitch_semitones = 0, on_done = function(finish) end })
--   plays item once on the engine clock and returns an id for StopPattern(id).
-- Play(Bouts{ body = "caw", count = { 3, 5 }, interval = { 0.38, 0.46 }, pause_s = { 30, 50 },
--             drift_semitones = 0.5, ... }) repeats bouts of calls until StopPatterns().
-- Expand(item) returns the leaves of item (time, kind, name, mods) and its end time.

local LOOKAHEAD_S = 0.3
local PUMP_MS = 20

local function uniform()
    return 2 * math.random() - 1
end

local function copy(source)
    local out = {}
    for k, v in pairs(source or {}) do
        out[k] = v
    end
    return out
end

local function leafItem(kind, name, opts)
    local item = copy(opts)
    item.type = kind
    item.name = name
    return item
end

function Syllable(name, opts)
    return leafItem("syllable", name, opts)
end

function NoiseItem(name, opts)
    return leafItem("noise", name, opts)
end

function BeakItem(name, opts)
    return leafItem("beak", name, opts)
end

function Silence(duration, opts)
    local item = leafItem("silence", nil, opts)
    item.duration = duration
    return item
end

local function withBody(kind, spec)
    local item = { type = kind, body = {} }
    for k, v in pairs(spec) do
        if type(k) ~= "number" and k ~= "body" then
            item[k] = v
        end
    end
    local body = spec.body
    if body and body.type then
        body = { body }
    end
    for _, child in ipairs(body or {}) do
        item.body[#item.body + 1] = child
    end
    for _, child in ipairs(spec) do
        item.body[#item.body + 1] = child
    end
    if #item.body == 0 then
        error("birdtalk: " .. kind .. " needs a body", 3)
    end
    return item
end

function Group(spec)
    return withBody("group", spec)
end

function Sequence(spec)
    return withBody("group", spec)
end

function Repeat(spec)
    if not spec.count or spec.count < 1 then
        error("birdtalk: Repeat needs a count >= 1", 2)
    end
    if spec.interval and spec.spacing then
        error("birdtalk: Repeat takes interval (onset to onset) or spacing (end to start), not both", 2)
    end
    return withBody("repeat", spec)
end

local function timeFactor(item)
    if item.time_unit then
        return BirdTimeFactor(item.time_unit)
    end
    if item.name then
        local factor = ElementTimeFactor(item.name)
        if factor then
            return factor
        end
    end
    return BirdTimeFactor()
end

local function gainOf(item, mods)
    return mods.gain * 10 ^ ((item.gain_db or 0) / 20)
end

local expandList

local function expandRepeat(item, t0, tf, mods, out)
    local step = item.pitch_step_semitones or 0
    local effortStep = item.effort_step or 1
    local jitter = item.jitter or 0
    local vary = item.vary
    local repStart, last, stepScale = t0, t0, 1
    for r = 0, item.count - 1 do
        local p = mods.pitch * 2 ^ (r * step / 12)
        local e = mods.effort * effortStep ^ r
        local d = mods.duration
        if vary then
            p = p * 2 ^ ((vary.pitch_semitones or 0) * uniform() / 12)
            e = e * (1 + (vary.effort or 0) * uniform())
            d = d * (1 + (vary.duration or 0) * uniform())
        end
        local inner = { pitch = p, effort = math.max(e, 0), duration = math.max(d, 0.05), gain = mods.gain }
        local repEnd = expandList(item.body, repStart, inner, out)
        last = math.max(last, repEnd)
        local jit = 1 + jitter * uniform()
        if item.interval then
            repStart = repStart + item.interval * tf * stepScale * jit
        else
            repStart = repEnd + (item.spacing or 0) * tf * stepScale * jit
        end
        stepScale = stepScale * (item.accelerando or 1)
    end
    return last
end

local function expandOne(item, t0, tf, mods, out)
    local kind = item.type
    local gain = gainOf(item, mods)
    if kind == "syllable" or kind == "noise" or kind == "beak" then
        local occurrence = { pitch = mods.pitch, effort = mods.effort, duration = mods.duration, gain = gain,
                             seed = math.random(0) }
        local length = Length(item.name, occurrence)
        if not length then
            error("birdtalk: '" .. tostring(item.name) .. "' is not defined", 0)
        end
        out[#out + 1] = { time = t0, kind = kind, name = item.name, mods = occurrence, order = #out + 1 }
        return t0 + length
    end
    if kind == "silence" then
        return t0 + item.duration * tf * mods.duration
    end
    local inner = { pitch = mods.pitch, effort = mods.effort, duration = mods.duration, gain = gain }
    if kind == "group" then
        return expandList(item.body, t0, inner, out)
    end
    if kind == "repeat" then
        return expandRepeat(item, t0, tf, inner, out)
    end
    error("birdtalk: unknown item type '" .. tostring(kind) .. "'", 0)
end

expandList = function(items, start, mods, out)
    local cursor, last = start, start
    for _, item in ipairs(items) do
        local tf = timeFactor(item)
        local t0
        if item.at then
            t0 = start + item.at * tf
        else
            t0 = cursor + (item.gap or 0) * tf
        end
        local tEnd = expandOne(item, t0, tf, mods, out)
        cursor = tEnd
        last = math.max(last, tEnd)
    end
    return last
end

function Expand(item, mods)
    local m = { pitch = 1, effort = 1, duration = 1, gain = 1 }
    for k, v in pairs(mods or {}) do
        m[k] = v
    end
    local out = {}
    local finish = expandList({ item }, 0, m, out)
    table.sort(out, function(a, b)
        if a.time ~= b.time then
            return a.time < b.time
        end
        return a.order < b.order
    end)
    return out, finish
end

local patterns = {}
local nextId = 0
local pumpTimer = nil
local emitters = { syllable = Sing, noise = Noise, beak = Beak }

local function emit(leaf, origin)
    local mods = copy(leaf.mods)
    mods.time = origin + leaf.time
    emitters[leaf.kind](leaf.name, mods)
end

local function pump()
    local now = Now()
    local finished = {}
    for id, p in pairs(patterns) do
        p.origin = p.origin or p.start or now
        while p.next <= #p.leaves and p.origin + p.leaves[p.next].time <= now + LOOKAHEAD_S do
            emit(p.leaves[p.next], p.origin)
            p.next = p.next + 1
        end
        if p.next > #p.leaves and now >= p.origin + p.finish then
            finished[#finished + 1] = id
        end
    end
    for _, id in ipairs(finished) do
        local p = patterns[id]
        patterns[id] = nil
        if p and p.on_done then
            p.on_done(p.origin + p.finish)
        end
    end
end

local function playOnce(item, opts)
    local leaves, finish = Expand(item, { pitch = 2 ^ ((opts.pitch_semitones or 0) / 12) })
    nextId = nextId + 1
    patterns[nextId] = { leaves = leaves, finish = finish, next = 1, start = opts.start, on_done = opts.on_done }
    if not pumpTimer then
        local id = Timer.Every(PUMP_MS, pump)
        pumpTimer = id ~= 0 and id or nil
    end
    if not ScriptLoading() then
        pump()
    end
    return nextId
end

function Bouts(spec)
    return { type = "bouts", spec = spec }
end

local function randomIn(range, integer)
    if type(range) ~= "table" then
        return range
    end
    if integer then
        return math.random(range[1], range[2])
    end
    return range[1] + (range[2] - range[1]) * math.random()
end

local function boutItem(spec)
    local body = spec.body
    if type(body) == "string" then
        body = Syllable(body)
    end
    local item = { count = randomIn(spec.count or 1, true), jitter = spec.jitter, accelerando = spec.accelerando,
                   pitch_step_semitones = spec.pitch_step_semitones, effort_step = spec.effort_step,
                   vary = spec.vary, time_unit = spec.time_unit, gain_db = spec.gain_db, body = body }
    if spec.interval then
        item.interval = randomIn(spec.interval)
    else
        item.spacing = randomIn(spec.spacing or 0)
    end
    return Repeat(item)
end

local function playBouts(spec, opts)
    local drift = spec.drift_semitones or 0
    local step = spec.drift_step_semitones or drift / 2
    local offset = 0
    local function bout(start)
        playOnce(boutItem(spec), { start = start, pitch_semitones = (spec.pitch_semitones or 0) + offset,
            on_done = function(finish)
                offset = math.max(-drift, math.min(drift, offset + step * uniform()))
                bout(finish + randomIn(spec.pause_s or 0))
            end })
    end
    bout(opts.start)
    return nextId
end

function Play(item, opts)
    opts = opts or {}
    if item.type == "bouts" then
        return playBouts(item.spec, opts)
    end
    return playOnce(item, opts)
end

function StopPattern(id)
    patterns[id] = nil
end

function StopPatterns()
    patterns = {}
end
