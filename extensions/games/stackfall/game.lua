-- Stackfall: a falling-blocks homage to the 1984 puzzle original. Original code and art.
-- Rules after the classic: a ten by twenty well; seven four-block shapes dealt from a shuffled bag; rotate, shift, soft drop and
-- hard drop; the fall speeds up every ten lines by a gravity table; one, two, three and four lines score 40, 100, 300 and 1200 times
-- the level plus one; a shape locks after a short delay on the stack; a ghost shows where the shape will land; hold and a preview.
-- The rules live in Game (no terminal, seeded); the scene draws bevelled blocks with the SDK pixel layer.
local gfx = sdk.gfx
local floor, min, max = math.floor, math.min, math.max

local W, H = 10, 20
-- Shapes as rotation states of (x, y) cells in a 4 x 4 box, the usual orientation set.
local SHAPES = {
  I = { { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }, { { 2, 0 }, { 2, 1 }, { 2, 2 }, { 2, 3 } }, { { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 2 } }, { { 1, 0 }, { 1, 1 }, { 1, 2 }, { 1, 3 } } },
  O = { { { 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 } } },
  T = { { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 1, 1 }, { 2, 1 }, { 1, 2 } }, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 1, 2 } }, { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, 2 } } },
  S = { { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } }, { { 1, 0 }, { 1, 1 }, { 2, 1 }, { 2, 2 } }, { { 1, 1 }, { 2, 1 }, { 0, 2 }, { 1, 2 } }, { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 2 } } },
  Z = { { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } }, { { 2, 0 }, { 1, 1 }, { 2, 1 }, { 1, 2 } }, { { 0, 1 }, { 1, 1 }, { 1, 2 }, { 2, 2 } }, { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 0, 2 } } },
  J = { { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 2, 0 }, { 1, 1 }, { 1, 2 } }, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 2, 2 } }, { { 1, 0 }, { 1, 1 }, { 0, 2 }, { 1, 2 } } },
  L = { { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 2 } }, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 0, 2 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 1, 2 } } },
}
local ORDER = { "I", "O", "T", "S", "Z", "J", "L" }
-- frames (at 60 per second) per row of fall at each level, as in the original's table, then 1
local GRAVITY = { [0] = 48, 43, 38, 33, 28, 23, 18, 13, 8, 6, 5, 5, 5, 4, 4, 4, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 }
local LINE_POINTS = { 40, 100, 300, 1200 }
local LOCK_DELAY, MAX_RESETS = 0.5, 15

Game = {}
Game.__index = Game
Game.W, Game.H, Game.SHAPES, Game.ORDER, Game.GRAVITY = W, H, SHAPES, ORDER, GRAVITY

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.board = {}
  for y = 0, H - 1 do g.board[y] = {} end
  g.score, g.lines, g.level, g.attract = 0, 0, 0, attract or false
  g.state, g.t, g.over_t = "play", 0.0, 0.0
  g.bag, g.events = {}, {}
  g.hold, g.held = nil, false
  g.next = g:draw()
  g:spawn()
  return g
end

-- The shuffled bag: every shape once before any repeats.
function Game:draw()
  if #self.bag == 0 then
    for i, k in ipairs(ORDER) do self.bag[i] = k end
    for i = #self.bag, 2, -1 do
      local j = math.random(i)
      self.bag[i], self.bag[j] = self.bag[j], self.bag[i]
    end
  end
  return table.remove(self.bag)
end

