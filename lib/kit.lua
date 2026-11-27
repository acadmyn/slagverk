-- A slagverk kit: 8 voices on the Slagverk engine (docs/design.md › Kits and voices, Voice editing).
--
-- The kit holds its own state (what a host stores in its set: kit:state() / kit:load_state(t)) and mirrors it to the
-- engine. Norns params are optional (kit:add_params()); the standalone script adds them, a host may not.
--
-- Per voice: engine (a UGen name from lib/voices.lua, or "off"), note (MIDI note that plays it: kit:trig_note), the shared controls level (0-1), tune (semitones),
-- pan (-1..1), choke (0 = none, 1-4), tape (0-1), and the engine knobs in real units keyed by module param ("decay").
-- kit:set(v, key, x) sets a shared control, kit:set_k(v, key, x) an engine knob. Level is scaled by the engine's gain
-- (Audiogrid's level trims); choosing an engine sets Level to the engine's default.
-- Engine knobs sit in slots P1-P8 by role; the edit API works on the selected voice with 0-1 values:
--   kit:select(v)  kit:knob_label(n)  kit:knob_text(n)  kit:get_knob(n)  kit:set_knob(n, x)  kit:delta_knob(n, d)
--   shared n = 1 level, 2 tune, 3 pan, 4 choke, 5 tape:  kit:shared_label(n)  kit:shared_text(n)  get/set/delta_shared
--   kit:knob_text_at(n, t) / kit:shared_text_at(n, t): the text at position t (pop-ups: range ends, a knob not picked up).
-- The voice page (lib/voicepage.lua) draws and edits a kit with this API.
-- A label of nil = an empty slot (or no Tape on this engine).

local V = include("slagverk/lib/voices")
local musicutil = require("musicutil")

local Kit = {}
Kit.__index = Kit

Kit.VOICES = 8
Kit.ENGINES = { "off" }
for _, name in ipairs(V.list) do table.insert(Kit.ENGINES, name) end
Kit.SHARED = { "level", "tune", "pan", "choke", "tape" }
Kit.SHARED_LABELS = { "Level", "Tune", "Pan", "Choke", "Tape" }
Kit.RANGE = { level = { 0, 1 }, tune = { -24, 24 }, pan = { -1, 1 }, choke = { 0, 4 }, tape = { 0, 1 } }
Kit.DIR = _path.data .. "slagverk/kits/"
-- Each voice's MIDI note (what a host's drum lane or MIDI input plays): GM by default, by voice position.
Kit.GM_NOTES = { 36, 38, 42, 46, 39, 45, 49, 51 }

local DRUMS = {
  drum808 = { "low tom", "mid tom", "high tom", "low conga", "mid conga", "high conga" },
  drum909 = { "low", "mid", "high" },
}

local function voice_preset(names, drums)
  local t = { level = 1, voices = {} }
  for v, name in ipairs(names) do
    t.voices[v] = { engine = name, k = { drum = drums[v] } }
  end
  t.voices[3].choke, t.voices[4].choke = 1, 1  -- closed and open hat
  return t
end

-- Built-in kits (GM order: BD, SD, CH, OH, clap, low tom, cymbal, cowbell / crash, ride). Files can't override them.
Kit.PRESETS = {
  ["808"] = voice_preset({ "SlagBd808", "SlagSd808", "SlagCh808", "SlagOh808", "SlagClap808", "SlagTom808", "SlagCy808", "SlagCb808" }, { [6] = 0 }),
  ["909"] = voice_preset({ "SlagBd909", "SlagSd909", "SlagCh909", "SlagOh909", "SlagClap909", "SlagTom909", "SlagCrash909", "SlagRide909" }, { [6] = 0 }),
}
Kit.PRESET_ORDER = { "808", "909" }

-- Engine kit ids in use (any integer; allocated here unless the host passes one).
local used = {}

-- True when the Slagverk engine is loaded (its commands exist).
function Kit.ready()
  return engine.name == "Slagverk" and engine.kit_new ~= nil
