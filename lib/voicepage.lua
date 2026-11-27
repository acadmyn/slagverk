-- The voice page (docs/design.md › Voice editing): draws a kit's selected voice into a 128x64 framebuffer the host
-- passes in (lib/fb.lua) and edits it, so the standalone script and every host share one page.
--
--   local page = Slagverk.Page.new(kit)
--   page:draw(fb)                 -- rows 9-63 (the host keeps rows 0-7 for its header)
--   page:popup(fb)                -- a pop-up for the control touched last; returns its region (x, y, w, h) or nil
--   page:enc(2, d) / page:enc(3, d)   -- E2 picks a control, E3 changes it
--   page:knob(row, col, t)        -- an absolute knob at t (0-1), MIDImix-style: row 1 = P1-P8, row 2 = Level, Tune,
--                                 -- Pan, Choke, Tape (cols 1-5). Knobs pick up: one moves the value once it meets it.
--   page:select(v) / page:select_delta(d)   page:set_kit(kit)
--   page.muted = function(v) ... end        -- optional: voices drawn dim
--
-- Layout (as the MIDImix columns, 16 px each): voice tabs; engine and note; P1-P8 with bars; Level, Tune, Pan, Choke,
-- Tape with bars; the focused control's name and value. Controls: 1 engine, 2 note, 3-10 P1-P8, 11-15 shared.

local F = include("slagverk/lib/fb")
local musicutil = require("musicutil")

local Page = {}
Page.__index = Page

local ENGINE, NOTE, P1, SH1, COUNT = 1, 2, 3, 11, 15
local POPUP_TIME, PICKUP_TIME = 1, 1.5

local SHORT = {
  Decay = "DEC", Tone = "TON", Snap = "SNP", Snappy = "SNP", Sweep = "SWP", Drive = "DRV", Attack = "ATK",
  Click = "CLK", Drum = "DRM", Pitch = "PCH", Spread = "SPR", Tuning = "TNG",
  Level = "LVL", Tune = "TUN", Pan = "PAN", Choke = "CHK", Tape = "TAP",
}
local function short(label) return SHORT[label] or string.upper(label):sub(1, 3) end

function Page.new(kit)
  local p = setmetatable({ kit = kit, sel = P1, muted = nil, touch = { at = -10, i = P1, knob = nil } }, Page)
  p:uncatch()
  return p
end

function Page:set_kit(kit)
  self.kit = kit
  self:uncatch()
end

-- Every knob must meet its value again before it moves it (after a voice, engine or kit change).
function Page:uncatch()
  self.caught, self.last, self.kpos = {}, {}, {}
  self.rev, self.voice = self.kit and self.kit.rev, self.kit and self.kit.selected
end

local function check_catch(self)
  if self.rev ~= self.kit.rev or self.voice ~= self.kit.selected then self:uncatch() end
end

function Page:select(v)
  self.kit:select(v)
  check_catch(self)
end

function Page:select_delta(d) self:select(self.kit.selected + d) end

------------------------------------------------------------------------------------------------------------------------
-- controls (i = 1-15)

function Page:label(i)
  local k = self.kit
  if i == ENGINE then return "Engine" end
  if i == NOTE then return "Note" end
  if i < SH1 then return k:knob_label(i - P1 + 1) end
  return k:shared_label(i - SH1 + 1)
end

local function engine_index(k)
  local name = k.voices[k.selected].engine
  for n, e in ipairs(k.ENGINES) do if e == name then return n end end
  return 1
end

function Page:text(i)
  local k = self.kit
  local x = k.voices[k.selected]
  if i == ENGINE then return k.engine_label(x.engine) end
  if i == NOTE then return musicutil.note_num_to_name(x.note, true) end
  if i < SH1 then return k:knob_text(i - P1 + 1) end
  return k:shared_text(i - SH1 + 1)
end

