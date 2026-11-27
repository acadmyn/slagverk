-- slagverk
-- 808/909 drum machine
--
-- E1 page: steps / pattern / voice
-- K2 play/stop, hold K2+E3 pattern
-- steps: E2 step, E3 row,
--   K3 on/off, K2+K3 hit voice
-- pattern: E2 field, E3 value
-- voice: E2 control, E3 value,
--   K3 hit, K2+E2 voice
-- midimix: PARAMS > midimix
-- kit: PARAMS > kit

local Slagverk = include("slagverk/lib/slagverk")
if Slagverk.check() then engine.name = "Slagverk" end

local Seq = include("slagverk/lib/seq")
local Store = include("slagverk/lib/store")
local UI = include("slagverk/lib/ui")
local Mix = include("slagverk/lib/midimix")

local kit = nil
local redraw_coro = nil

function init()
  _slagverk = { S = Slagverk }
  if Slagverk.problem() then redraw() return end

  local first = #params.params + 1
  params:add_separator("slagverk", "slagverk")
  params:add_control("accent", "accent", controlspec.new(0, 1, "lin", 0, 0.3, "", 0.01),
    function(p) return string.format("%d%%", math.floor(p:get() * 100 + 0.5)) end)
  params:set_action("accent", function(x) Seq.accent = x UI.dirty() end)
  kit = Slagverk.Kit.new{ prefix = "kit_", name = "kit" }
  kit:add_params()

  Seq.init(kit)
  Seq.accent = params:get("accent")
  Seq.on_change = function() UI.dirty() Mix.update_leds() end
  local page = Slagverk.Page.new(kit)
  page.muted = function(v) return Seq.muted[v] end
  Mix.init(Seq, kit, page, UI.dirty)
  UI.init(Seq, kit, Slagverk.Kit, page)
  Store.init(Seq, first)
  Store.hook_psets()
  if Store.load_autosave() then print("slagverk: restored autosave") end
  params:lookup_param("midimix"):bang()

  -- follow the system clock's transport (MIDI start/stop, Link)
  clock.transport.start = function() Seq.play(true) end
  clock.transport.stop = function() Seq.stop() end

  Seq.start_loop()
  Store.start()
  redraw_coro = clock.run(function()
    while true do
      clock.sleep(1 / 15)
      UI.redraw()
    end
  end)
  _slagverk = { S = Slagverk, kit = kit, Seq = Seq, Store = Store, UI = UI, Mix = Mix, page = page }
  print("slagverk: init ok")
end

function enc(n, d) if kit then UI.enc(n, d) end end

function key(n, z) if kit then UI.key(n, z) end end

function redraw()
  if kit then
    UI.redraw(true)
    return
  end
  screen.clear()
  screen.level(15)
  screen.move(2, 12)
  screen.text("slagverk")
  screen.move(2, 30)
  screen.text(Slagverk.problem() == "restart" and "SYSTEM > RESTART needed" or "plugin missing")
  screen.update()
end

function cleanup()
  if redraw_coro then clock.cancel(redraw_coro) end
  if kit then
    Store.stop()
    Seq.stop_loop()
    Store.autosave()
    Mix.cleanup()
  end
end
