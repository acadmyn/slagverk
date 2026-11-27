-- The standalone x0x sequencer (docs/design.md › Standalone sequencer). Not part of the library: hosts have their own.
--
-- 16 patterns, each 8 voice rows + an accent row of up to 64 on/off steps, with its own length (1-64), scale and
-- swing (50-75 %), and `next` (the pattern that follows when it ends: chaining; nil = loop). Normal steps play at
-- velocity 1 - accent amount, accented steps at 1.
--
-- One loop at PPQN ticks per beat on the norns system clock (lagom's: clock.sync per tick, no burst catch-up after a
-- clock jump). The current step is due at its grid tick, plus the swing delay on odd steps (0-based); then the grid
-- moves on by the current pattern's step length. A pattern chosen while playing waits for the current one to end.

local Seq = {}

Seq.PPQN = 96
Seq.PATTERNS = 16
Seq.MAX_STEPS = 64
Seq.ROWS = 9                -- 8 voices + accent
Seq.ACCENT = 9
Seq.SCALES = { "1/16", "1/32", "1/8T", "1/16T" }
Seq.SCALE_TICKS = { 24, 12, 32, 16 }

Seq.patterns = {}
Seq.current = 1             -- the playing (and edited) pattern
Seq.queued = nil            -- chosen while playing, starts when the current one ends
Seq.playing = false
Seq.pos = 0                 -- 0-based step of the current pattern that plays next (or last played, see Seq.shown)
Seq.shown = nil             -- 1-based step last played, for the screen (nil when stopped)
Seq.accent = 0.3            -- accent amount
Seq.on_change = nil         -- called after something changes that the screen shows
Seq.muted = {}              -- voice -> true: the sequencer doesn't play it (not saved)

local kit
local coro
local last_tick, base, start_at

function Seq.new_pattern()
  local p = { length = 16, scale = 1, swing = 50, next = nil, rows = {} }
  for r = 1, Seq.ROWS do
    p.rows[r] = {}
    for s = 1, Seq.MAX_STEPS do p.rows[r][s] = false end
  end
  return p
end

function Seq.init(k)
  kit = k
  for i = 1, Seq.PATTERNS do Seq.patterns[i] = Seq.new_pattern() end
end

local function pattern() return Seq.patterns[Seq.current] end

local function changed() if Seq.on_change then Seq.on_change() end end

local function swing_ticks(p, pos)
  if pos % 2 == 0 then return 0 end
  local div = Seq.SCALE_TICKS[p.scale]
  return math.floor((p.swing / 50 - 1) * div + 0.5)
end

local function play_step(p, pos)
  local s = pos + 1
  local vel = p.rows[Seq.ACCENT][s] and 1 or (1 - Seq.accent)
  for v = 1, 8 do
    if p.rows[v][s] and not Seq.muted[v] then kit:trig(v, vel) end
  end
  Seq.shown = s
end

-- After the step at pos played: the next step, or the pattern's end (queued pattern, then chain, else loop).
local function advance(p)
  base = base + Seq.SCALE_TICKS[p.scale]
  Seq.pos = Seq.pos + 1
  if Seq.pos >= p.length then
    Seq.pos = 0
    if Seq.queued then
      Seq.current, Seq.queued = Seq.queued, nil
    elseif p.next then
      Seq.current = p.next
    end
  end
end

local function tick(t)
  if not Seq.playing then return end
  if start_at then
    if t < start_at then return end
    base, start_at = start_at, nil
  end
  -- a step whose time has come (several only if the pattern or its scale changed under us)
  for _ = 1, 4 do
    local p = pattern()
    if Seq.pos >= p.length then Seq.pos = 0 end  -- the length was shortened under the playhead
    if t < base + swing_ticks(p, Seq.pos) then break end
    play_step(p, Seq.pos)
    advance(p)
    changed()
  end
end

local function loop()
  while true do
    clock.sync(1 / Seq.PPQN)
    local now = math.floor(clock.get_beats() * Seq.PPQN + 0.5)
    if last_tick == nil or now <= last_tick - Seq.PPQN or now - last_tick > Seq.PPQN then
      -- first run, or the clock jumped (reset, tempo source change): no burst of catch-up steps
      last_tick = now - 1
      if Seq.playing and not start_at then base = now end
    end
    for t = last_tick + 1, now do tick(t) end
    if now > last_tick then last_tick = now end
  end
end

