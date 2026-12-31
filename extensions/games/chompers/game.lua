-- Chompers: a maze-chase homage to the 1980 arcade original. Original code, maze and art.
-- Rules after the classic: eat every dot in the maze while four ghosts hunt you; each ghost has its own idea of where you are going
-- (one chases you, one aims ahead of you, one aims at a point mirrored through the chaser, one chases until it gets close and then sulks in
-- its corner); the ghosts alternate between scattering to their corners and chasing, and turn around when the mode changes; a power pellet
-- turns them blue for a while and makes them edible, worth 200, 400, 800, 1600 in a row; eaten ghosts return as eyes to the house; ghosts
-- never reverse of their own accord and choose at each junction by straight-line distance to their target; a fruit appears twice a level;
-- the tunnel wraps; dots are worth 10 and power pellets 50; an extra life at 10000; each level is a little faster.
-- The rules live in Game (no terminal, seeded); the scene draws the maze as neon lines with the SDK pixel layer.
local gfx = sdk.gfx
local floor, abs, min, max, sin, cos, sqrt, pi = math.floor, math.abs, math.min, math.max, math.sin, math.cos, math.sqrt, math.pi

local MAZE = {
  "###################",
  "#........#........#",
  "#o##.###.#.###.##o#",
  "#.................#",
  "#.##.#.#####.#.##.#",
  "#....#...#...#....#",
  "####.### # ###.####",
  "####.#       #.####",
  "####.# ##-## #.####",
  "T   .  #   #  .   T",
  "####.# ##### #.####",
  "####.#       #.####",
  "####.# ##### #.####",
  "#........#........#",
  "#.##.###.#.###.##.#",
  "#o.#.....P.....#.o#",
  "##.#.#.#####.#.#.##",
  "#....#...#...#....#",
  "#.######.#.######.#",
  "#.................#",
  "###################",
}
local W, H = 19, 21
local DIRS = { up = { 0, -1 }, left = { -1, 0 }, down = { 0, 1 }, right = { 1, 0 } }
local ORDER = { "up", "left", "down", "right" }   -- the tie-break order of the ghosts
local OPPOSITE = { up = "down", down = "up", left = "right", right = "left" }
local DOOR, HOUSE = { 9, 8 }, { 9, 9 }
local CORNERS = { blinky = { 18, -2 }, pinky = { 0, -2 }, inky = { 18, 22 }, clyde = { 0, 22 } }
local NAMES = { "blinky", "pinky", "inky", "clyde" }
local RELEASE = { blinky = 0, pinky = 2, inky = 5, clyde = 8 }
local SCHEDULE = { 7, 20, 7, 20, 5, 20, 5, 1e9 }   -- scatter, chase, scatter, chase, ...
local EXTRA_LIFE = 10000

Game = {}
Game.__index = Game
Game.W, Game.H, Game.MAZE, Game.DOOR = W, H, MAZE, DOOR

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.score, g.lives, g.level, g.attract = 0, 3, 1, attract or false
  g.state, g.t, g.over_t = "ready", 0.0, 0.0
  g.next_life = EXTRA_LIFE
  g.events = {}
  g:new_level()
  return g
end

function Game:new_level()
  self.dots, self.pellets, self.total = {}, {}, 0
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      local c = MAZE[y + 1]:sub(x + 1, x + 1)
      if c == "." then self.dots[y * W + x] = true; self.total = self.total + 1
      elseif c == "o" then self.pellets[y * W + x] = true; self.total = self.total + 1 end
    end
  end
  self.left = self.total
  self.eaten_total = 0
  self.fruit, self.fruit_t, self.fruit_given = nil, 0, 0
  self:reset_positions()
end

function Game:wall(x, y)
  if y < 0 or y >= H then return true end
  if x < 0 or x >= W then return not (y == 9) end   -- off the edge only through the tunnel
  local c = MAZE[y + 1]:sub(x + 1, x + 1)
  return c == "#"
