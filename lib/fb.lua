-- Drawing into a 128x64 framebuffer of screen levels (0-15), lagom's style: a frame is drawn in Lua into a flat table
-- (index y * 128 + x + 1) and sent with one screen.poke, because every screen.* call goes through a queue locked
-- against the screen thread and a frame of hundreds of calls can stall the clock loop by 10-25 ms.
-- The buffer belongs to the caller (a host passes its own); every function takes it first.

local F = {}

function F.new()
  local b = {}
  for k = 1, 128 * 64 do b[k] = 0 end
  return b
end

-- Clears rows y0..y1 (default the whole buffer).
function F.clear(b, y0, y1)
  for k = (y0 or 0) * 128 + 1, ((y1 or 63) + 1) * 128 do b[k] = 0 end
end

function F.rect(b, x, y, w, h, lvl)
  x, y = math.floor(x), math.floor(y)
  local x0, x1 = math.max(0, x), math.min(127, x + w - 1)
  for j = math.max(0, y), math.min(63, y + h - 1) do
    local row = j * 128 + 1
    for i = x0, x1 do b[row + i] = lvl end
  end
end

function F.px(b, x, y, lvl)
  if x >= 0 and x < 128 and y >= 0 and y < 64 then b[y * 128 + x + 1] = lvl end
end

function F.frame(b, x, y, w, h, lvl)
  F.rect(b, x, y, w, 1, lvl)
  F.rect(b, x, y + h - 1, w, 1, lvl)
  F.rect(b, x, y, 1, h, lvl)
  F.rect(b, x + w - 1, y, 1, h, lvl)
end

function F.dotted(b, y, x0, x1, lvl)
  for x = x0 or 0, x1 or 127, 2 do F.px(b, x, y, lvl or 2) end
end

-- 3x5 pixel font (rows top to bottom, 3 bits each), 4 px per glyph; lowercase draws as uppercase.
local GLYPHS = {
  A = "010101111101101", B = "110101110101110", C = "011100100100011", D = "110101101101110",
  E = "111100110100111", F = "111100110100100", G = "011100101101011", H = "101101111101101",
  I = "111010010010111", J = "001001001101010", K = "101101110101101", L = "100100100100111",
  M = "101111111101101", N = "110101101101101", O = "010101101101010", P = "110101110100100",
  Q = "010101101110011", R = "110101110101101", S = "011100010001110", T = "111010010010010",
  U = "101101101101111", V = "101101101101010", W = "101101111111101", X = "101101010101101",
  Y = "101101010010010", Z = "111001010100111",
  ["0"] = "111101101101111", ["1"] = "010110010010111", ["2"] = "110001010100111",
  ["3"] = "110001010001110", ["4"] = "101101111001001", ["5"] = "111100110001110",
  ["6"] = "011100111101111", ["7"] = "111001010010010", ["8"] = "111101111101111",
  ["9"] = "111101111001110",
  [" "] = "000000000000000", ["."] = "000000000000010", [":"] = "000010000010000",
  ["-"] = "000000111000000", ["+"] = "000010111010000", ["*"] = "000101010101000",
  ["/"] = "001001010100100", ["%"] = "101001010100101", [">"] = "100010001010100",
  ["<"] = "001010100010001", ["|"] = "010010010010010", ["#"] = "101111101111101",
  ["?"] = "110001010000010", ["("] = "010100100100010", [")"] = "010001001001010",
  ["="] = "000111000111000", ["^"] = "010101000000000", ["_"] = "000000000000111",
  ["["] = "110100100100110", ["]"] = "011001001001011", ["!"] = "010010010000010",
  [","] = "000000000010100", ["'"] = "010010000000000",
}
local GLYPH_PX = {}
for ch, bits in pairs(GLYPHS) do
  local list = {}
  for r = 0, 4 do
    for c = 0, 2 do
      if bits:sub(r * 3 + c + 1, r * 3 + c + 1) == "1" then list[#list + 1] = { c, r } end
    end
  end
  GLYPH_PX[ch] = list
end

local function glyph_of(ch) return GLYPH_PX[ch] or GLYPH_PX[string.upper(ch)] or GLYPH_PX["?"] end

local function clean(s) return (tostring(s):gsub("[\128-\255]", "")) end

function F.width(s, scale)
  scale = scale or 1
  return #clean(s) * 4 * scale - scale
end

-- Text with its top-left at (x, y); scale 2 = 6x10 glyphs.
function F.text(b, x, y, s, lvl, scale)
  s = clean(s)
  scale = scale or 1
  x, y = math.floor(x), math.floor(y)
  for k = 1, #s do
    local g = glyph_of(s:sub(k, k))
    if scale == 1 then
      if x >= 0 and x <= 124 and y >= 0 and y <= 58 then
        local base = y * 128 + x + 1
        for n = 1, #g do b[base + g[n][2] * 128 + g[n][1]] = lvl end
      else
        for n = 1, #g do F.px(b, x + g[n][1], y + g[n][2], lvl) end
      end
    else
      for n = 1, #g do F.rect(b, x + g[n][1] * scale, y + g[n][2] * scale, scale, scale, lvl) end
    end
    x = x + 4 * scale
  end
end

function F.text_r(b, x, y, s, lvl, scale) F.text(b, x - F.width(s, scale), y, s, lvl, scale) end
function F.text_c(b, x, y, s, lvl, scale) F.text(b, x - F.width(s, scale) // 2, y, s, lvl, scale) end

-- Cuts s to at most n characters.
function F.fit(s, n)
  s = clean(s)
  return #s > n and s:sub(1, math.max(0, n)) or s
end

-- A centred box with a 1 px border over a cleared margin; returns its top-left.
function F.box(b, w, h)
  local x, y = (128 - w) // 2, (64 - h) // 2
  F.rect(b, x - 1, y - 1, w + 2, h + 2, 0)
  F.frame(b, x, y, w, h, 15)
  return x, y
end

-- Sends the region (x, y, w, h) of the buffer to the screen (call screen.update after).
function F.poke(b, x, y, w, h)
  x, y, w, h = x or 0, y or 0, w or 128, h or 64
  if x == 0 and w == 128 then
    screen.poke(0, y, 128, h, string.char(table.unpack(b, y * 128 + 1, (y + h) * 128)))
    return
  end
  local rows = {}
  for j = y, y + h - 1 do
    local k = j * 128 + x + 1
    rows[#rows + 1] = string.char(table.unpack(b, k, k + w - 1))
  end
  screen.poke(x, y, w, h, table.concat(rows))
end

return F
