-- The standalone script's files (docs/design.md › Standalone sequencer › Storage), as lagom's sets:
-- a pset's .pset file holds the params (the kit is params), the .set file next to it the patterns. The autosave
-- (autosave.set: patterns + every slagverk param) is written every 30 s when something changed and at exit, and
-- restored at boot.

local S = {}

local Seq                    -- lib/seq.lua, passed in (include runs a file anew each time, so it is not shared)

local AUTOSAVE_EVERY = 30
local first_param            -- index of the script's first param
local last_written
local coro

local function dir() return norns.state.data end
local function autosave_path() return dir() .. "autosave.set" end
local function set_path(number) return dir() .. norns.state.shortname .. "-" .. number .. ".set" end

local function ser(v, out)
  local t = type(v)
  if t == "number" then
    out[#out + 1] = math.type(v) == "integer" and tostring(v) or string.format("%.6g", v)
  elseif t == "string" then
    out[#out + 1] = string.format("%q", v)
  elseif t == "boolean" then
    out[#out + 1] = tostring(v)
  elseif t == "table" then
    out[#out + 1] = "{"
    local n = #v
    for i = 1, n do ser(v[i], out) out[#out + 1] = "," end
    local keys = {}
    for k in pairs(v) do
      if not (math.type(k) == "integer" and k >= 1 and k <= n) then keys[#keys + 1] = k end
    end
    table.sort(keys, function(a, b)
      if type(a) == type(b) then return a < b end
      return type(a) == "number"
    end)
    for _, k in ipairs(keys) do
      if type(k) == "string" and k:match("^[%a_][%w_]*$") then
        out[#out + 1] = k .. "="
      else
        out[#out + 1] = "["
        ser(k, out)
        out[#out + 1] = "]="
      end
      ser(v[k], out)
      out[#out + 1] = ",\n"
    end
    out[#out + 1] = "}"
  else
    out[#out + 1] = "nil"
  end
end

local function encode(t)
  local out = { "return " }
  ser(t, out)
  out[#out + 1] = "\n"
  return table.concat(out)
end

local function write_atomic(path, text)
  local tmp = path .. ".tmp"
  local f = io.open(tmp, "w")
  if not f then print("slagverk: cannot write " .. path) return false end
  f:write(text)
  f:close()
  os.rename(tmp, path)
  return true
end

local function read_file(path)
  local f = io.open(path, "r")
  if not f then return nil end
  local text = f:read("a")
  f:close()
  local chunk, err = load(text, "=" .. path, "t", {})
  if not chunk then print("slagverk: bad file " .. path .. ": " .. err) return nil end
  local ok, d = pcall(chunk)
  if not ok or type(d) ~= "table" then print("slagverk: bad file " .. path) return nil end
  return d
end

local function param_values()
  local v = {}
  for i = first_param, #params.params do
    local p = params.params[i]
    if p.id and p.save and p.t ~= params.tTRIGGER and p.t ~= params.tSEPARATOR and p.t ~= params.tGROUP then
      v[p.id] = p:get()
    end
  end
  return v
end

-- In param order, so a voice's engine is set before its knobs.
local function restore_params(v)
  for i = first_param, #params.params do
    local p = params.params[i]
    if p.id and v[p.id] ~= nil then params:set(p.id, v[p.id]) end
  end
end

function S.init(seq, first)
  Seq, first_param = seq, first
  util.make_dir(dir())
end

function S.autosave()
  local text = encode({ version = 1, seq = Seq.export(), params = param_values() })
  if text == last_written then return end
  if write_atomic(autosave_path(), text) then last_written = text end
end

-- Boot: picks up where we left off. True when something was restored.
function S.load_autosave()
  local d = read_file(autosave_path())
  if not d then return false end
  if d.params then restore_params(d.params) end
  Seq.import(d.seq)
  return true
end

function S.start()
  coro = clock.run(function()
    while true do
      clock.sleep(AUTOSAVE_EVERY)
      S.autosave()
    end
  end)
end

function S.stop()
  if coro then clock.cancel(coro) coro = nil end
end

function S.hook_psets()
  params.action_write = function(_, _, number)
    if number then write_atomic(set_path(number), encode({ version = 1, seq = Seq.export() })) end
  end
  params.action_read = function(_, _, number)
    if not number then return end
    local d = read_file(set_path(number))
    if d then Seq.import(d.seq) end
  end
  params.action_delete = function(_, _, number)
    if number then os.remove(set_path(number)) end
  end
end

return S