end

function Game:reset_positions()
  self.pac = { x = 9, y = 15, dir = "left", t = 0.0, want = "left", mouth = 0.0 }
  self.ghosts = {}
  local start = { blinky = { 9, 7 }, pinky = { 9, 9 }, inky = { 8, 9 }, clyde = { 10, 9 } }
  for _, n in ipairs(NAMES) do
    local s = start[n]
    self.ghosts[n] = { name = n, x = s[1], y = s[2], dir = n == "blinky" and "left" or "up", t = 0.0,
                       state = n == "blinky" and "active" or "house", frightened = false, release = RELEASE[n] }
  end
  self.mode_i, self.mode_t, self.mode = 1, 0.0, "scatter"
  self.frightened_t, self.chain = 0.0, 0
  self.ready_t = 2.0
  self.state = "ready"
  self.death_t = 0.0
end

-- Speeds in tiles per second: a little faster each level, the ghosts slower when frightened and in the tunnel.
function Game:pac_speed() return 7.0 * min(1.25, 1 + 0.04 * (self.level - 1)) end
function Game:ghost_speed(g)
  local base = 6.5 * min(1.25, 1 + 0.04 * (self.level - 1))
  if g.state == "eaten" then return 14 end
  if g.frightened then return base * 0.55 end
  if g.y == 9 and (g.x <= 3 or g.x >= 15) then return base * 0.5 end   -- the tunnel
  return base
end
function Game:frightened_time() return max(0, 7 - (self.level - 1)) end

function Game:passable(x, y, ghost)
  if x < 0 or x >= W then return y == 9 end
  if self:wall(x, y) then return false end
  if x == DOOR[1] and y == DOOR[2] then return ghost and (ghost.state == "leaving" or ghost.state == "eaten") end
  -- the house interior is for ghosts only
  if y == 9 and x >= 8 and x <= 10 then return ghost ~= nil and (ghost.state == "house" or ghost.state == "leaving" or ghost.state == "eaten") end
  return true
end

local function wrapx(x) if x < 0 then return W - 1 elseif x >= W then return 0 end return x end

