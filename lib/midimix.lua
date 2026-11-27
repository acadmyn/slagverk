-- The standalone script's Akai MIDImix (factory preset, channel 1; docs/design.md › Standalone sequencer ›
-- Controllers). Hosts map their own controllers onto the voice page (lib/voicepage.lua).
--
--   faders 1-8      voice levels            master fader   kit level
--   top knobs       P1-P8 of the selected voice
--   middle knobs    Level, Tune, Pan, Choke, Tape of the selected voice (cols 1-5)
--   bottom knobs    unused
--   MUTE 1-8        sequencer mute per voice (lit = muted)
--   REC ARM 1-8     select the voice (lit = selected)
--   BANK LEFT/RIGHT previous / next pattern;  SOLO + BANK RIGHT: play / stop
-- Knobs pick up (the voice page's rule); faders jump.

local M = {}

local Seq, kit, page, on_change

local FADER = { 19, 23, 27, 31, 49, 53, 57, 61 }
local MASTER = 62
local KNOB_ROWS = {
  { 16, 20, 24, 28, 46, 50, 54, 58 },
  { 17, 21, 25, 29, 47, 51, 55, 59 },
  { 18, 22, 26, 30, 48, 52, 56, 60 },
}
local NOTE_MUTE = { 1, 4, 7, 10, 13, 16, 19, 22 }
local NOTE_REC = { 3, 6, 9, 12, 15, 18, 21, 24 }
local NOTE_BANK_L, NOTE_BANK_R, NOTE_SOLO = 25, 26, 27

local fader_at, knob_at, mute_at, rec_at = {}, {}, {}, {}
for i = 1, 8 do
  fader_at[FADER[i]] = i
  for r = 1, 3 do knob_at[KNOB_ROWS[r][i]] = { r, i } end
  mute_at[NOTE_MUTE[i]] = i
  rec_at[NOTE_REC[i]] = i
end

local solo = false
local dev = nil            -- the connected vport
local led_state = {}

local function led(note, on, force)
  if not dev or (led_state[note] == on and not force) then return end
  led_state[note] = on
  dev:note_on(note, on and 127 or 0, 1)
end

-- Lights the mutes and the selected voice (call after anything that changes them; cheap when nothing did).
function M.update_leds(force)
  for v = 1, 8 do
    led(NOTE_MUTE[v], Seq.muted[v] == true, force)
    led(NOTE_REC[v], kit.selected == v, force)
  end
end

local function event(data)
  local msg = midi.to_msg(data)
  if msg.ch ~= 1 then return end
  if msg.type == "cc" then
    local t = msg.val / 127
    if fader_at[msg.cc] then
      kit:set(fader_at[msg.cc], "level", t)
    elseif knob_at[msg.cc] then
      local rc = knob_at[msg.cc]
      page:knob(rc[1], rc[2], t)
    elseif msg.cc == MASTER then
      kit:set_level(t)
    else
      return
    end
  elseif msg.type == "note_on" then
    local n = msg.note
    if n == NOTE_SOLO then solo = true
    elseif n == NOTE_BANK_L then Seq.select((Seq.queued or Seq.current) - 1)
    elseif n == NOTE_BANK_R then
      if solo then Seq.toggle() else Seq.select((Seq.queued or Seq.current) + 1) end
    elseif mute_at[n] then
      local v = mute_at[n]
      Seq.muted[v] = not Seq.muted[v] or nil
    elseif rec_at[n] then
      page:select(rec_at[n])
    else
      return
    end
    M.update_leds()
  elseif msg.type == "note_off" then
    if msg.note == NOTE_SOLO then solo = false end
    return
  else
    return
  end
  if on_change then on_change() end
end

local function connect(n)
  if dev then dev.event = nil end
  dev = nil
  if n >= 1 then
    dev = midi.connect(n)
    dev.event = event
    M.update_leds(true)
  end
end

-- Adds the "midimix" param (port, or none; defaults to a device named like a MIDImix).
function M.init(seq, k, pg, changed)
  Seq, kit, page, on_change = seq, k, pg, changed
  local names, default = { "none" }, 1
  for i = 1, 16 do
    local name = midi.vports[i].name or "none"
    names[i + 1] = i .. ": " .. name
    if default == 1 and name:lower():gsub("[%s%-]", ""):find("midimix") then default = i + 1 end
  end
  params:add_option("midimix", "midimix", names, default)
  params:set_action("midimix", function(i) connect(i - 1) end)
end

function M.cleanup() connect(0) end

return M
