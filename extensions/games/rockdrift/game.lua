-- Rockdrift: an asteroid-field homage to the 1979 vector arcade original. Original code and art.
-- Rules after the classic: a ship that rotates, thrusts and drifts on a screen that wraps; at most four shots, each with a short
-- range; rocks split large to medium to small, worth 20, 50 and 100; waves begin with four large rocks and add two each time, to
-- eleven; a large saucer (200, fires at random) and, once the score is high, a small saucer (1000, aims at the ship, ever more
-- accurately); hyperspace on Down with a chance of a failed jump; an extra ship at every 10000; the field's heartbeat quickens
-- as the rocks thin out. The rules live in Game (no terminal, seeded); the scene draws vector lines with a glow.
local gfx = sdk.gfx
local floor, ceil, abs, min, max, sin, cos, sqrt, atan, pi = math.floor, math.ceil, math.abs, math.min, math.max, math.sin, math.cos, math.sqrt, math.atan, math.pi

local WU, HU = 256, 192
local TURN, THRUST, DRAG, MAX_SPEED = 4.4, 115, 0.25, 190
local BULLET_SPEED, BULLET_LIFE, MAX_BULLETS = 230, 0.95, 4
local RADII = { [3] = 15, [2] = 8, [1] = 4 }
local POINTS = { [3] = 20, [2] = 50, [1] = 100 }
local SPEED = { [3] = { 18, 38 }, [2] = { 34, 62 }, [1] = { 52, 90 } }
local SHIP_R = 4.5
local EXTRA = 10000

Game = {}
Game.__index = Game
Game.WU, Game.HU, Game.RADII, Game.POINTS = WU, HU, RADII, POINTS

local function wrap(v, m) return v - floor(v / m) * m end
local function rnd(a, b) return a + (b - a) * math.random() end

local function make_rock(x, y, size, speed_mul)
  local a = rnd(0, 2 * pi)
  local sp = rnd(SPEED[size][1], SPEED[size][2]) * (speed_mul or 1)
  local verts = {}
  local n = 11
  for i = 1, n do verts[i] = rnd(0.72, 1.12) end
  return { x = x, y = y, vx = cos(a) * sp, vy = sin(a) * sp, size = size, r = RADII[size], angle = rnd(0, 2 * pi), spin = rnd(-1.2, 1.2), verts = verts }
end

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.score, g.lives, g.wave, g.attract = 0, 3, 1, attract or false
  g.state, g.t, g.over_t = "play", 0.0, 0.0
  g.next_extra = EXTRA
  g.events = {}
  g.bullets, g.sbullets, g.debris = {}, {}, {}
  g:spawn_ship()
  g:new_wave()
  return g
end

function Game:spawn_ship()
  self.ship = { x = WU / 2, y = HU / 2, vx = 0, vy = 0, a = -pi / 2, thrusting = false, safe = 2.0, wait = 0.0 }
  self.fire_held = false
end