end

------------------------------------------------------------------------------------------------------------------------
-- values

local function slot_switch(slot) return DRUMS[slot.kind] ~= nil end

-- The value the engine gets for a knob in real units.
local function module_value(slot, x)
  if slot.kind == "ms" then return x / 1000 end
  if slot_switch(slot) then return math.floor(x + 0.5) end
  return x
end

local function to_norm(lo, hi, x) return util.clamp((x - lo) / (hi - lo), 0, 1) end
local function from_norm(lo, hi, t) return lo + util.clamp(t, 0, 1) * (hi - lo) end

local function fmt_num(x, d)
  local s = string.format("%." .. d .. "f", x)
  return (s:gsub("%.?0+$", ""))
end

local function knob_text(slot, x)
  local k = slot.kind
  if k == "pct" then return string.format("%d%%", math.floor(x * 100 + 0.5)) end
  if k == "drive3" then return "v" .. fmt_num(1 + 2 * x, 1) end
  if k == "drive2" then return "v" .. fmt_num(1 + x, 1) end
  if k == "ms" then return string.format("%.2f ms", x) end
  if DRUMS[k] then return DRUMS[k][math.floor(x + 0.5) + 1] end
  return fmt_num(x, 2)
end

local SHARED_TEXT = {
  level = function(x) return x <= 0.0001 and "-inf dB" or string.format("%.1f dB", 20 * math.log(x, 10)) end,
  tune = function(x) return (x > 0 and "+" or "") .. fmt_num(x, 1) .. " st" end,
  pan = function(x)
    if math.abs(x) < 0.005 then return "C" end
    return (x < 0 and "L" or "R") .. math.floor(math.abs(x) * 100 + 0.5)
  end,
  choke = function(x) return x == 0 and "off" or tostring(x) end,
  tape = function(x) return x <= 0 and "off" or string.format("%d%%", math.floor(x * 100 + 0.5)) end,
}

function Kit.engine_label(name)
  local e = V.engines[name]
  return e and e.label or "off"
end

------------------------------------------------------------------------------------------------------------------------
-- kit

-- Kit.new{ id = engine kit id (optional), prefix = param id prefix (default "sv<id>_"), name = params group name,
--          preset = built-in or file preset to start from (default "808") }
function Kit.new(opts)
  opts = opts or {}
  local id = opts.id
  if not id then
    id = 1
    while used[id] do id = id + 1 end
  end
  used[id] = true
  local k = setmetatable({
    id = id,
    prefix = opts.prefix or ("sv" .. id .. "_"),
    name = opts.name or ("slagverk " .. id),
    level = 1,
    voices = {},
    selected = 1,
    has_params = false,
    rev = 0,        -- bumped when a voice's engine or the whole kit changes (controllers re-pick up their knobs)
    hit_at = {},    -- voice -> util.time() of its last hit (for the screen)
  }, Kit)
  for v = 1, Kit.VOICES do
    k.voices[v] = { engine = "off", note = Kit.GM_NOTES[v], level = 1, tune = 0, pan = 0, choke = 0, tape = 0, k = {} }
  end
  if Kit.ready() then engine.kit_new(id) end
  k:load_state(Kit.preset(opts.preset or "808") or Kit.PRESETS["808"])
  return k
end

function Kit:free()
  if Kit.ready() then engine.kit_free(self.id) end
  used[self.id] = nil
end

-- Plays every voice whose note is `note` (none, one, or several layered) at velocity vel (0-1, default 1).
function Kit:trig_note(note, vel)
  for v = 1, Kit.VOICES do
    if self.voices[v].note == note then self:trig(v, vel) end
  end
end

-- The first voice with this note, or nil.
function Kit:voice_of_note(note)
  for v = 1, Kit.VOICES do
    if self.voices[v].note == note then return v end
  end
  return nil
end

function Kit:set_note(v, note, from_param)
  local x = self.voices[v]
  if not x then return end
  x.note = util.clamp(math.floor(note), 0, 127)
  if self.has_params and not from_param then params:set(self.prefix .. "v" .. v .. "_note", x.note, true) end
