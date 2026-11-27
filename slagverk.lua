-- slagverk
-- 808/909 drum machine
--
-- step 2 test script (#3):
-- K3 play/stop the test beat
-- K2 + K3 hit the selected voice
-- E1 voice, E2 knob, E3 value
-- kits: PARAMS > slagverk

local Slagverk = include("slagverk/lib/slagverk")
if Slagverk.check() then engine.name = "Slagverk" end

local kit = nil
local beat = nil
local cursor = 1      -- 1-8 = P1-P8, 9-13 = level, tune, pan, choke, tape
local k2 = false

local function play()
  -- 16ths: kick 1/5/9/13, snare 5/13, closed hat on 8ths, open hat on the last 16th (chokes with the closed hat)
  local step = 0
  while true do
    clock.sync(1 / 4)
    local s = step % 16
    if s % 4 == 0 then kit:trig(1, s == 0 and 1 or 0.8) end
    if s == 4 or s == 12 then kit:trig(2, 0.9) end
    if s % 2 == 0 then kit:trig(3, 0.7) end
    if s == 14 then kit:trig(4, 0.7) end
    step = step + 1
  end
end

local function control(c)
  if c <= 8 then return kit:knob_label(c), kit:knob_text(c) end
  return kit:shared_label(c - 8), kit:shared_text(c - 8)
end

function init()
  _slagverk = { S = Slagverk }
  if Slagverk.problem() then redraw() return end
  kit = Slagverk.Kit.new{ prefix = "kit_", name = "slagverk" }
  kit:add_params()
  _slagverk.kit = kit
  redraw()
  print("slagverk: init ok")
end

function enc(n, d)
  if not kit then return end
  if n == 1 then
    kit:select(kit.selected + d)
  elseif n == 2 then
    cursor = util.clamp(cursor + d, 1, 13)
  elseif n == 3 then
    if cursor <= 8 then kit:delta_knob(cursor, d * 0.01) else kit:delta_shared(cursor - 8, d * 0.01) end
  end
  redraw()
end

function key(n, z)
  if not kit then return end
  if n == 2 then k2 = z == 1 end
  if z == 0 then return end
  if n == 3 then
    if k2 then
      kit:trig(kit.selected, 1)
    elseif beat then
      clock.cancel(beat)
      beat = nil
    else
      beat = clock.run(play)
    end
  end
  redraw()
end

function redraw()
  screen.clear()
  screen.level(15)
  screen.move(2, 8)
  if Slagverk.problem() == "restart" then
    screen.text("SYSTEM > RESTART needed")
  elseif Slagverk.problem() then
    screen.text("plugin missing")
  elseif kit then
    local v = kit.selected
    screen.text(v .. " " .. Slagverk.Kit.engine_label(kit.voices[v].engine))
    screen.move(126, 8)
    screen.text_right(beat and "playing" or "stopped")
    -- two columns: P1-P8 left, shared right
    for c = 1, 13 do
      local col, row = c <= 8 and 0 or 1, c <= 8 and c or c - 8
      local label, text = control(c)
      screen.level(c == cursor and 15 or 4)
      screen.move(2 + col * 64, 8 + row * 7)
      screen.text(label and (label .. " " .. text) or ((c <= 8 and "P" .. c or Slagverk.Kit.SHARED_LABELS[c - 8]) .. " -"))
    end
  end
  screen.update()
end

function cleanup()
  if beat then clock.cancel(beat) end
end