function Game:add_score(p)
  self.score = self.score + p
  if self.score >= self.next_life then
    self.next_life = math.huge
    self.lives = self.lives + 1
    self.events[#self.events + 1] = "levelup"
  end
end

function Game:eat_at(x, y)
  local k = y * W + x
  if self.dots[k] then
    self.dots[k] = nil; self.left = self.left - 1; self.eaten_total = self.eaten_total + 1
    self:add_score(10)
    self.events[#self.events + 1] = "blip"
  elseif self.pellets[k] then
    self.pellets[k] = nil; self.left = self.left - 1; self.eaten_total = self.eaten_total + 1
    self:add_score(50)
    self.events[#self.events + 1] = "pickup"
    local ft = self:frightened_time()
    if ft > 0 then
      self.frightened_t, self.chain = ft, 0
      for _, g in pairs(self.ghosts) do
        if g.state == "active" or g.state == "leaving" then g.frightened = true; g.dir = OPPOSITE[g.dir] or g.dir end
      end
    end
  end
  if (self.eaten_total == 70 or self.eaten_total == 170) and self.fruit_given < (self.eaten_total == 70 and 1 or 2) then
    self.fruit_given = self.fruit_given + 1
    self.fruit, self.fruit_t = { x = 9, y = 11 }, 9.5
  end
  if self.fruit and x == self.fruit.x and y == self.fruit.y then
    self:add_score(100 * min(self.level, 8))
    self.fruit = nil
    self.events[#self.events + 1] = "win"
  end
end

function Game:pac_step(dt)
  local p = self.pac
  local dist = self:pac_speed() * dt
  p.mouth = p.mouth + dt * 9
  while dist > 0 do
    if p.dir == "stop" then
      -- standing: turn if the wanted way is open
      local v = DIRS[p.want]
      if self:passable(wrapx(p.x + v[1]), p.y + v[2]) then p.dir = p.want else break end
    end
    local v = DIRS[p.dir]
    if p.t == 0 and not self:passable(wrapx(p.x + v[1]), p.y + v[2]) then   -- a wall straight ahead: take the wanted way or stand
      local w = DIRS[p.want]
      if self:passable(wrapx(p.x + w[1]), p.y + w[2]) then p.dir = p.want; v = w else p.dir = "stop"; break end
    end
    local step = min(dist, 1 - p.t)
    p.t = p.t + step
    dist = dist - step
    if p.t >= 1 - 1e-9 then
      p.x, p.y = wrapx(p.x + v[1]), p.y + v[2]
      p.t = 0
      self:eat_at(p.x, p.y)
      local w = DIRS[p.want]
      if self:passable(wrapx(p.x + w[1]), p.y + w[2]) then p.dir = p.want
      else
        local c = DIRS[p.dir]
        if not self:passable(wrapx(p.x + c[1]), p.y + c[2]) then p.dir = "stop"; p.t = 0 end
      end
      if self.left == 0 then return end
    end
  end
end

-- Where a ghost is heading.
function Game:target(g)
  if g.state == "eaten" then return { DOOR[1], DOOR[2] } end
  if self.mode == "scatter" then return CORNERS[g.name] end
  local p = self.pac
  local v = DIRS[p.dir] or { 0, 0 }
  if g.name == "blinky" then return { p.x, p.y } end
  if g.name == "pinky" then return { p.x + 4 * v[1], p.y + 4 * v[2] } end
  if g.name == "inky" then
    local b = self.ghosts.blinky
    local ax, ay = p.x + 2 * v[1], p.y + 2 * v[2]
    return { 2 * ax - b.x, 2 * ay - b.y }
  end
  local d = (g.x - p.x) ^ 2 + (g.y - p.y) ^ 2   -- clyde: close in, he loses his nerve
  if d > 64 then return { p.x, p.y } end
  return CORNERS.clyde
end

function Game:choose(g)
  local options = {}
  for _, d in ipairs(ORDER) do
    local v = DIRS[d]
    if d ~= OPPOSITE[g.dir] and self:passable(wrapx(g.x + v[1]), g.y + v[2], g) then options[#options + 1] = d end
  end
  if #options == 0 then return OPPOSITE[g.dir] end
  if g.frightened and g.state == "active" then return options[math.random(#options)] end
  local tgt = self:target(g)
  local best, pick = 1e18, options[1]
  for _, d in ipairs(options) do
    local v = DIRS[d]
    local nx, ny = g.x + v[1], g.y + v[2]
    local dd = (nx - tgt[1]) ^ 2 + (ny - tgt[2]) ^ 2
    if dd < best then best, pick = dd, d end
  end
  return pick
end

function Game:ghost_step(g, dt)
  if g.state == "house" then
    g.bob = (g.bob or 0) + dt
    if self.t >= g.release then g.state = "leaving" end
    return
  end
  local dist = self:ghost_speed(g) * dt
  while dist > 0 do
    local v = DIRS[g.dir]
    local step = min(dist, 1 - g.t)
    g.t = g.t + step
    dist = dist - step
    if g.t >= 1 - 1e-9 then
      g.x, g.y = wrapx(g.x + v[1]), g.y + v[2]
      g.t = 0
      if g.state == "leaving" then
        -- out through the door: to the middle column, up through the door, then out into the maze
        if g.y == 9 and g.x ~= 9 then g.dir = g.x < 9 and "right" or "left"
        elseif g.x == 9 and g.y > 7 then g.dir = "up"
        else g.state = "active"; g.dir = "left" end
      elseif g.state == "eaten" then
        if g.x == DOOR[1] and g.y == DOOR[2] then g.dir = "down"
        elseif g.x == HOUSE[1] and g.y == HOUSE[2] then g.state = "leaving"; g.frightened = false; g.dir = "up"
        else g.dir = self:choose(g) end
      else
        g.dir = self:choose(g)
      end
    end
  end
end

function Game:collide()
  local p = self.pac
  for _, g in pairs(self.ghosts) do
    if g.state ~= "house" then
      local gx = g.x + DIRS[g.dir][1] * g.t
      local gy = g.y + DIRS[g.dir][2] * g.t
      local px = p.x + (DIRS[p.dir] and DIRS[p.dir][1] or 0) * p.t
      local py = p.y + (DIRS[p.dir] and DIRS[p.dir][2] or 0) * p.t
      if (gx - px) ^ 2 + (gy - py) ^ 2 < 0.45 then
        if g.frightened and g.state == "active" then
          self.chain = self.chain + 1
          g.state, g.frightened = "eaten", false
          self:add_score(200 * 2 ^ (self.chain - 1))
          self.events[#self.events + 1] = "explode"
          self.eat_flash = { gx, gy }
        elseif g.state == "active" or g.state == "leaving" then
          self.state = "dying"
          self.death_t = 1.6
          self.events[#self.events + 1] = "hit"
          return
        end
      end
    end
  end
end

-- input: { up, down, left, right } as one-shot presses (the latest wins)
function Game:step(dt, input)
  self.events = {}
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then input = self:autopilot() end
  for d in pairs(DIRS) do if input[d] then self.pac.want = d end end
  if self.state == "ready" then
    self.ready_t = self.ready_t - dt
    if self.ready_t <= 0 then self.state = "play" end
    return
  end
  if self.state == "dying" then
    self.death_t = self.death_t - dt
    if self.death_t <= 0 then
      self.lives = self.lives - 1
      if self.lives <= 0 then
        self.state = "over"; self.over_t = 0
        self.events[#self.events + 1] = "gameover"
      else
        self:reset_positions()
      end
    end
    return
  end
  self.t = self.t + dt
  -- the mode clock
  if self.frightened_t > 0 then
    self.frightened_t = self.frightened_t - dt
    if self.frightened_t <= 0 then for _, g in pairs(self.ghosts) do g.frightened = false end end
  else
    self.mode_t = self.mode_t + dt
    if self.mode_t >= SCHEDULE[self.mode_i] then
      self.mode_t, self.mode_i = 0, min(#SCHEDULE, self.mode_i + 1)
      self.mode = self.mode_i % 2 == 1 and "scatter" or "chase"
      for _, g in pairs(self.ghosts) do if g.state == "active" then g.dir = OPPOSITE[g.dir] end end   -- they turn around
    end
  end
  if self.fruit then
    self.fruit_t = self.fruit_t - dt
    if self.fruit_t <= 0 then self.fruit = nil end
  end
  self:pac_step(dt)
  for _, n in ipairs(NAMES) do self:ghost_step(self.ghosts[n], dt) end
  self:collide()
  if self.left == 0 then
    self.level = self.level + 1
    self.events[#self.events + 1] = "levelup"
    self:new_level()
  end
end

-- The attract mode: eat the nearest dot by breadth-first search, avoiding ghosts that are not blue.
function Game:autopilot()
  local p = self.pac
  local input = {}
  if p.t > 0 and p.dir ~= "stop" then return input end   -- decide only at tile centres
  local danger = {}
  for _, g in pairs(self.ghosts) do
    if g.state ~= "house" and g.state ~= "eaten" and not g.frightened then
      for dx = -2, 2 do for dy = -2, 2 do if abs(dx) + abs(dy) <= 2 then danger[(g.y + dy) * W + wrapx(g.x + dx)] = true end end end
    end
  end
  local seen, queue, head = {}, { { p.x, p.y, nil } }, 1
  seen[p.y * W + p.x] = true
  while head <= #queue do
    local cur = queue[head]; head = head + 1
    local k = cur[2] * W + cur[1]
    if (self.dots[k] or self.pellets[k]) and cur[3] then input[cur[3]] = true; return input end
    for _, d in ipairs(ORDER) do
      local v = DIRS[d]
      local nx, ny = wrapx(cur[1] + v[1]), cur[2] + v[2]
      local nk = ny * W + nx
      if not seen[nk] and self:passable(nx, ny) and not (danger[nk] and cur[3] == nil) then
        seen[nk] = true
        queue[#queue + 1] = { nx, ny, cur[3] or d }
      end
    end
  end
  -- nowhere safe to go to: any open way that is not toward a ghost
  for _, d in ipairs(ORDER) do
    local v = DIRS[d]
    if self:passable(wrapx(p.x + v[1]), p.y + v[2]) and not danger[(p.y + v[2]) * W + wrapx(p.x + v[1])] then input[d] = true; return input end
  end
  return input
end

-- ---------------------------------------------------------------- the scene

local GHOST_COLORS = { blinky = "#ff3030", pinky = "#ff9ad0", inky = "#30e0ff", clyde = "#ffa030" }
local GHOST_BASIC = { blinky = "#ff0000", pinky = "#ff00ff", inky = "#00ffff", clyde = "#c4a100" }
local highs = { 0, 0, 0, 0, 0 }
local Scene = { title = "Chompers", min_size = { 60, 24 } }
Scene.__index = Scene

local function record(score)
  highs[#highs + 1] = score
  table.sort(highs, function(a, b) return a > b end)
  while #highs > 5 do highs[#highs] = nil end
end

function Scene.start(self, ctx)
  self.rich = ctx.depth == "256" or ctx.depth == "truecolor"
  self.game = Game.new(1, true)
  self.mode, self.carry, self.time, self.recorded = "attract", 0.0, 0.0, false
  self.presses = {}
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  for _, a in ipairs(actions) do
    if DIRS[a] then self.presses[a] = true
    elseif a == "fire" or a == "select" then
      if self.mode == "attract" then
        self.game = Game.new(floor(self.time * 1000), false)
        self.mode, self.recorded = "play", false
        ctx.audio:cue("select")
      elseif self.game.state == "over" and self.game.over_t > 0.8 then
        self.mode = "attract"
        self.game = Game.new(floor(self.time * 1000), true)
      end
    end
  end
  local step = 1 / 60
  self.carry = self.carry + min(dt, step * 6)
  local n = 0
  while self.carry >= step and n < 6 do
    self.carry = self.carry - step
    n = n + 1
    local g = self.game
    local input = self.presses
    self.presses = {}
    if self.mode == "attract" then input = {} end
    g:step(step, input)
    if self.mode == "play" then
      for _, e in ipairs(g.events) do
        if e == "blip" then ctx.audio:blip(g.eaten_total % 2 == 0 and 392 or 330, 35, "tri", 0.18)
        elseif e == "pickup" then ctx.audio:cue("pickup")
        elseif e == "explode" then ctx.audio:cue("explode")
        elseif e == "hit" then ctx.audio:cue("hit")
        elseif e == "win" then ctx.audio:cue("win")
        elseif e == "levelup" then ctx.audio:cue("levelup")
        elseif e == "gameover" then ctx.audio:cue("gameover") end
      end
    end
    if g.state == "over" then
      if self.mode == "play" and not self.recorded then record(g.score); self.recorded = true end
      if self.mode == "attract" and g.over_t > 1.5 then self.game = Game.new(floor(self.time * 1000), true) end
    end
  end
end

local function pie(s, cx, cy, r, a0, a1, color)
  local pts = { { cx, cy } }
  local n = 14
  for i = 0, n do
    local a = a0 + (a1 - a0) * i / n
    pts[#pts + 1] = { cx + cos(a) * r, cy + sin(a) * r }
  end
  s:polygon(pts, color)
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  local sc = min(pw / (W * 8), ph / (H * 8))
  sc = max(1, floor(sc * 8)) / 8   -- whole pixels per tile eighth keeps the walls crisp
  local ox, oy = floor((pw - W * 8 * sc) / 2), floor((ph - H * 8 * sc) / 2)
  oy = oy - (oy % 4)
  local T = 8 * sc
  local function X(tx) return ox + tx * T end
  local function Y(ty) return oy + ty * T end
  local wallc = self.rich and "#3a5cff" or "#5555ff"
  if self.rich then s:gradient_v(0, 0, pw, ph, { "#02030c", "#040616", "#02030c" }) end
  -- walls: a line along every edge between a wall and an open tile, with a glow
  local lw = max(1.0, T * 0.14)
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      if g:wall(x, y) and MAZE[y + 1]:sub(x + 1, x + 1) == "#" then
        local function open(tx, ty) return not (g:wall(tx, ty) and (ty >= 0 and ty < H and tx >= 0 and tx < W)) or (tx >= 0 and tx < W and ty >= 0 and ty < H and MAZE[ty + 1]:sub(tx + 1, tx + 1) ~= "#") end
        local x0, y0, x1, y1 = X(x) + 0.5, Y(y) + 0.5, X(x + 1) - 0.5, Y(y + 1) - 0.5
        local function edge(ax, ay, bx, by)
          if self.rich then s:line(ax, ay, bx, by, { 60, 100, 255, 60 }, lw * 3) end
          s:line(ax, ay, bx, by, wallc, lw)
        end
        if open(x, y - 1) and y > 0 then edge(x0, y0, x1, y0) end
        if open(x, y + 1) and y < H - 1 then edge(x0, y1, x1, y1) end
        if open(x - 1, y) and x > 0 then edge(x0, y0, x0, y1) end
        if open(x + 1, y) and x < W - 1 then edge(x1, y0, x1, y1) end
      end
    end
  end
  -- the ghost-house door
  s:rect(floor(X(DOOR[1])), floor(Y(DOOR[2]) + T / 2) - 1, floor(T), max(1, floor(T * 0.12)), self.rich and "#ffb6e0" or "#ff00ff")
  -- dots and pellets
  local pulse = 0.7 + 0.3 * sin(self.time * 8)
  for k in pairs(g.dots) do
    local x, y = k % W, floor(k / W)
    s:disc(X(x + 0.5), Y(y + 0.5), max(0.6, T * 0.09), self.rich and "#ffd9a0" or "#ffff00")
  end
  for k in pairs(g.pellets) do
    local x, y = k % W, floor(k / W)
    s:disc(X(x + 0.5), Y(y + 0.5), max(1.0, T * 0.27 * pulse), self.rich and "#ffe6b0" or "#ffffff")
  end
  if g.fruit then
    local fx, fy = X(g.fruit.x + 0.5), Y(g.fruit.y + 0.5)
    s:disc(fx - T * 0.12, fy + T * 0.1, T * 0.2, self.rich and "#ff2a4a" or "#ff0000")
    s:disc(fx + T * 0.16, fy + T * 0.14, T * 0.2, self.rich and "#ff2a4a" or "#ff0000")
    s:line(fx - T * 0.1, fy - T * 0.1, fx + T * 0.05, fy - T * 0.4, self.rich and "#60e060" or "#00ff00", max(1, T * 0.08))
  end
  -- the ghosts
  for _, n in ipairs(NAMES) do
    local gh = g.ghosts[n]
    local v = DIRS[gh.dir] or { 0, 0 }
    local gx, gy = gh.x + 0.5 + v[1] * gh.t, gh.y + 0.5 + v[2] * gh.t
    if gh.state == "house" then gy = gy + sin(self.time * 6 + #n) * 0.1 end
    local cx, cy, r = X(gx), Y(gy), T * 0.46
    local body = self.rich and GHOST_COLORS[n] or GHOST_BASIC[n]
    local blue = gh.frightened and gh.state == "active"
    if blue then
      body = (g.frightened_t < 2 and floor(g.frightened_t * 6) % 2 == 0) and "#ffffff" or (self.rich and "#2a3cff" or "#5555ff")
    end
    if gh.state ~= "eaten" then
      s:disc(cx, cy - r * 0.1, r, body)
      s:rect(floor(cx - r), floor(cy - r * 0.1), floor(2 * r), floor(r * 1.1), body)
      -- a zigzag skirt
      local base = cy + r * 1.0
      local pts = { { cx - r, base }, }
      for i = 0, 4 do pts[#pts + 1] = { cx - r + (i + 0.5) * (2 * r / 5), base - ((i + floor(self.time * 8)) % 2) * r * 0.28 } end
      pts[#pts + 1] = { cx + r, base }
      pts[#pts + 1] = { cx + r, base - r * 0.35 }
      pts[#pts + 1] = { cx - r, base - r * 0.35 }
      s:polygon(pts, body)
    end
    if blue then
      s:disc(cx - r * 0.35, cy - r * 0.2, max(0.5, r * 0.14), "#ffe0e0")
      s:disc(cx + r * 0.35, cy - r * 0.2, max(0.5, r * 0.14), "#ffe0e0")
    else
      for _, side in ipairs({ -1, 1 }) do
        s:disc(cx + side * r * 0.38, cy - r * 0.25, max(0.7, r * 0.27), "#ffffff")
        s:disc(cx + side * r * 0.38 + v[1] * r * 0.12, cy - r * 0.25 + v[2] * r * 0.12, max(0.5, r * 0.14), "#1a2cff")
      end
    end
  end
  -- Chompers
  local p = g.pac
  local pv = DIRS[p.dir] or DIRS[p.want] or { -1, 0 }
  local px, py = X(p.x + 0.5 + (DIRS[p.dir] and DIRS[p.dir][1] or 0) * p.t), Y(p.y + 0.5 + (DIRS[p.dir] and DIRS[p.dir][2] or 0) * p.t)
  local base_angle = math.atan(pv[2], pv[1])
  local mouth = (g.state == "dying") and (pi * (1 - max(0, g.death_t) / 1.6)) or (0.05 + 0.55 * abs(sin(p.mouth)))
  if g.state == "dying" and g.death_t <= 0 then mouth = pi end
  local pr = T * 0.48
  local pc = self.rich and "#ffe03a" or "#ffff00"
  if g.state == "dying" then
    pie(s, px, py, pr, -pi / 2 + mouth, 3 * pi / 2 - mouth, pc)
  else
    pie(s, px, py, pr, base_angle + mouth, base_angle + 2 * pi - mouth, pc)
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "attract" then
    canvas:put(canvas.width // 2 - 5, 1 + (canvas.height - 2) // 2 - 2, " CHOMPERS ", { fg = sdk.palette.YELLOW, bg = { 0, 0, 0 }, bold = true })
  end
  if g.state == "ready" and self.mode == "play" then canvas:put(canvas.width // 2 - 3, 1 + (canvas.height - 2) // 2 + 3, " READY! ", { fg = sdk.palette.YELLOW, bg = { 0, 0, 0 }, bold = true }) end
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "CHOMPERS", g.score, g.lives, g.level)
    if g.state == "over" then sdk.arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: attract   q: leave", false) end
    sdk.arcade.footer(canvas, "arrows steer   p pause   m mute   q quit   dots left " .. g.left)
  else
    local top = string.format(" HIGH %05d ", highs[1])
    canvas:put(0, 0, " CHOMPERS   attract mode" .. string.rep(" ", max(0, canvas.width - 25 - #top)) .. top, { fg = sdk.palette.GRAY })
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     arrows steer     m mute     q quit")
    else
      local t = {}
      for i, v2 in ipairs(highs) do t[i] = string.format("%d", v2) end
      sdk.arcade.footer(canvas, "high scores  " .. table.concat(t, "  "))
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Chompers needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