end

-- Plays voice v (1-8) at velocity vel (0-1, default 1).
function Kit:trig(v, vel)
  local x = self.voices[v]
  if x and x.engine ~= "off" then
    self.hit_at[v] = util.time()
    if Kit.ready() then engine.trig(self.id, v, vel or 1) end
  end
end

function Kit:set_level(x)
  self.level = util.clamp(x, 0, 1)
  if Kit.ready() then engine.kit_level(self.id, self.level) end
  if self.has_params then params:set(self.prefix .. "level", self.level, true) end
end

-- The engine's slot table for voice v (nil for off).
function Kit:engine_of(v)
  return V.engines[self.voices[v].engine]
end

-- The voice's gain per unit of Level (Audiogrid's trim x make-up; the 808 congas have their own).
local function voice_gain(x)
  local e = V.engines[x.engine]
  if not e then return 1 end
  if e.gain_conga and (x.k.drum or 0) >= 3 then return e.gain_conga end
  return e.gain
end

-- Sends everything about voice v to the engine.
function Kit:send_voice(v)
  if not Kit.ready() then return end
  local x, id = self.voices[v], self.id
  engine.level(id, v, x.level * voice_gain(x))
  engine.pan(id, v, x.pan)
  engine.choke(id, v, x.choke)
  engine.voice(id, v, x.engine)
  local e = V.engines[x.engine]
  if not e then return end
  for _, slot in pairs(e.slots) do engine.param(id, v, slot.p, module_value(slot, x.k[slot.key])) end
  engine.param(id, v, e.tune, x.tune)
  engine.param(id, v, e.tape, x.tape)
end

-- Sets voice v's engine. Knobs go to the engine's defaults (or the given table of knob values by key), Level to the
-- engine's default Level (or the given level); the other shared controls stay.
function Kit:set_engine(v, name, knobs, from_param, level)
  local x = self.voices[v]
  if name ~= "off" and not V.engines[name] then name = "off" end
  x.engine = name
  x.k = {}
  self.rev = self.rev + 1
  local e = V.engines[name]
  x.level = util.clamp(tonumber(level) or (e and e.level) or x.level, 0, 1)
  if e then
    for _, slot in pairs(e.slots) do
      local val = knobs and tonumber(knobs[slot.key]) or slot.default
      x.k[slot.key] = util.clamp(val, slot.min, slot.max)
    end
  end
  self:send_voice(v)
  if self.has_params then self:sync_voice_params(v, from_param) end
end

-- Sets a shared control ("level", "tune", "pan", "choke", "tape") in real units.
function Kit:set(v, key, val, from_param)
  local x = self.voices[v]
  local r = Kit.RANGE[key]
  if x and r then
    val = util.clamp(val, r[1], r[2])
    if key == "choke" then val = math.floor(val + 0.5) end
    x[key] = val
    if Kit.ready() then
      if key == "level" then
        engine.level(self.id, v, val * voice_gain(x))
      elseif key == "pan" or key == "choke" then
        engine[key](self.id, v, val)
      else
        local e = V.engines[x.engine]
        if e and e[key] then engine.param(self.id, v, e[key], val) end
      end
    end
    if self.has_params and not from_param then
      local pv = key == "choke" and val + 1 or val
      params:set(self.prefix .. "v" .. v .. "_" .. key, pv, true)
    end
  end
end

-- Sets an engine knob by its module param key ("decay"; separate from the shared controls, since some modules have a
-- param named "tune") in real units.
function Kit:set_k(v, key, val, from_param)
  local x = self.voices[v]
  local e = x and V.engines[x.engine]
  if not e then return end
  for n, slot in pairs(e.slots) do
    if slot.key == key then
      val = util.clamp(val, slot.min, slot.max)
      if slot_switch(slot) then val = math.floor(val + 0.5) end
      x.k[key] = val
      if Kit.ready() then
        engine.param(self.id, v, slot.p, module_value(slot, val))
        if key == "drum" and e.gain_conga then engine.level(self.id, v, x.level * voice_gain(x)) end
      end
      if self.has_params and not from_param then
        params:set(self.prefix .. "v" .. v .. "_p" .. n, to_norm(slot.min, slot.max, val), true)
      end
      return
    end
  end
