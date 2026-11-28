-- slagverk's UGen plugin and engine availability (docs/design.md › Installing the plugin).
--
-- scsynth on norns loads plugins only from its own folders, not from ~/dust, so SlagverkUGens.so is copied into the
-- user Extensions folder when it is missing or differs from the one in the script folder. sclang compiles the engine
-- class from ~/dust, but only at boot. Either change needs SYSTEM > RESTART.
--
-- Call P.check() at the top level of a script, before norns loads the engine, and set engine.name only when it
-- returns true:
--   local P = include("slagverk/lib/plugin")
--   if P.check() then engine.name = "Slagverk" end

local P = {}

P.src = _path.code .. "slagverk/ugens/bin/SlagverkUGens.so"
P.dir = "/home/we/.local/share/SuperCollider/Extensions/slagverk"
P.dst = P.dir .. "/SlagverkUGens.so"

-- nil, or why the engine can't run yet ("restart", "no plugin").
P.problem = nil

local function sh(cmd) return os.execute(cmd) == true end

-- Installs the plugin when needed. True when the engine can load now.
function P.check()
  P.problem = nil
  if not util.file_exists(P.src) then
    P.problem = "no plugin"
    print("slagverk: " .. P.src .. " is missing")
    return false
  end
  if not sh(string.format("cmp -s '%s' '%s'", P.src, P.dst)) then
    if sh(string.format("mkdir -p '%s' && cp '%s' '%s'", P.dir, P.src, P.dst)) then
      print("slagverk: plugin installed in " .. P.dir .. ", restart needed")
    else
      print("slagverk: could not copy the plugin to " .. P.dir)
    end
    P.problem = "restart"
    return false
  end
  -- an empty list means "not known yet": at boot norns resumes the last script before sclang reports its
  -- engines. norns' own engine loader treats it the same way (engine.lua).
  local names = engine.names or {}
  if #names > 0 and not tab.contains(names, "Slagverk") then
    P.problem = "restart"
    print("slagverk: engine not compiled yet, restart needed")
    return false
  end
  return true
end

return P
