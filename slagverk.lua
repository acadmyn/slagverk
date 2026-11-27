-- slagverk
-- 808/909 drum machine
--
-- step 1 test script: K3 plays a
-- test beat on kit 1, K2 stops.

local P = include("slagverk/lib/plugin")
if P.check() then engine.name = "Slagverk" end

local VOICES = { "SlagBd808", "SlagSd808", "SlagCh808", "SlagOh808", "SlagClap808", "SlagTom808", "SlagCy808", "SlagCb808" }
local beat = nil

local function play()
  -- 16ths: kick 1/5/9/13, snare 5/13, closed hat on 8ths, open hat on the last 16th (chokes with the closed hat)
  local step = 0
  while true do
    clock.sync(1 / 4)
    local s = step % 16
    if s % 4 == 0 then engine.trig(1, 1, s == 0 and 1 or 0.8) end
    if s == 4 or s == 12 then engine.trig(1, 2, 0.9) end
    if s % 2 == 0 then engine.trig(1, 3, 0.7) end
    if s == 14 then engine.trig(1, 4, 0.7) end
    step = step + 1
  end
end

function init()
  _slagverk = { P = P }
  if P.problem then redraw() return end
  engine.kit_new(1)
  for v, name in ipairs(VOICES) do engine.voice(1, v, name) end
  engine.choke(1, 3, 1)
  engine.choke(1, 4, 1)
  redraw()
  print("slagverk: init ok")
end

function key(n, z)
  if z == 0 or P.problem then return end
  if n == 3 and not beat then beat = clock.run(play) end
  if n == 2 and beat then clock.cancel(beat) beat = nil end
  redraw()
end

function redraw()
  screen.clear()
  screen.level(15)
  screen.move(4, 12)
  screen.text("slagverk")
  screen.move(4, 30)
  if P.problem == "restart" then
    screen.text("SYSTEM > RESTART needed")
  elseif P.problem then
    screen.text("plugin missing")
  else
    screen.text(beat and "playing (K2 stop)" or "K3 play")
  end
  screen.update()
end

function cleanup()
  if beat then clock.cancel(beat) end
end