end

------------------------------------------------------------------------------------------------------------------------
-- edit API (selected voice, 0-1 values)

function Kit:select(v) self.selected = util.clamp(v, 1, Kit.VOICES) end

function Kit:slot(n, v)
  local e = self:engine_of(v or self.selected)
  return e and e.slots[n]
end

function Kit:knob_label(n, v)
  local s = self:slot(n, v)
  return s and s.label
end

function Kit:knob_text(n, v)
  v = v or self.selected
  local s = self:slot(n, v)
  return s and knob_text(s, self.voices[v].k[s.key])
end

-- The text knob n would show at slot position t (0-1).
function Kit:knob_text_at(n, t, v)
  local s = self:slot(n, v)
  if not s then return nil end
  local x = from_norm(s.min, s.max, t)
  if slot_switch(s) then x = math.floor(x + 0.5) end
  return knob_text(s, x)
end

function Kit:get_knob(n, v)
  v = v or self.selected
  local s = self:slot(n, v)
  return s and to_norm(s.min, s.max, self.voices[v].k[s.key])
end

function Kit:set_knob(n, t, v, from_param)
  v = v or self.selected
  local s = self:slot(n, v)
  if s then self:set_k(v, s.key, from_norm(s.min, s.max, t), from_param) end
end

function Kit:delta_knob(n, d, v)
  v = v or self.selected
  local s = self:slot(n, v)
  if not s then return end
  if slot_switch(s) then
    self:set_k(v, s.key, self.voices[v].k[s.key] + (d > 0 and 1 or -1))
  else
    self:set_knob(n, self:get_knob(n, v) + d, v)
  end
end

local function has_shared(e, n) return e and (n ~= 5 or e.tape) end

function Kit:shared_label(n, v)
  return has_shared(self:engine_of(v or self.selected), n) and Kit.SHARED_LABELS[n] or nil
end

function Kit:shared_text(n, v)
  v = v or self.selected
  if not self:shared_label(n, v) then return nil end
  local key = Kit.SHARED[n]
  return SHARED_TEXT[key](self.voices[v][key])
end

function Kit:shared_text_at(n, t, v)
  if not self:shared_label(n, v) then return nil end
  local key = Kit.SHARED[n]
  local r = Kit.RANGE[key]
  local x = from_norm(r[1], r[2], t)
  if key == "choke" then x = math.floor(x + 0.5) end
  return SHARED_TEXT[key](x)
end

function Kit:get_shared(n, v)
  v = v or self.selected
  if not self:shared_label(n, v) then return nil end
  local key = Kit.SHARED[n]
  local r = Kit.RANGE[key]
  return to_norm(r[1], r[2], self.voices[v][key])
end

function Kit:set_shared(n, t, v)
  v = v or self.selected
  if not self:shared_label(n, v) then return end
  local key = Kit.SHARED[n]
  local r = Kit.RANGE[key]
  self:set(v, key, from_norm(r[1], r[2], t))
end

function Kit:delta_shared(n, d, v)
  v = v or self.selected
  if not self:shared_label(n, v) then return end
  local key = Kit.SHARED[n]
  if key == "choke" or key == "tune" then
    self:set(v, key, self.voices[v][key] + (d > 0 and 1 or -1))
  else
    self:set_shared(n, self:get_shared(n, v) + d, v)
  end
end

------------------------------------------------------------------------------------------------------------------------
-- state and presets

-- A copy of the kit's sound (no engine id, no selection): what a host stores and a preset file holds.
function Kit:state()
  local t = { level = self.level, voices = {} }
  for v, x in ipairs(self.voices) do
    local k = {}
    for key, val in pairs(x.k) do k[key] = val end
    t.voices[v] = { engine = x.engine, note = x.note, level = x.level, tune = x.tune, pan = x.pan, choke = x.choke,
                    tape = x.tape, k = k }
  end
  return t
