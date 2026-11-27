-- slagverk as a library (docs/design.md › As a library). A host script:
--
--   local Slagverk = include("slagverk/lib/slagverk")
--   if Slagverk.check() then engine.name = "Slagverk" end   -- top level, before norns loads the engine
--   function init()
--     if Slagverk.problem() then ... end                   -- "restart" or "no plugin": show it, don't make kits
--     kit = Slagverk.Kit.new{ prefix = "drums1_", name = "drums 1", preset = "909" }
--     kit:add_params()                                      -- optional
--     kit:trig(1, 0.8)
--     host_set.kit = kit:state()  ...  kit:load_state(host_set.kit)
--   end
--
-- Include only this file (not lib/kit directly): it keeps the one list of engine kit ids in use.

local S = {}

-- The library's API version. Bumped when a change breaks hosts (they check S.API >= the version they were written for).
S.API = 2  -- 2: voice notes (kit:trig_note, voice_of_note, set_note)

S.plugin = include("slagverk/lib/plugin")
S.voices = include("slagverk/lib/voices")
S.Kit = include("slagverk/lib/kit")

-- Installs the plugin when needed; true when the engine can load now (see lib/plugin.lua).
function S.check() return S.plugin.check() end

-- nil, "restart" or "no plugin".
function S.problem() return S.plugin.problem end

-- True when the Slagverk engine is running.
function S.ready() return S.Kit.ready() end

return S
