-- The standalone script's screen, keys and encoders.
--
-- E1 page: STEPS, PATTERN, VOICE. K2 play/stop (on release, unless it was held for a combo). Hold K2 + E3: pattern.
--   STEPS    E2 step, E3 row (8 voices + accent), K3 step on/off. K2+K3 hit the row's voice, K2+E2 jump 16 steps.
--   PATTERN  E2 field, E3 value, K3 run (copy, clear: press twice).
--   VOICE    E2 control, E3 value, K3 hit. K2+E2 voice. (Until the voice page, #5.)

local UI = {}

local Seq, kit, Kit
local PAGES = { "STEPS", "PATTERN", "VOICE" }
local page = 1
local cur_step, cur_row = 1, 1
local field = 1
local control = 1          -- VOICE: 1-8 = P1-P8, 9-13 = shared
local copy_to = 2
local armed = nil          -- a PATTERN field waiting for its second K3
local k2_down, k2_used = false, false
local dirty = true

local FIELDS = { "pattern", "length", "scale", "swing", "then", "accent", "copy to", "clear" }

function UI.init(seq, k, kit_class)
  Seq, kit, Kit = seq, k, kit_class
end

function UI.dirty() dirty = true end

local function pattern() return Seq.patterns[Seq.current] end

local function voice_short(v)
  local e = kit:engine_of(v)
  return e and e.short or "--"
end

local function select_row(r)
  cur_row = util.clamp(r, 1, Seq.ROWS)
  if cur_row <= 8 then kit:select(cur_row) end
end

------------------------------------------------------------------------------------------------------------------------
-- input

local function pattern_field(d)
  local p = pattern()
  local f = FIELDS[field]
  if f == "pattern" then Seq.select((Seq.queued or Seq.current) + d)
  elseif f == "length" then Seq.set_length(p.length + d)
  elseif f == "scale" then Seq.set_scale(p.scale + d)
  elseif f == "swing" then Seq.set_swing(p.swing + d)
  elseif f == "then" then
    -- loop, then the other patterns in order
    local n = (p.next or 0) + d
    if n == Seq.current then n = n + d end
    if n < 0 then n = 0 end
    if n > Seq.PATTERNS then n = p.next or 0 end
    Seq.set_next(n)
  elseif f == "accent" then params:delta("accent", d)
  elseif f == "copy to" then copy_to = util.clamp(copy_to + d, 1, Seq.PATTERNS)
  end
end

function UI.enc(n, d)
  if n == 1 then
    page = util.clamp(page + d, 1, #PAGES)
    armed = nil
  elseif k2_down and n == 3 then
    k2_used = true
    Seq.select((Seq.queued or Seq.current) + d)
  elseif page == 1 then
    if n == 2 then
      local step = k2_down and 16 * d or d
      if k2_down then k2_used = true end
      cur_step = util.clamp(cur_step + step, 1, pattern().length)
    elseif n == 3 then
      select_row(cur_row + d)
    end
  elseif page == 2 then
    if n == 2 then
      field = util.clamp(field + d, 1, #FIELDS)
      armed = nil
    elseif n == 3 then
      pattern_field(d)
    end
  else
    if n == 2 and k2_down then
      k2_used = true
      kit:select(kit.selected + d)
      if kit.selected <= 8 then cur_row = kit.selected end
    elseif n == 2 then
      control = util.clamp(control + d, 1, 13)
    elseif n == 3 then
      if control <= 8 then kit:delta_knob(control, d * 0.01) else kit:delta_shared(control - 8, d * 0.01) end
    end
  end
  dirty = true
end

function UI.key(n, z)
  if n == 2 then
    if z == 1 then
      k2_down, k2_used = true, false
    else
      k2_down = false
      if not k2_used then Seq.toggle() end
    end
  elseif n == 3 and z == 1 then
    if page == 1 then
      if k2_down then
        k2_used = true
        if cur_row <= 8 then kit:trig(cur_row, 1) end
      else
        Seq.toggle_step(cur_row, cur_step)
      end
    elseif page == 2 then
      local f = FIELDS[field]
      if f == "copy to" or f == "clear" then
        if armed == f then
          if f == "copy to" then Seq.copy(Seq.current, copy_to) else Seq.clear() end
          armed = nil
        else
          armed = f
        end
      end
    else
      kit:trig(kit.selected, 1)
    end
  end
  dirty = true
end

------------------------------------------------------------------------------------------------------------------------
-- screen

local function header()
  screen.level(15)
  screen.move(0, 6)
  local s = string.format("P%02d", Seq.current)
  if Seq.queued then s = s .. string.format(">%02d", Seq.queued) end
  screen.text(s)
  screen.level(4)
  screen.move(64, 6)
  screen.text_center(PAGES[page])
  screen.level(Seq.playing and 15 or 4)
  screen.move(128, 6)
  screen.text_right((Seq.playing and "> " or "") .. math.floor(clock.get_tempo() + 0.5))
end

local function draw_steps()
  local p = pattern()
  cur_step = util.clamp(cur_step, 1, p.length)
  local first = (cur_step - 1) // 16 * 16
  local pages = (p.length - 1) // 16 + 1
  if pages > 1 then
    screen.level(4)
    screen.move(96, 6)
    screen.text_right(((first // 16) + 1) .. "/" .. pages)
  end
  for r = 1, Seq.ROWS do
    local y = 9 + (r - 1) * 6
    screen.level(r == cur_row and 15 or 4)
    screen.move(0, y + 5)
    screen.text(r == Seq.ACCENT and "AC" or voice_short(r))
    for i = 1, 16 do
      local s = first + i
      if s <= p.length then
        local x = 14 + (i - 1) * 7
        local on = p.rows[r][s]
        local playing = Seq.shown == s
        local lvl
        if on then
          lvl = playing and 15 or (r == Seq.ACCENT and 8 or 11)
        else
          lvl = playing and 5 or ((i - 1) % 4 == 0 and 3 or 1)
        end
        screen.level(lvl)
        screen.rect(x, y, 6, 5)
        screen.fill()
        if r == cur_row and s == cur_step then
          screen.level(on and 0 or 15)
          screen.rect(x + 1.5, y + 1.5, 3, 2)
          screen.stroke()
        end
      end
    end
  end
end

local function field_text(f)
  local p = pattern()
  if f == "pattern" then return string.format("%02d", Seq.current) .. (Seq.queued and string.format(" > %02d", Seq.queued) or "") end
  if f == "length" then return tostring(p.length) end
  if f == "scale" then return Seq.SCALES[p.scale] end
  if f == "swing" then return string.format("%d%%", p.swing) end
  if f == "then" then return p.next and string.format("%02d", p.next) or "loop" end
  if f == "accent" then return params:string("accent") end
  if f == "copy to" then return string.format("%02d", copy_to) .. (armed == f and "  K3 again" or "") end
  if f == "clear" then return armed == f and "K3 again" or "K3" end
end

local function draw_pattern()
  for i, f in ipairs(FIELDS) do
    local y = 15 + (i - 1) * 7
    screen.level(i == field and 15 or 4)
    screen.move(2, y)
    screen.text(f)
    screen.move(126, y)
    screen.text_right(field_text(f))
  end
end

local function draw_voice()
  local v = kit.selected
  screen.level(15)
  screen.move(0, 14)
  screen.text(v .. " " .. Kit.engine_label(kit.voices[v].engine))
  for c = 1, 13 do
    local col, row = c <= 8 and 0 or 1, c <= 8 and c or c - 8
    local label, text
    if c <= 8 then
      label, text = kit:knob_label(c), kit:knob_text(c)
    else
      label, text = kit:shared_label(c - 8), kit:shared_text(c - 8)
    end
    screen.level(c == control and 15 or 4)
    screen.move(col * 64, 14 + row * 6)
    screen.text(label and (label .. " " .. text) or ((c <= 8 and "P" .. c or Kit.SHARED_LABELS[c - 8]) .. " -"))
  end
end

function UI.redraw(force)
  if not (dirty or force) then return end
  dirty = false
  screen.clear()
  screen.font_face(1)
  screen.font_size(8)
  header()
  if page == 1 then draw_steps() elseif page == 2 then draw_pattern() else draw_voice() end
  screen.update()
end

return UI