end

-- Loads a state table (missing fields take defaults; unknown engines become off).
function Kit:load_state(t)
  t = t or {}
  self:set_level(tonumber(t.level) or 1)
  local vs = t.voices or {}
  for v = 1, Kit.VOICES do
    local s = vs[v] or {}
    local x = self.voices[v]
    for _, key in ipairs({ "tune", "pan", "choke", "tape" }) do
      local r = Kit.RANGE[key]
      x[key] = util.clamp(tonumber(s[key]) or 0, r[1], r[2])
    end
    x.choke = math.floor(x.choke + 0.5)
    x.note = util.clamp(math.floor(tonumber(s.note) or Kit.GM_NOTES[v]), 0, 127)
    self:set_engine(v, s.engine or "off", s.k, false, s.level)
  end
end

local function file_of(name) return Kit.DIR .. name .. ".kit" end

-- Preset names: the built-ins, then the files in dust/data/slagverk/kits/ (sorted).
function Kit.preset_names()
  local names = {}
  for _, n in ipairs(Kit.PRESET_ORDER) do table.insert(names, n) end
  local files = {}
  for _, f in ipairs(util.file_exists(Kit.DIR) and util.scandir(Kit.DIR) or {}) do
    local n = f:match("^(.*)%.kit$")
    if n and not Kit.PRESETS[n] then table.insert(files, n) end
  end
  table.sort(files)
  for _, n in ipairs(files) do table.insert(names, n) end
  return names
end

-- A preset's state table, or nil.
function Kit.preset(name)
  if Kit.PRESETS[name] then return Kit.PRESETS[name] end
  if util.file_exists(file_of(name)) then
    local ok, t = pcall(tab.load, file_of(name))
    if ok and type(t) == "table" then return t end
  end
  return nil
end

function Kit:load_preset(name)
  local t = Kit.preset(name)
  if t then self:load_state(t) end
  return t ~= nil
end

-- Saves the kit as a named preset file (not over a built-in). Returns the name used, or nil.
function Kit:save_preset(name)
  name = (name or ""):gsub("[/\\%c]", ""):gsub("^%s+", ""):gsub("%s+$", "")
  if name == "" or Kit.PRESETS[name] then return nil end
  util.make_dir(Kit.DIR)
  tab.save(self:state(), file_of(name))
  return name
end

------------------------------------------------------------------------------------------------------------------------
-- params (optional)

local P_PER_VOICE = 16  -- separator, engine, note, 5 shared, 8 slots

local engine_options = {}
for i, name in ipairs(Kit.ENGINES) do engine_options[i] = Kit.engine_label(name) end
local engine_index = {}
for i, name in ipairs(Kit.ENGINES) do engine_index[name] = i end