-- The text at position t (0-1).
function Page:text_at(i, t)
  local k = self.kit
  if i == ENGINE then
    return k.engine_label(k.ENGINES[util.clamp(math.floor(t * (#k.ENGINES - 1) + 1.5), 1, #k.ENGINES)])
  end
  if i == NOTE then return musicutil.note_num_to_name(math.floor(t * 127 + 0.5), true) end
  if i < SH1 then return k:knob_text_at(i - P1 + 1, t) end
  return k:shared_text_at(i - SH1 + 1, t)
end

-- Position 0-1, or nil for an empty slot.
function Page:get(i)
  local k = self.kit
  if i == ENGINE then return (engine_index(k) - 1) / (#k.ENGINES - 1) end
  if i == NOTE then return k.voices[k.selected].note / 127 end
  if i < SH1 then return k:get_knob(i - P1 + 1) end
  return k:get_shared(i - SH1 + 1)
end

function Page:set(i, t)
  local k = self.kit
  if i == ENGINE then
    k:set_engine(k.selected, k.ENGINES[util.clamp(math.floor(t * (#k.ENGINES - 1) + 1.5), 1, #k.ENGINES)])
  elseif i == NOTE then
    k:set_note(k.selected, math.floor(t * 127 + 0.5))
  elseif i < SH1 then
    k:set_knob(i - P1 + 1, t)
  else
    k:set_shared(i - SH1 + 1, t)
  end
end

function Page:delta(i, d)
  local k = self.kit
  local v = k.selected
  if i == ENGINE then
    local n = util.clamp(engine_index(k) + d, 1, #k.ENGINES)
    if k.ENGINES[n] ~= k.voices[v].engine then k:set_engine(v, k.ENGINES[n]) end
  elseif i == NOTE then
    k:set_note(v, k.voices[v].note + d)
  elseif i < SH1 then
    k:delta_knob(i - P1 + 1, d * 0.01)
  else
    k:delta_shared(i - SH1 + 1, d * 0.01)
  end
end

local function bipolar(i) return i == SH1 + 1 or i == SH1 + 2 end  -- tune, pan

local function mark(self, i, knob_t)
  self.sel = i
  local T = self.touch
  T.at, T.i, T.knob = util.time(), i, knob_t
end

------------------------------------------------------------------------------------------------------------------------
-- input

function Page:enc(n, d)
  check_catch(self)
  if n == 2 then
    self.sel = util.clamp(self.sel + d, 1, COUNT)
  elseif n == 3 then
    self:delta(self.sel, d)
    mark(self, self.sel)
  end
end

-- An absolute knob (t 0-1) on row 1 (P1-P8) or row 2 (shared controls in cols 1-5). Returns true when it was used.
function Page:knob(row, col, t)
  local i
  if row == 1 and col >= 1 and col <= 8 then i = P1 + col - 1
  elseif row == 2 and col >= 1 and col <= 5 then i = SH1 + col - 1
  else return false end
  check_catch(self)
  local cur = self:get(i)
  if not cur then return true end
  local prev = self.last[i]
  self.last[i] = t
  if not self.caught[i] then
    local crossed = prev and (prev - cur) * (t - cur) <= 0
    if math.abs(t - cur) <= 0.5 / 127 + 1e-6 or crossed then
      self.caught[i] = true
      self.kpos[i] = nil
    else
      self.kpos[i] = t
      mark(self, i, t)
      return true
    end
  end
  self:set(i, t)
  mark(self, i)
  return true
end

------------------------------------------------------------------------------------------------------------------------
-- drawing

local function bar(b, x, y, i, frac, lvl, knob_t)
  F.rect(b, x + 1, y, 14, 3, 1)
  local w = math.floor(frac * 14 + 0.5)
  if bipolar(i) then
    local mid = x + 8
    local o = math.floor((frac - 0.5) * 14 + 0.5)
    if o > 0 then F.rect(b, mid, y, o, 3, lvl) elseif o < 0 then F.rect(b, mid + o, y, -o, 3, lvl) end
    F.px(b, mid, y + 3, 4)
  elseif w > 0 then
    F.rect(b, x + 1, y, w, 3, lvl)
  end
  if knob_t then
    local blink = math.floor(util.time() * 6) % 2 == 0
    F.rect(b, x + 1 + math.floor(knob_t * 13 + 0.5), y - 1, 1, 5, blink and 15 or 6)
  end
end

local function cell(self, b, i, x, y)
  local label = self:label(i)
  local focus = i == self.sel
  if not label then
    F.text_c(b, x + 8, y, "-", 2)
    return
  end
  if focus then
    F.rect(b, x, y - 1, 16, 7, 15)
    F.text_c(b, x + 8, y, short(label), 0)
  else
    F.text_c(b, x + 8, y, short(label), 6)
  end
  bar(b, x, y + 7, i, self:get(i), focus and 15 or 9, self.kpos[i])
end

-- Draws the page into rows 9-63 of b (clears them first).
function Page:draw(b)
  check_catch(self)
  local k = self.kit
  local now = util.time()
  F.clear(b, 8, 63)
  -- voice tabs
  for v = 1, k.VOICES do
    local x = (v - 1) * 16
    local e = k:engine_of(v)
    local name = e and e.short or "--"
    local muted = self.muted and self.muted(v)
    local hit = e and k.hit_at[v] and now - k.hit_at[v] < 0.1
    if v == k.selected then
      F.rect(b, x, 9, 15, 7, hit and 8 or 15)
      F.text_c(b, x + 8, 10, name, 0)
    else
      if hit then F.rect(b, x, 9, 15, 7, 5) end
      F.text_c(b, x + 8, 10, name, (not e or muted) and 2 or (hit and 15 or 6))
    end
  end
  -- engine and note
  local x = k.voices[k.selected]
  local eng = k.selected .. " " .. k.engine_label(x.engine)
  if self.sel == ENGINE then
    F.rect(b, 0, 18, F.width(eng) + 2, 7, 15)
    F.text(b, 1, 19, eng, 0)
  else
    F.text(b, 1, 19, eng, 15)
  end
  local note = musicutil.note_num_to_name(x.note, true)
  if self.sel == NOTE then
    F.rect(b, 126 - F.width(note), 18, F.width(note) + 2, 7, 15)
    F.text_r(b, 127, 19, note, 0)
  else
    F.text_r(b, 127, 19, note, 6)
    F.text_r(b, 125 - F.width(note), 19, "NOTE", 3)
  end
  if x.engine == "off" then
    F.text_c(b, 64, 36, "VOICE OFF", 4)
  else
    for c = 1, 8 do cell(self, b, P1 + c - 1, (c - 1) * 16, 28) end
    for c = 1, 5 do cell(self, b, SH1 + c - 1, (c - 1) * 16, 40) end
  end
  -- the focused control
  F.dotted(b, 50, 0, 127, 2)
  local label = self:label(self.sel)
  if label then
    F.text(b, 0, 55, string.upper(label), 8)
    F.text_r(b, 127, 53, F.fit(string.upper(self:text(self.sel)), 12), 15, 2)
  end
end

-- A pop-up for the control touched last (for hosts while the page isn't shown): name, value, a bar over the range,
-- and while a knob hasn't picked up, a blinking tick where it is and which way to turn it. Returns the region it drew
-- (x, y, w, h) for the host to poke, or nil when nothing was touched lately.
function Page:popup(b)
  local T = self.touch
  if util.time() - T.at > (T.knob and PICKUP_TIME or POPUP_TIME) then return nil end
  check_catch(self)
  local i = T.i
  local label = self:label(i)
  if not label then return nil end
  local x, y = F.box(b, 104, 40)
  F.rect(b, x + 1, y + 1, 102, 38, 0)
  F.text(b, x + 4, y + 4, F.fit(self.kit.selected .. " " .. string.upper(label), 11), 8)
  F.text_r(b, x + 100, y + 3, F.fit(string.upper(self:text(i)), 7), 15, 2)
  local bx, bw, by = x + 6, 92, y + 19
  local frac = self:get(i)
  F.rect(b, bx, by, bw, 6, 2)
  if bipolar(i) then
    local mid = bx + bw // 2
    local o = math.floor((frac - 0.5) * bw + 0.5)
    local lvl = T.knob and 6 or 13
    if o > 0 then F.rect(b, mid, by + 1, o, 4, lvl) elseif o < 0 then F.rect(b, mid + o, by + 1, -o, 4, lvl) end
  else
    local fw = math.floor(frac * bw + 0.5)
    if fw > 0 then F.rect(b, bx, by + 1, fw, 4, T.knob and 6 or 13) end
  end
  if T.knob then
    local kx = bx + math.floor(T.knob * (bw - 1) + 0.5)
    F.rect(b, kx, by - 2, 1, 10, math.floor(util.time() * 6) % 2 == 0 and 15 or 8)
    F.text_c(b, 64, by + 10, "KNOB " .. (T.knob < frac and "< " or "> ") .. string.upper(self:text_at(i, T.knob)), 15)
  else
    F.text(b, bx, by + 10, F.fit(string.upper(self:text_at(i, 0)), 10), 4)
    F.text_r(b, bx + bw, by + 10, F.fit(string.upper(self:text_at(i, 1)), 10), 4)
  end
  return x - 1, y - 1, 106, 42
end

return Page