function Game:cells(kind, rot, px, py)
  local states = SHAPES[kind]
  local out = {}
  for i, c in ipairs(states[(rot % #states) + 1]) do out[i] = { px + c[1], py + c[2] } end
  return out
end

function Game:fits(kind, rot, px, py)
  for _, c in ipairs(self:cells(kind, rot, px, py)) do
    if c[1] < 0 or c[1] >= W or c[2] >= H then return false end
    if c[2] >= 0 and self.board[c[2]][c[1]] then return false end
  end
  return true
end

function Game:spawn(kind)
  kind = kind or self.next
  if not kind then kind = self:draw() end
  if kind == self.next then self.next = self:draw() end
  self.piece = { kind = kind, rot = 0, x = 3, y = -1 }
  if not self:fits(kind, 0, 3, -1) then
    if not self:fits(kind, 0, 3, 0) then return self:die() end
    self.piece.y = 0
  end
  self.fall, self.lock, self.resets = 0.0, 0.0, 0
  self.held = false
end

function Game:die()
  self.state = "over"
  self.over_t = 0.0
  self.piece = nil
  self.events[#self.events + 1] = "gameover"
end

function Game:gravity_seconds()
  local frames = GRAVITY[min(self.level, #GRAVITY)] or 1
  return frames / 60
end

function Game:on_floor() local p = self.piece; return not self:fits(p.kind, p.rot, p.x, p.y + 1) end

function Game:try(dx, dy, drot)
  local p = self.piece
  if not p then return false end
  local nr = p.rot + drot
  local kicks = drot ~= 0 and { { 0, 0 }, { -1, 0 }, { 1, 0 }, { -2, 0 }, { 2, 0 }, { 0, -1 } } or { { 0, 0 } }
  for _, k in ipairs(kicks) do
    if self:fits(p.kind, nr, p.x + dx + k[1], p.y + dy + k[2]) then
      p.x, p.y, p.rot = p.x + dx + k[1], p.y + dy + k[2], nr
      if self:on_floor() then
        if self.resets < MAX_RESETS then self.lock, self.resets = 0.0, self.resets + 1 end
      else
        self.lock = 0.0
      end
      return true
    end
  end
  return false
end

function Game:ghost_y()
  local p = self.piece
  local y = p.y
  while self:fits(p.kind, p.rot, p.x, y + 1) do y = y + 1 end
  return y
end

function Game:lock_piece()
  local p = self.piece
  for _, c in ipairs(self:cells(p.kind, p.rot, p.x, p.y)) do
    if c[2] < 0 then return self:die() end
    self.board[c[2]][c[1]] = p.kind
  end
  self.events[#self.events + 1] = "click"
  -- clear the full rows
  local cleared = {}
  for y = 0, H - 1 do
    local full = true
    for x = 0, W - 1 do if not self.board[y][x] then full = false; break end end
    if full then cleared[#cleared + 1] = y end
  end
  if #cleared > 0 then
    local rows = {}
    for y = 0, H - 1 do
      local skip = false
      for _, c in ipairs(cleared) do if c == y then skip = true end end
      if not skip then rows[#rows + 1] = self.board[y] end
    end
    self.board = {}
    for y = 0, H - 1 do self.board[y] = {} end
    local off = H - #rows
    for i, r in ipairs(rows) do self.board[off + i - 1] = r end
    self.score = self.score + LINE_POINTS[#cleared] * (self.level + 1)
    self.lines = self.lines + #cleared
    self.level = floor(self.lines / 10)
    self.cleared = cleared
    self.events[#self.events + 1] = #cleared >= 4 and "win" or "pickup"
    if #cleared >= 4 then self.events[#self.events + 1] = "levelup" end
  end
  self.piece = nil
  self:spawn()
end

-- Drop to the floor at once; two points a row.
function Game:hard_drop()
  local p = self.piece
  if not p then return end
  local gy = self:ghost_y()
  self.score = self.score + 2 * (gy - p.y)
  p.y = gy
  self:lock_piece()
end

function Game:hold_piece()
  if not self.piece or self.held then return end
  local kind = self.piece.kind
  local prev = self.hold
  self.hold = kind
  self.piece = nil
  if prev then self:spawn(prev) else self:spawn() end
  self.held = true
end

-- input: { left, right, down (soft drop held), up (rotate), fire (hard drop), select (hold) } as one-shot presses except down.
function Game:step(dt, input)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then input = self:autopilot() end
  if not self.piece then return end
  if input.left then self:try(-1, 0, 0) end
  if input.right then self:try(1, 0, 0) end
  if input.up then if self:try(0, 0, 1) then self.events[#self.events + 1] = "blip" end end
  if input.select then self:hold_piece() end
  if input.fire then self:hard_drop(); return end
  local p = self.piece
  if not p then return end
  local interval = input.down and min(self:gravity_seconds(), 1 / 20) or self:gravity_seconds()
  self.fall = self.fall + dt
  while self.fall >= interval and self.piece do
    self.fall = self.fall - interval
    if not self:on_floor() then
      self.piece.y = self.piece.y + 1
      if input.down then self.score = self.score + 1 end
    else
      break
    end
  end
  if self.piece and self:on_floor() then
    self.lock = self.lock + dt
    if self.lock >= LOCK_DELAY then self:lock_piece() end
  end
end

-- The attract mode: score every landing spot by height, holes and bumpiness, then walk there.
function Game:evaluate(kind, rot, x)
  local y = -2
  while self:fits(kind, rot, x, y + 1) do y = y + 1 end
  if not self:fits(kind, rot, x, y) then return nil end
  local saved = {}
  local cells = self:cells(kind, rot, x, y)
  for _, c in ipairs(cells) do if c[2] >= 0 then saved[#saved + 1] = c; self.board[c[2]][c[1]] = kind end end
  local heights, holes, lines = {}, 0, 0
  for cx = 0, W - 1 do
    heights[cx] = 0
    local seen = false
    for cy = 0, H - 1 do
      if self.board[cy][cx] then if not seen then heights[cx] = H - cy; seen = true end elseif seen then holes = holes + 1 end
    end
  end
  for cy = 0, H - 1 do
    local full = true
    for cx = 0, W - 1 do if not self.board[cy][cx] then full = false; break end end
    if full then lines = lines + 1 end
  end
  local agg, bump = 0, 0
  for cx = 0, W - 1 do agg = agg + heights[cx]; if cx > 0 then bump = bump + math.abs(heights[cx] - heights[cx - 1]) end end
  for _, c in ipairs(saved) do self.board[c[2]][c[1]] = nil end
  return -0.51 * agg + 0.76 * lines - 0.36 * holes - 0.18 * bump
end

function Game:autopilot()
  local p = self.piece
  local input = {}
  if not p then return input end
  if not self.plan or self.plan.piece ~= p then
    local best, plan = -1e9, nil
    for rot = 0, #SHAPES[p.kind] - 1 do
      for x = -2, W - 1 do
        local v = self:evaluate(p.kind, rot, x)
        if v and v > best then best, plan = v, { rot = rot, x = x } end
      end
    end
    self.plan = plan and { piece = p, rot = plan.rot, x = plan.x } or { piece = p, rot = p.rot, x = p.x }
  end
  local plan = self.plan
  if p.rot % #SHAPES[p.kind] ~= plan.rot % #SHAPES[p.kind] then input.up = true
  elseif p.x < plan.x then input.right = true
  elseif p.x > plan.x then input.left = true
  else input.fire = true end
  return input
end

-- ---------------------------------------------------------------- the scene

local COLORS = {
  I = { "#38e0ff", "#a8f4ff", "#0c7f95", "#00ffff" }, O = { "#ffe040", "#fff4a0", "#a08400", "#ffff00" },
  T = { "#c060ff", "#e4b0ff", "#6a1fa0", "#ff00ff" }, S = { "#40e060", "#a0f4b0", "#128030", "#00ff00" },
  Z = { "#ff4848", "#ff9c9c", "#9a1212", "#ff0000" }, J = { "#4a70ff", "#a0b4ff", "#1c2f9a", "#5555ff" },
  L = { "#ff9a30", "#ffd098", "#9a5208", "#c4a100" },
}
local highs = { 0, 0, 0, 0, 0 }
local Scene = { title = "Stackfall", min_size = { 60, 24 } }
Scene.__index = Scene

-- Effects are queued in world units by the update and placed on the pixel surface by the draw, which knows the scale.
function Scene.fx(self, x, y, n, speed, life, color, spread, dir)
  self.fxq[#self.fxq + 1] = { x, y, n, speed, life, color, spread, dir }
end
local function flush(self, X, Y, sc)
  for _, e in ipairs(self.fxq) do self.sparks:emit(X(e[1]), Y(e[2]), e[3], e[4] * sc, e[5], e[6], e[7], e[8]) end
  self.fxq = {}
end

local function record(score)
  highs[#highs + 1] = score
  table.sort(highs, function(a, b) return a > b end)
  while #highs > 5 do highs[#highs] = nil end
end

function Scene.start(self, ctx)
  self.rich = ctx.depth == "256" or ctx.depth == "truecolor"
  self.game = Game.new(1, true)
  self.mode, self.time, self.carry, self.recorded = "attract", 0.0, 0.0, false
  self.presses = {}
  self.down_until = -1
  self.sparks = gfx.sparks(11, 80)
  self.fxq = {}
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  local now = self.time
  for _, a in ipairs(actions) do
    if a == "down" then self.down_until = now + 0.12 end
    if a == "left" or a == "right" or a == "up" then self.presses[a] = true
    elseif a == "fire" then
      if self.mode == "attract" then
        self.game = Game.new(floor(now * 1000), false)
        self.mode, self.recorded = "play", false
        ctx.audio:cue("select")
      elseif self.game.state == "over" and self.game.over_t > 0.8 then
        self.mode = "attract"
        self.game = Game.new(floor(now * 1000), true)
      else self.presses.fire = true end
    elseif a == "select" then self.presses.select = true end
  end
  local step = 1 / 60
  self.carry = self.carry + min(dt, step * 6)
  local n = 0
  while self.carry >= step and n < 6 do
    self.carry = self.carry - step
    n = n + 1
    local g = self.game
    local input = { left = self.presses.left, right = self.presses.right, up = self.presses.up, fire = self.presses.fire, select = self.presses.select, down = self.down_until > now }
    self.presses = {}
    if self.mode == "attract" then input = {} end
    g:step(step, input)
    if g.cleared then
      for _, y in ipairs(g.cleared) do self:fx(W / 2, y + 0.5, 18, 8, 0.7, "#ffffff", 360, 0) end
      g.cleared = nil
    end
    if self.mode == "play" then
      for _, e in ipairs(g.events) do
        if e == "blip" then ctx.audio:blip(440, 25, "sq", 0.15)
        elseif e == "click" then ctx.audio:cue("click")
        elseif e == "pickup" then ctx.audio:cue("pickup")
        elseif e == "win" then ctx.audio:cue("win")
        elseif e == "gameover" then ctx.audio:cue("gameover") end
      end
    end
    self.sparks:step(step)
    if g.state == "over" then
      if self.mode == "play" and not self.recorded then record(g.score); self.recorded = true end
      if self.mode == "attract" and g.over_t > 1.5 then self.game = Game.new(floor(now * 1000), true) end
    end
  end
end

local function block(s, rich, kind, x, y, cell, alpha)
  local c = COLORS[kind]
  if cell < 3 or not rich then
    s:rect(x, y, cell, cell, alpha and { 255, 255, 255, 50 } or c[4])
    if cell >= 3 and not alpha then s:rect(x, y + cell - 1, cell, 1, c[3] and "#000000" or "#000000") end
    return
  end
  s:rect(x, y, cell, cell, alpha and { 255, 255, 255, 40 } or c[1])
  if not alpha then
    s:rect(x, y, cell, 1, c[2]); s:rect(x, y, 1, cell, c[2])
    s:rect(x, y + cell - 1, cell, 1, c[3]); s:rect(x + cell - 1, y, 1, cell, c[3])
  end
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  local cell = max(3, floor(min((pw - 4) / (W + 10), (ph - 4) / H)))
  local bw, bh = W * cell, H * cell
  local ox, oy = floor((pw - (bw + cell * 9)) / 2), floor((ph - bh) / 2)
  oy = oy - (oy % 4)
  local function X(x) return ox + x * cell end
  local function Y(y) return oy + y * cell end
  flush(self, X, Y, cell)
  if self.rich then
    s:gradient_v(0, 0, pw, ph, { "#05040c", "#0a0818", "#05040c" })
    s:rect(ox, oy, bw, bh, "#06050f")
    for x = 1, W - 1 do s:vline(ox + x * cell, oy, bh, { 255, 255, 255, 10 }) end
  end
  s:frame(ox - 2, oy - 2, bw + 4, bh + 4, self.rich and "#7d7dc8" or "#5555ff", 2)
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      local k = g.board[y][x]
      if k then block(s, self.rich, k, ox + x * cell, oy + y * cell, cell) end
    end
  end
  if g.piece then
    local gy = g:ghost_y()
    for _, c in ipairs(g:cells(g.piece.kind, g.piece.rot, g.piece.x, gy)) do
      if c[2] >= 0 then block(s, self.rich, g.piece.kind, ox + c[1] * cell, oy + c[2] * cell, cell, true) end
    end
    for _, c in ipairs(g:cells(g.piece.kind, g.piece.rot, g.piece.x, g.piece.y)) do
      if c[2] >= 0 then block(s, self.rich, g.piece.kind, ox + c[1] * cell, oy + c[2] * cell, cell) end
    end
  end
  -- the side panel: next and hold
  local px = ox + bw + cell * 2
  local function preview(kind, y0)
    if not kind then return end
    for _, c in ipairs(SHAPES[kind][1]) do block(s, self.rich, kind, px + c[1] * cell, y0 + c[2] * cell, cell) end
  end
  preview(g.next, oy + cell * 2)
  preview(g.hold, oy + cell * 9)
  self.sparks:draw(s, max(1.0, cell * 0.22))
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 110))
    local label = "STACKFALL"
    s:text_gradient(px - cell, oy + cell * 12, "STACK", { "#ffffff", "#c060ff" }, 1, true)
    s:text_gradient(px - cell, oy + cell * 12 + 16, "FALL", { "#ffffff", "#38e0ff" }, 1, true)
    local _ = label
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "STACKFALL", g.score, -1, g.level)
    if g.state == "over" then sdk.arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Lines " .. g.lines .. "   Space: attract", false) end
    sdk.arcade.footer(canvas, "left/right move  up rotate  down soft drop  space drop  enter hold  q quit   lines " .. g.lines)
  else
    local top = string.format(" HIGH %05d ", highs[1])
    canvas:put(0, 0, " STACKFALL   attract mode" .. string.rep(" ", max(0, canvas.width - 26 - #top)) .. top, { fg = sdk.palette.GRAY })
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     arrows move/rotate     m mute     q quit")
    else
      local t = {}
      for i, v in ipairs(highs) do t[i] = string.format("%d", v) end
      sdk.arcade.footer(canvas, "high scores  " .. table.concat(t, "  "))
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Stackfall needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