-- Adds a params group for the kit (kit level, then per voice: engine, level, tune, pan, choke, tape, P1-P8).
-- P1-P8 hold 0-1 slot positions; their names follow the voice's engine and empty slots are hidden.
function Kit:add_params()
  local pre = self.prefix
  params:add_group(pre .. "kit", self.name, 3 + Kit.VOICES * P_PER_VOICE)
  params:add_option(pre .. "preset", "load kit", Kit.preset_names(), 1)
  params:set_action(pre .. "preset", function(i)
    local p = params:lookup_param(pre .. "preset")
    self:load_preset(p.options[i])
  end)
  params:set_save(pre .. "preset", false)  -- a pset holds the voices themselves
  params:add_trigger(pre .. "save", "save kit")
  params:set_action(pre .. "save", function()
    textentry.enter(function(name)
      if name and self:save_preset(name) then self:refresh_preset_list() end
    end, "", "kit name")
  end)
  params:add_control(pre .. "level", "kit level", controlspec.new(0, 1, "lin", 0, 1),
    function(p) return SHARED_TEXT.level(p:get()) end)
  params:set_action(pre .. "level", function(x) self:set_level(x) end)
  params:set(pre .. "level", self.level, true)
  for v = 1, Kit.VOICES do
    local vp = pre .. "v" .. v .. "_"
    params:add_separator(vp .. "sep", "voice " .. v)
    params:add_option(vp .. "engine", "engine", engine_options, 1)
    params:set_action(vp .. "engine", function(i) self:set_engine(v, Kit.ENGINES[i], nil, true) end)
    params:add_number(vp .. "note", "note", 0, 127, Kit.GM_NOTES[v],
      function(p) return musicutil.note_num_to_name(p:get(), true) end)
    params:set_action(vp .. "note", function(n) self:set_note(v, n, true) end)
    params:add_control(vp .. "level", "level", controlspec.new(0, 1, "lin", 0, 1),
      function(p) return SHARED_TEXT.level(p:get()) end)
    params:add_control(vp .. "tune", "tune", controlspec.new(-24, 24, "lin", 0, 0, "", 1 / 48),
      function(p) return SHARED_TEXT.tune(p:get()) end)
    params:add_control(vp .. "pan", "pan", controlspec.new(-1, 1, "lin", 0, 0, "", 0.01),
      function(p) return SHARED_TEXT.pan(p:get()) end)
    params:add_option(vp .. "choke", "choke", { "off", "1", "2", "3", "4" }, 1)
    params:add_control(vp .. "tape", "tape", controlspec.new(0, 1, "lin", 0, 0, "", 0.01),
      function(p) return SHARED_TEXT.tape(p:get()) end)
    for _, key in ipairs(Kit.SHARED) do
      params:set_action(vp .. key, function(x)
        if key == "choke" then x = x - 1 end
        self:set(v, key, x, true)
      end)
    end
    for n = 1, 8 do
      params:add_control(vp .. "p" .. n, "P" .. n, controlspec.new(0, 1, "lin", 0, 0, "", 0.01), function(p)
        local s = self:slot(n, v)
        return s and knob_text(s, self.voices[v].k[s.key]) or "-"
      end)
      params:set_action(vp .. "p" .. n, function(x) self:set_knob(n, x, v, true) end)
    end
  end
  self.has_params = true
  for v = 1, Kit.VOICES do self:sync_voice_params(v) end
end

-- Re-reads the preset folder into the "load kit" list.
function Kit:refresh_preset_list()
  if not self.has_params then return end
  local p = params:lookup_param(self.prefix .. "preset")
  local cur = p.options[p.selected]
  p.options = Kit.preset_names()
  p.count = #p.options
  p.selected = 1
  for i, n in ipairs(p.options) do if n == cur then p.selected = i end end
end

-- Copies voice v's state into its params (silently), renames and shows/hides the slots.
function Kit:sync_voice_params(v, keep_engine)
  local vp = self.prefix .. "v" .. v .. "_"
  local x = self.voices[v]
  local e = V.engines[x.engine]
  local sep = params:lookup_param(vp .. "sep")
  sep.name = v .. " " .. Kit.engine_label(x.engine)
  if not keep_engine then params:set(vp .. "engine", engine_index[x.engine] or 1, true) end
  params:set(vp .. "note", x.note, true)
  for _, key in ipairs(Kit.SHARED) do
    params:set(vp .. key, key == "choke" and x.choke + 1 or x[key], true)
    local show = key == "level" or e ~= nil
    if show then params:show(vp .. key) else params:hide(vp .. key) end
  end
  for n = 1, 8 do
    local id = vp .. "p" .. n
    local s = e and e.slots[n]
    if s then
      params:lookup_param(id).name = s.label
      params:set(id, to_norm(s.min, s.max, x.k[s.key]), true)
      params:show(id)
    else
      params:lookup_param(id).name = "P" .. n
      params:hide(id)
    end
  end
  if _menu and _menu.rebuild_params then _menu.rebuild_params() end
end

return Kit