function Game:new_wave()
  self.rocks = {}
  local n = min(11, 2 + 2 * self.wave)
  for _ = 1, n do
    -- from the edges, away from the ship
    local x, y
    if math.random() < 0.5 then x, y = rnd(0, WU), (math.random() < 0.5 and 4 or HU - 4) else x, y = (math.random() < 0.5 and 4 or WU - 4), rnd(0, HU) end
    self.rocks[#self.rocks + 1] = make_rock(x, y, 3, 1 + 0.05 * min(self.wave - 1, 8))
  end
  self.saucer, self.saucer_clock = nil, rnd(9, 14)
  self.beat_clock, self.beat = 0.0, 0
  self.wave_clock = 0.0
end

function Game:rocks_left_weight()
  local w = 0
  for _, r in ipairs(self.rocks) do w = w + (r.size == 3 and 4 or r.size == 2 and 2 or 1) end
  return w
end

function Game:beat_interval()
  local full = 4 * min(11, 2 + 2 * self.wave)
  return 0.28 + 0.8 * min(1, self:rocks_left_weight() / full)
end

function Game:add_score(p)
  self.score = self.score + p
  if self.score >= self.next_extra then
    self.next_extra = self.next_extra + EXTRA
    self.lives = self.lives + 1
    self.events[#self.events + 1] = "levelup"
  end
end

function Game:blow_rock(i)
  local r = self.rocks[i]
  table.remove(self.rocks, i)
  self:add_score(POINTS[r.size])
  self.events[#self.events + 1] = r.size == 3 and "explode" or "hit"
  self.burst = self.burst or {}
  self.burst[#self.burst + 1] = { r.x, r.y, r.size }
  if r.size > 1 then
    for _ = 1, 2 do
      local c = make_rock(r.x, r.y, r.size - 1, 1 + 0.05 * min(self.wave - 1, 8))
      c.vx, c.vy = c.vx + r.vx * 0.4, c.vy + r.vy * 0.4
      self.rocks[#self.rocks + 1] = c
    end
  end
end

function Game:kill_ship()
  self.lives = self.lives - 1
  self.events[#self.events + 1] = "hit"
  self.burst = self.burst or {}
  self.burst[#self.burst + 1] = { self.ship.x, self.ship.y, 3 }
  self.ship = nil
  if self.lives <= 0 then
    self.state = "over"
    self.over_t = 0.0
    self.events[#self.events + 1] = "gameover"
  else
    self.respawn_wait = 1.8
  end
end

local function dist2(ax, ay, bx, by)
  local dx, dy = abs(ax - bx), abs(ay - by)
  dx, dy = min(dx, WU - dx), min(dy, HU - dy)   -- the field wraps
  return dx * dx + dy * dy
end
Game.dist2 = dist2

function Game:ship_area_clear()
  for _, r in ipairs(self.rocks) do if dist2(r.x, r.y, WU / 2, HU / 2) < (r.r + 22) ^ 2 then return false end end
  if self.saucer and dist2(self.saucer.x, self.saucer.y, WU / 2, HU / 2) < 40 ^ 2 then return false end
  return true
end

function Game:hyperspace()
  local s = self.ship
  s.x, s.y, s.vx, s.vy = rnd(8, WU - 8), rnd(8, HU - 8), 0, 0
  s.safe = 0.5
  self.events[#self.events + 1] = "bounce"
  -- a jump can fail: the more rocks, the likelier
  if math.random() < 0.08 + 0.01 * #self.rocks then self:kill_ship() end
end

function Game:spawn_saucer()
  local small = self.score >= 10000 and math.random() < min(0.9, 0.3 + (self.score - 10000) / 40000)
  local dir = math.random() < 0.5 and 1 or -1
  self.saucer = { x = dir > 0 and 0 or WU, y = rnd(20, HU - 20), dir = dir, small = small, r = small and 5 or 8, fire = 1.0, turn = rnd(1.0, 2.5), vy = 0 }
  self.events[#self.events + 1] = "saucer"
end

function Game:saucer_shot()
  local sa = self.saucer
  local ang
  if sa.small and self.ship then
    -- aimed, with an error that shrinks as the score climbs
    local err = max(0.04, 0.6 - self.score / 60000)
    local dx, dy = self.ship.x - sa.x, self.ship.y - sa.y
    ang = atan(dy, dx) + rnd(-err, err)
  else
    ang = rnd(0, 2 * pi)
  end
  self.sbullets[#self.sbullets + 1] = { x = sa.x, y = sa.y, vx = cos(ang) * 95, vy = sin(ang) * 95, life = 1.5 }
  self.events[#self.events + 1] = "laser"
end

-- input: { left, right, up (thrust), down (hyperspace), fire }
function Game:step(dt, input)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; self:move_world(dt); return end
  if self.attract then input = self:autopilot() end
  local s = self.ship
  if not s then
    self.respawn_wait = (self.respawn_wait or 0) - dt
    if self.respawn_wait <= 0 and self:ship_area_clear() then self:spawn_ship(); s = self.ship end
  end
  if s then
    s.a = s.a + ((input.right and 1 or 0) - (input.left and 1 or 0)) * TURN * dt
    s.thrusting = input.up and true or false
    if s.thrusting then s.vx = s.vx + cos(s.a) * THRUST * dt; s.vy = s.vy + sin(s.a) * THRUST * dt end
    local drag = 1 - DRAG * dt
    s.vx, s.vy = s.vx * drag, s.vy * drag
    local sp = sqrt(s.vx ^ 2 + s.vy ^ 2)
    if sp > MAX_SPEED then s.vx, s.vy = s.vx / sp * MAX_SPEED, s.vy / sp * MAX_SPEED end
    s.x, s.y = wrap(s.x + s.vx * dt, WU), wrap(s.y + s.vy * dt, HU)
    s.safe = max(0, s.safe - dt)
    if input.fire and not self.fire_held and #self.bullets < MAX_BULLETS then
      self.bullets[#self.bullets + 1] = { x = s.x + cos(s.a) * 6, y = s.y + sin(s.a) * 6, vx = cos(s.a) * BULLET_SPEED + s.vx * 0.5, vy = sin(s.a) * BULLET_SPEED + s.vy * 0.5, life = BULLET_LIFE }
      self.events[#self.events + 1] = "laser"
    end
    self.fire_held = input.fire and true or false
    if input.down and not self.hyper_held then self:hyperspace(); s = self.ship end
    self.hyper_held = input.down and true or false
  end
  self:move_world(dt)
  -- shots against rocks and saucers
  local kept = {}
  for _, b in ipairs(self.bullets) do
    local hit = false
    for i, r in ipairs(self.rocks) do
      if dist2(b.x, b.y, r.x, r.y) <= (r.r + 1) ^ 2 then self:blow_rock(i); hit = true; break end
    end
    if not hit and self.saucer and dist2(b.x, b.y, self.saucer.x, self.saucer.y) <= (self.saucer.r + 1) ^ 2 then
      self:add_score(self.saucer.small and 1000 or 200)
      self.events[#self.events + 1] = "explode"
      self.burst = self.burst or {}
      self.burst[#self.burst + 1] = { self.saucer.x, self.saucer.y, 2 }
      self.saucer = nil
      hit = true
    end
    if not hit then kept[#kept + 1] = b end
  end
  self.bullets = kept
  -- hazards against the ship
  s = self.ship
  if s and s.safe <= 0 then
    for _, r in ipairs(self.rocks) do
      if dist2(s.x, s.y, r.x, r.y) <= (r.r + SHIP_R - 1) ^ 2 then self:kill_ship(); break end
    end
    s = self.ship
    if s and self.saucer and dist2(s.x, s.y, self.saucer.x, self.saucer.y) <= (self.saucer.r + SHIP_R) ^ 2 then self:kill_ship() end
    s = self.ship
    if s then
      for i, b in ipairs(self.sbullets) do
        if dist2(s.x, s.y, b.x, b.y) <= (SHIP_R + 1) ^ 2 then table.remove(self.sbullets, i); self:kill_ship(); break end
      end
    end
  end
  -- the saucer
  if self.saucer then
    local sa = self.saucer
    sa.fire = sa.fire - dt
    if sa.fire <= 0 then self:saucer_shot(); sa.fire = sa.small and 0.9 or 1.3 end
    sa.turn = sa.turn - dt
    if sa.turn <= 0 then sa.vy = ({ -28, 0, 28 })[math.random(3)]; sa.turn = rnd(1.0, 2.5) end
  else
    self.saucer_clock = self.saucer_clock - dt
    if self.saucer_clock <= 0 and #self.rocks > 0 then self:spawn_saucer(); self.saucer_clock = rnd(11, 18) end
  end
  -- the heartbeat
  self.beat_clock = self.beat_clock - dt
  if self.beat_clock <= 0 and #self.rocks > 0 then
    self.beat = 1 - self.beat
    self.beat_clock = self:beat_interval()
    self.events[#self.events + 1] = "beat"
  end
  if #self.rocks == 0 and not self.saucer then
    self.wave_clock = self.wave_clock + dt
    if self.wave_clock > 1.5 then
      self.wave = self.wave + 1
      self.events[#self.events + 1] = "levelup"
      self.sbullets = {}
      self:new_wave()
    end
  end
end

function Game:move_world(dt)
  for _, r in ipairs(self.rocks) do
    r.x, r.y, r.angle = wrap(r.x + r.vx * dt, WU), wrap(r.y + r.vy * dt, HU), r.angle + r.spin * dt
  end
  local kept = {}
  for _, b in ipairs(self.bullets) do
    b.life = b.life - dt
    b.x, b.y = wrap(b.x + b.vx * dt, WU), wrap(b.y + b.vy * dt, HU)
    if b.life > 0 then kept[#kept + 1] = b end
  end
  self.bullets = kept
  kept = {}
  for _, b in ipairs(self.sbullets) do
    b.life = b.life - dt
    b.x, b.y = wrap(b.x + b.vx * dt, WU), wrap(b.y + b.vy * dt, HU)
    if b.life > 0 then kept[#kept + 1] = b end
  end
  self.sbullets = kept
  if self.saucer then
    local sa = self.saucer
    sa.x = sa.x + sa.dir * (sa.small and 50 or 36) * dt
    sa.y = wrap(sa.y + sa.vy * dt, HU)
    if sa.x < -10 or sa.x > WU + 10 then self.saucer = nil end
  end
end

-- The attract mode: turn toward the nearest rock, fire when roughly aligned, thrust a little when it is safe to.
function Game:autopilot()
  local input = {}
  local s = self.ship
  if not s then return input end
  local best, target = 1e9, nil
  for _, r in ipairs(self.rocks) do
    local d = dist2(s.x, s.y, r.x, r.y)
    if d < best then best, target = d, r end
  end
  if target then
    local dx, dy = target.x - s.x, target.y - s.y
    if abs(dx) > WU / 2 then dx = dx - (dx > 0 and WU or -WU) end
    if abs(dy) > HU / 2 then dy = dy - (dy > 0 and HU or -HU) end
    local want = atan(dy, dx)
    local diff = (want - s.a + pi) % (2 * pi) - pi
    if diff > 0.08 then input.right = true elseif diff < -0.08 then input.left = true end
    input.fire = abs(diff) < 0.25 and sqrt(best) < 110 and (floor(self.t * 6) % 2 == 0)
    if best < 40 ^ 2 then input.up = abs(diff) > 1.5 end
  end
  return input
end

-- ---------------------------------------------------------------- the scene

local highs = { 0, 0, 0, 0, 0 }
local HOLD = 0.22
local Scene = { title = "Rockdrift", min_size = { 60, 24 } }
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
  self.held = { left = -1, right = -1, up = -1, down = -1, fire = -1 }
  self.fire = false
  self.sparks = gfx.sparks(5, 0)
  self.fxq = {}
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  local now = self.time
  for _, a in ipairs(actions) do
    if a == "left" then self.held.left = now + HOLD; self.held.right = -1
    elseif a == "right" then self.held.right = now + HOLD; self.held.left = -1
    elseif a == "up" then self.held.up = now + HOLD; self.held.down = -1
    elseif a == "down" then self.held.down = now + 0.05; self.held.up = -1
    elseif a == "fire" or a == "select" then self.fire = true; self.held.fire = now + 0.04 end
  end
  if self.fire and self.mode == "play" and self.game.state == "over" and self.game.over_t > 0.8 then
    self.mode, self.fire = "attract", false
    self.game = Game.new(floor(now * 1000), true)
  end
  if self.fire and self.mode == "attract" then
    self.game = Game.new(floor(now * 1000), false)
    self.mode, self.fire, self.recorded = "play", false, false
    ctx.audio:cue("select")
  end
  local step = 1 / 60
  self.carry = self.carry + min(dt, step * 6)
  local n = 0
  while self.carry >= step and n < 6 do
    self.carry = self.carry - step
    n = n + 1
    local g = self.game
    g:step(step, { left = self.held.left > now, right = self.held.right > now, up = self.held.up > now, down = self.held.down > now, fire = self.held.fire > now })
    if g.burst then
      for _, b in ipairs(g.burst) do self:fx(b[1], b[2], 8 + 6 * b[3], 20 + 14 * b[3], 0.7, "#ffffff", 360, 0) end
      g.burst = nil
    end
    if self.mode == "play" then
      for _, e in ipairs(g.events) do
        if e == "beat" then ctx.audio:blip(g.beat == 0 and 55 or 49, 60, "tri", 0.3)
        elseif e == "laser" then ctx.audio:cue("laser")
        elseif e == "explode" then ctx.audio:cue("explode")
        elseif e == "hit" then ctx.audio:cue("hit")
        elseif e == "levelup" then ctx.audio:cue("levelup")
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

local function glow_line(s, rich, x0, y0, x1, y1, w, col)
  if rich then s:line(x0, y0, x1, y1, { 120, 170, 255, 70 }, w * 3) end
  s:line(x0, y0, x1, y1, col, w)
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  local sc = min(pw / WU, ph / HU)
  local ox, oy = floor((pw - WU * sc) / 2), floor((ph - HU * sc) / 2)
  local function X(x) return ox + x * sc end
  local function Y(y) return oy + y * sc end
  flush(self, X, Y, sc)
  if self.rich then
    s:gradient_v(0, 0, pw, ph, { "#02030a", "#050818", "#02030a" })
    for i = 1, 50 do s:set((i * 89) % pw, (i * 47) % ph, i % 4 == 0 and "#8090c8" or "#3a4268") end
  end
  s:frame(ox - 1, oy - 1, floor(WU * sc) + 2, floor(HU * sc) + 2, self.rich and "#2a3466" or "#000080", 1)
  local w = max(1.0, 1.1 * sc)
  local white = self.rich and "#e8f0ff" or "#ffffff"
  -- rocks
  for _, r in ipairs(g.rocks) do
    local pts = {}
    local n = #r.verts
    for i = 1, n do
      local a = r.angle + (i - 1) / n * 2 * pi
      pts[i] = { X(r.x + cos(a) * r.r * r.verts[i]), Y(r.y + sin(a) * r.r * r.verts[i]) }
    end
    if self.rich then s:polyline(pts, { 120, 170, 255, 60 }, w * 3, true) end
    s:polyline(pts, white, w, true)
  end
  -- the ship
  local sh = g.ship
  if sh and not (sh.safe > 0 and floor(sh.safe * 10) % 2 == 0) then
    local function P(a, d) return X(sh.x + cos(sh.a + a) * d), Y(sh.y + sin(sh.a + a) * d) end
    local nx, ny = P(0, 7)
    local lx, ly = P(2.5, 5.5)
    local rx, ry = P(-2.5, 5.5)
    local mx, my = P(pi, 2.5)
    glow_line(s, self.rich, nx, ny, lx, ly, w, white)
    glow_line(s, self.rich, nx, ny, rx, ry, w, white)
    glow_line(s, self.rich, lx, ly, mx, my, w, white)
    glow_line(s, self.rich, rx, ry, mx, my, w, white)
    if sh.thrusting and floor(g.t * 30) % 2 == 0 then
      local fx, fy = P(pi, 7 + 2 * math.random())
      glow_line(s, self.rich, mx, my, fx, fy, w, self.rich and "#ffb060" or "#ffff00")
    end
  end
  -- the saucer
  local sa = g.saucer
  if sa then
    local r = sa.r * sc
    local x, y = X(sa.x), Y(sa.y)
    glow_line(s, self.rich, x - r, y, x + r, y, w, white)
    glow_line(s, self.rich, x - r, y, x - r * 0.5, y + r * 0.45, w, white)
    glow_line(s, self.rich, x + r, y, x + r * 0.5, y + r * 0.45, w, white)
    glow_line(s, self.rich, x - r * 0.5, y + r * 0.45, x + r * 0.5, y + r * 0.45, w, white)
    glow_line(s, self.rich, x - r * 0.5, y, x - r * 0.25, y - r * 0.5, w, white)
    glow_line(s, self.rich, x + r * 0.5, y, x + r * 0.25, y - r * 0.5, w, white)
    glow_line(s, self.rich, x - r * 0.25, y - r * 0.5, x + r * 0.25, y - r * 0.5, w, white)
  end
  for _, b in ipairs(g.bullets) do s:disc(X(b.x), Y(b.y), max(0.8, 0.9 * sc), "#ffffff") end
  for _, b in ipairs(g.sbullets) do s:disc(X(b.x), Y(b.y), max(0.8, 0.9 * sc), self.rich and "#ff8a8a" or "#ff0000") end
  self.sparks:draw(s, max(1.0, sc))
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 110))
    local label = "ROCKDRIFT"
    s:text_gradient(floor((pw - gfx.text_width(label, scl)) / 2), floor(ph * 0.42), label, { "#ffffff", "#9fb6ff", "#845df9" }, scl, true)
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "ROCKDRIFT", g.score, g.lives, g.wave)
    if g.state == "over" then sdk.arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: attract   q: leave", false) end
    sdk.arcade.footer(canvas, "left/right turn   up thrust   space fire   down hyperspace   p pause   q quit")
  else
    local top = string.format(" HIGH %05d ", highs[1])
    canvas:put(0, 0, " ROCKDRIFT   attract mode" .. string.rep(" ", max(0, canvas.width - 26 - #top)) .. top, { fg = sdk.palette.GRAY })
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     arrows turn/thrust     m mute     q quit")
    else
      local t = {}
      for i, v in ipairs(highs) do t[i] = string.format("%d", v) end
      sdk.arcade.footer(canvas, "high scores  " .. table.concat(t, "  "))
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Rockdrift needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
