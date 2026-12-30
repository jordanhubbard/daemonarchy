-- Wyrm: a growing-serpent homage to the classic snake game. Original code and art.
-- Rules after the classic: a snake on a walled grid that grows by one for each pellet it eats, never reverses into itself, and
-- ends the game when it meets a wall or its own body; it speeds up with every level (ten pellets), a bonus pellet appears
-- after every fifth pellet and is worth less the longer it waits, and up to two turns can be queued between steps.
-- The rules live in Game (no terminal, seeded); the scene draws the snake as a smooth, interpolated tube with the SDK pixel layer.
local gfx = sdk.gfx
local floor, ceil, abs, min, max, sin, cos, pi = math.floor, math.ceil, math.abs, math.min, math.max, math.sin, math.cos, math.pi

local W, H = 32, 18
local OPPOSITE = { up = "down", down = "up", left = "right", right = "left" }
local VECTOR = { up = { 0, -1 }, down = { 0, 1 }, left = { -1, 0 }, right = { 1, 0 } }
local PER_LEVEL, BONUS_EVERY, BONUS_TIME = 10, 5, 7.0

Game = {}
Game.__index = Game
Game.W, Game.H, Game.PER_LEVEL, Game.BONUS_EVERY = W, H, PER_LEVEL, BONUS_EVERY

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.snake = { { W // 2, H // 2 }, { W // 2 - 1, H // 2 }, { W // 2 - 2, H // 2 } }  -- head first
  g.heading, g.queue = "right", {}
  g.score, g.level, g.eaten, g.state, g.attract = 0, 1, 0, "play", attract or false
  g.clock, g.t, g.over_t, g.events = 0.0, 0.0, 0.0, {}
  g.grow = 0
  g.food = g:place_food()
  g.bonus = nil
  return g
end

-- Seconds per step: the classic gets quicker with each level.
function Game:interval() return max(0.045, 0.15 - 0.011 * (self.level - 1)) end

function Game:occupied(x, y)
  for _, s in ipairs(self.snake) do if s[1] == x and s[2] == y then return true end end
  return false
end

function Game:place_food()
  local free = {}
  for x = 0, W - 1 do
    for y = 0, H - 1 do
      if not self:occupied(x, y) and not (self.food and self.food[1] == x and self.food[2] == y) and
         not (self.bonus and self.bonus.x == x and self.bonus.y == y) then free[#free + 1] = { x, y } end
    end
  end
  if #free == 0 then return nil end
  return free[math.random(#free)]
end

-- Queue a turn (never straight back; at most two waiting).
function Game:turn(action)
  if not VECTOR[action] then return end
  local last = self.queue[#self.queue] or self.heading
  if action ~= OPPOSITE[last] and action ~= last and #self.queue < 2 then self.queue[#self.queue + 1] = action end
end

function Game:bonus_points() return max(10, floor(100 - 12 * (self.bonus and self.bonus.age or 0))) end

function Game:advance()
  if #self.queue > 0 then self.heading = table.remove(self.queue, 1) end
  local v = VECTOR[self.heading]
  local head = self.snake[1]
  local nx, ny = head[1] + v[1], head[2] + v[2]
  if nx < 0 or ny < 0 or nx >= W or ny >= H then return self:die("wall") end
  -- the tail cell is vacated by this very step unless the snake is growing
  local limit = #self.snake
  if self.grow == 0 then limit = limit - 1 end
  for i = 1, limit do
    if self.snake[i][1] == nx and self.snake[i][2] == ny then return self:die("self") end
  end
  table.insert(self.snake, 1, { nx, ny })
  if self.grow > 0 then self.grow = self.grow - 1 else self.snake[#self.snake] = nil end
  self.prev_tail = nil
  if self.food and nx == self.food[1] and ny == self.food[2] then
    self.eaten = self.eaten + 1
    self.score = self.score + 10 * self.level
    self.grow = self.grow + 1
    self.events[#self.events + 1] = "pickup"
    self.ate = { nx, ny }
    if self.eaten % PER_LEVEL == 0 then self.level = self.level + 1; self.events[#self.events + 1] = "levelup" end
    self.food = nil
    self.food = self:place_food()
    if self.eaten % BONUS_EVERY == 0 and not self.bonus then
      local f = self:place_food()
      if f then self.bonus = { x = f[1], y = f[2], age = 0.0 } end
    end
  end
  if self.bonus and nx == self.bonus.x and ny == self.bonus.y then
    self.score = self.score + self:bonus_points()
    self.events[#self.events + 1] = "win"
    self.ate = { nx, ny }
    self.bonus = nil
  end
end

function Game:die(why)
  self.state = "over"
  self.why = why
  self.over_t = 0.0
  self.events[#self.events + 1] = "gameover"
end

-- actions: list of "up" "down" "left" "right"
function Game:step(dt, actions)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then actions = self:autopilot() end
  for _, a in ipairs(actions) do self:turn(a) end
  if self.bonus then
    self.bonus.age = self.bonus.age + dt
    if self.bonus.age >= BONUS_TIME then self.bonus = nil end
  end
  self.clock = self.clock + dt
  local iv = self:interval()
  local n = 0
  while self.clock >= iv and self.state == "play" and n < 3 do
    self.clock = self.clock - iv
    self:advance()
    n = n + 1
  end
end

-- How far through the current step the snake is, 0..1 (for smooth drawing).
function Game:progress() return min(1, self.clock / self:interval()) end

-- The attract mode steers toward the food and avoids walls and its own body (one cell of look-ahead, then flood fill).
function Game:autopilot()
  if #self.queue > 0 then return {} end
  local head = self.snake[1]
  local target = self.food or { head[1], head[2] }
  local best, choice = 1e9, nil
  for _, dir in ipairs({ "up", "down", "left", "right" }) do
    if dir ~= OPPOSITE[self.heading] then
      local v = VECTOR[dir]
      local nx, ny = head[1] + v[1], head[2] + v[2]
      if nx >= 0 and ny >= 0 and nx < W and ny < H and not self:occupied(nx, ny) then
        local room = self:flood(nx, ny, 60)
        local d = abs(nx - target[1]) + abs(ny - target[2]) + (room < #self.snake + 2 and 1000 or 0) - (room >= 60 and 0 or 20 - room)
        if d < best then best, choice = d, dir end
      end
    end
  end
  return choice and { choice } or {}
end

function Game:flood(x, y, limit)
  local seen, stack, n = {}, { { x, y } }, 0
  seen[y * W + x] = true
  while #stack > 0 and n < limit do
    local p = table.remove(stack)
    n = n + 1
    for _, v in pairs(VECTOR) do
      local nx, ny = p[1] + v[1], p[2] + v[2]
      if nx >= 0 and ny >= 0 and nx < W and ny < H and not seen[ny * W + nx] and not self:occupied(nx, ny) then
        seen[ny * W + nx] = true
        stack[#stack + 1] = { nx, ny }
      end
    end
  end
  return n
end

-- ---------------------------------------------------------------- the scene

local KEYDIR = { up = "up", down = "down", left = "left", right = "right" }
local highs = { 0, 0, 0, 0, 0 }
local Scene = { title = "Wyrm", min_size = { 60, 24 } }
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
  self.mode, self.carry, self.time, self.recorded = "attract", 0.0, 0.0, false
  self.pending, self.fire = {}, false
  self.sparks = gfx.sparks(9, 60)
  self.fxq = {}
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  for _, a in ipairs(actions) do
    if KEYDIR[a] then self.pending[#self.pending + 1] = a
    elseif a == "fire" or a == "select" then self.fire = true end
  end
  if self.fire and self.mode == "play" and self.game.state == "over" and self.game.over_t > 0.8 then
    self.mode, self.fire = "attract", false
    self.game = Game.new(floor(self.time * 1000), true)
  end
  if self.fire and self.mode == "attract" then
    self.game = Game.new(floor(self.time * 1000), false)
    self.mode, self.fire, self.recorded, self.pending = "play", false, false, {}
    ctx.audio:cue("select")
  end
  local step = 1 / 60
  self.carry = self.carry + min(dt, step * 6)
  local n = 0
  while self.carry >= step and n < 6 do
    self.carry = self.carry - step
    n = n + 1
    local g = self.game
    local acts = self.pending
    self.pending = {}
    g:step(step, acts)
    if g.ate then
      self:fx(g.ate[1] + 0.5, g.ate[2] + 0.5, 12, 4, 0.5, "#ffe070", 360, 0)
      g.ate = nil
    end
    if self.mode == "play" then
      for _, e in ipairs(g.events) do
        if e == "pickup" then ctx.audio:blip(660, 50, "sq", 0.25)
        elseif e == "levelup" then ctx.audio:cue("levelup")
        elseif e == "win" then ctx.audio:cue("pickup")
        elseif e == "gameover" then ctx.audio:cue("gameover") end
      end
    end
    self.sparks:step(step)
    if g.state == "over" then
      if self.mode == "play" and not self.recorded then record(g.score); self.recorded = true end
      if self.mode == "attract" and g.over_t > 1.0 then self.game = Game.new(floor(self.time * 1000), true) end
    end
  end
end

-- The snake as a smooth tube: a thick polyline through the cell centres, the head and tail interpolated between steps.
local function body_points(g)
  local pts = {}
  local p = g.state == "over" and 0 or g:progress()
  local head, nxt = g.snake[1], nil
  local v = VECTOR[g.heading]
  local hx, hy = head[1] + 0.5 + v[1] * p, head[2] + 0.5 + v[2] * p
  pts[1] = { hx, hy }
  for i = 2, #g.snake do pts[#pts + 1] = { g.snake[i][1] + 0.5, g.snake[i][2] + 0.5 } end
  -- the tail end slides toward the cell before it, unless the snake is growing
  local n = #g.snake
  if g.state ~= "over" and g.grow == 0 and n >= 2 then
    local a, b = g.snake[n], g.snake[n - 1]
    pts[n] = { a[1] + 0.5 + (b[1] - a[1]) * p, a[2] + 0.5 + (b[2] - a[2]) * p }
  end
  local _ = nxt
  return pts
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  local cell = max(3, min(floor((pw - 4) / W), floor((ph - 2) / H)))
  local fw, fh = W * cell, H * cell
  local ox, oy = floor((pw - fw) / 2), floor((ph - fh) / 2)
  oy = oy - (oy % 4)
  local function X(x) return ox + x * cell end
  local function Y(y) return oy + y * cell end
  flush(self, X, Y, cell)
  if self.rich then
    s:gradient_v(0, 0, pw, ph, { "#03060a", "#07120f", "#03060a" })
    s:rect(ox, oy, fw, fh, "#0a1c16")
    for y = 0, H - 1 do for x = 0, W - 1 do if (x + y) % 2 == 0 then s:rect(ox + x * cell, oy + y * cell, cell, cell, "#0c2119") end end end
  end
  s:frame(ox - 2, oy - 2, fw + 4, fh + 4, self.rich and "#3d8f6a" or "#008000", 2)
  -- food
  if g.food then
    local pulse = 0.8 + 0.2 * sin(self.time * 5)
    local fx, fy = X(g.food[1] + 0.5), Y(g.food[2] + 0.5)
    if self.rich then s:radial(fx, fy, cell * 1.6, { 255, 90, 70, 110 }, { 255, 90, 70, 0 }) end
    s:disc(fx, fy, cell * 0.38 * pulse + 0.4, self.rich and "#ff4a3a" or "#ff0000")
    if self.rich then s:disc(fx - cell * 0.12, fy - cell * 0.14, cell * 0.12, "#ffd0c8") end
    s:line(fx, fy - cell * 0.35, fx + cell * 0.15, fy - cell * 0.6, self.rich and "#6fe06a" or "#00ff00", 1.0)
  end
  if g.bonus then
    local bx, by = X(g.bonus.x + 0.5), Y(g.bonus.y + 0.5)
    local r = cell * 0.55
    local a = self.time * 3
    s:polygon({ { bx + cos(a) * r, by + sin(a) * r * 0.9 - r * 0.1 }, { bx + cos(a + pi / 2) * r * 0.5, by + r }, { bx - cos(a) * r, by - sin(a) * r * 0.9 }, { bx - cos(a + pi / 2) * r * 0.5, by - r } },
      self.rich and "#6fe3ff" or "#00ffff")
    s:ring(bx, by, cell * 0.95, 1.0, self.rich and { 111, 227, 255, 160 } or "#00ffff")
  end
  -- the snake: tail to head, brighter toward the head
  local pts = body_points(g)
  local n = #pts
  local width = cell * 0.78
  for i = n, 2, -1 do
    local t = (n - i) / max(1, n - 1)   -- 0 at the tail, 1 near the head
    local col
    if self.rich then col = gfx.lerp("#1c7a52", "#6dffb0", t) else col = (i % 2 == 0) and "#00ff00" or "#008000" end
    s:line(X(pts[i][1]), Y(pts[i][2]), X(pts[i - 1][1]), Y(pts[i - 1][2]), col, width)
    s:disc(X(pts[i][1]), Y(pts[i][2]), width / 2, col)
  end
  local hx, hy = X(pts[1][1]), Y(pts[1][2])
  s:disc(hx, hy, width / 2 + 0.4, self.rich and "#b6ffd8" or "#ffff00")
  local v = VECTOR[g.heading]
  local px, py = -v[2], v[1]
  for _, side in ipairs({ -1, 1 }) do
    s:disc(hx + v[1] * cell * 0.15 + px * side * cell * 0.2, hy + v[2] * cell * 0.15 + py * side * cell * 0.2, max(0.7, cell * 0.11), "#101010")
  end
  self.sparks:draw(s, max(1.2, cell * 0.3))
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 110))
    local label = "WYRM"
    s:text_gradient(floor((pw - gfx.text_width(label, scl * 2)) / 2), floor(ph * 0.38), label, { "#ffffff", "#6dffb0", "#1c7a52" }, scl * 2, true)
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "WYRM", g.score, -1, g.level)
    if g.state == "over" then
      sdk.arcade.banner(canvas, "GAME OVER", (g.why == "wall" and "Hit the wall" or "Ate itself") .. "   Score " .. g.score .. "   Space: attract", false)
    end
    sdk.arcade.footer(canvas, "arrows or wasd steer   p pause   m mute   q quit   length " .. #g.snake)
  else
    local top = string.format(" HIGH %05d ", highs[1])
    canvas:put(0, 0, " WYRM   attract mode" .. string.rep(" ", max(0, canvas.width - 21 - #top)) .. top, { fg = sdk.palette.GRAY })
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     arrows steer     m mute     q quit")
    else
      local t = {}
      for i, v2 in ipairs(highs) do t[i] = string.format("%d", v2) end
      sdk.arcade.footer(canvas, "high scores  " .. table.concat(t, "  "))
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Wyrm needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