function Seq.start_loop()
  if not coro then coro = clock.run(loop) end
end

function Seq.stop_loop()
  if coro then clock.cancel(coro) coro = nil end
end

-- Plays from step 1 of the current pattern on the next beat, or at once (`now`: an external start, which also
-- restarts a playing sequence).
function Seq.play(now_)
  if Seq.playing and not now_ then return end
  local now = math.floor(clock.get_beats() * Seq.PPQN + 0.5)
  start_at = now_ and now + 1 or (now // Seq.PPQN + 1) * Seq.PPQN
  Seq.pos = 0
  Seq.shown = nil
  Seq.playing = true
  changed()
end

function Seq.stop()
  Seq.playing = false
  Seq.queued = nil
  Seq.shown = nil
  Seq.pos = 0
  start_at = nil
  changed()
end

function Seq.toggle() if Seq.playing then Seq.stop() else Seq.play() end end

-- Chooses a pattern: at once when stopped, at the current pattern's end when playing.
function Seq.select(n)
  n = util.clamp(n, 1, Seq.PATTERNS)
  if Seq.playing and n ~= Seq.current then
    Seq.queued = n
  else
    Seq.current, Seq.queued = n, nil
  end
  changed()
end

------------------------------------------------------------------------------------------------------------------------
-- editing (the current pattern)

function Seq.get(row, s) return pattern().rows[row][s] end

function Seq.toggle_step(row, s)
  local r = pattern().rows[row]
  r[s] = not r[s]
  changed()
end

function Seq.set_length(n) pattern().length = util.clamp(n, 1, Seq.MAX_STEPS) changed() end
function Seq.set_scale(n) pattern().scale = util.clamp(n, 1, #Seq.SCALES) changed() end
function Seq.set_swing(n) pattern().swing = util.clamp(n, 50, 75) changed() end

-- The pattern after the current one ends: nil (loop) or 1-16.
function Seq.set_next(n)
  pattern().next = (n and n >= 1 and n <= Seq.PATTERNS and n ~= Seq.current) and n or nil
  changed()
end

function Seq.copy(from, to)
  if from == to then return end
  local a, b = Seq.patterns[from], Seq.new_pattern()
  b.length, b.scale, b.swing, b.next = a.length, a.scale, a.swing, a.next
  for r = 1, Seq.ROWS do
    for s = 1, Seq.MAX_STEPS do b.rows[r][s] = a.rows[r][s] end
  end
  Seq.patterns[to] = b
  changed()
end

function Seq.clear(n)
  Seq.patterns[n or Seq.current] = Seq.new_pattern()
  changed()
end

------------------------------------------------------------------------------------------------------------------------
-- storage: rows as "x.x." strings

function Seq.export()
  local t = { current = Seq.current, patterns = {} }
  for i, p in ipairs(Seq.patterns) do
    local rows = {}
    for r = 1, Seq.ROWS do
      local c = {}
      for s = 1, Seq.MAX_STEPS do c[s] = p.rows[r][s] and "x" or "." end
      rows[r] = table.concat(c):gsub("%.+$", "")
    end
    t.patterns[i] = { length = p.length, scale = p.scale, swing = p.swing, next = p.next, rows = rows }
  end
  return t
end

function Seq.import(t)
  if type(t) ~= "table" then return end
  for i = 1, Seq.PATTERNS do
    local d, p = (t.patterns or {})[i], Seq.new_pattern()
    if type(d) == "table" then
      p.length = util.clamp(math.floor(tonumber(d.length) or 16), 1, Seq.MAX_STEPS)
      p.scale = util.clamp(math.floor(tonumber(d.scale) or 1), 1, #Seq.SCALES)
      p.swing = util.clamp(tonumber(d.swing) or 50, 50, 75)
      local nx = tonumber(d.next)
      p.next = (nx and nx >= 1 and nx <= Seq.PATTERNS and nx ~= i) and math.floor(nx) or nil
      for r = 1, Seq.ROWS do
        local str = (d.rows or {})[r]
        if type(str) == "string" then
          for s = 1, math.min(#str, Seq.MAX_STEPS) do p.rows[r][s] = str:sub(s, s) == "x" end
        end
      end
    end
    Seq.patterns[i] = p
  end
  Seq.queued = nil
  Seq.current = util.clamp(math.floor(tonumber(t.current) or 1), 1, Seq.PATTERNS)
  changed()
end

return Seq
