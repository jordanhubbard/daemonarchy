-- Shatter: a brick-breaking homage to the 1976 arcade original. Original code and art.
-- Rules after the classic: eight rows of fourteen bricks scoring 1, 1, 3, 3, 5, 5, 7, 7 from the bottom, the ball speeds up on
-- its 4th and 12th hit and when it first reaches the orange and the red rows, the paddle halves when the ball first touches the
-- ceiling, the ball leaves the paddle at an angle set by where it lands, five balls a game.
-- The rules live in Game (no terminal, seeded), the drawing in the scene, on the SDK pixel layer (sdk.gfx).
local gfx = sdk.gfx
local floor, ceil, abs, sin, cos, rad, sqrt, min, max = math.floor, math.ceil, math.abs, math.sin, math.cos, math.rad, math.sqrt, math.min, math.max

-- World units are pixels of a 224 x 180 playfield; the scene scales it to whatever the terminal gives.
local LW, LH = 224, 180
local COLS, ROWS, BW, BH, TOP, CEIL = 14, 8, 16, 8, 26, 8
local PAD_Y, PAD_H, PAD_W = LH - 16, 4, 28
local BALL_R = 2.2
local PADDLE_SPEED = 190
local SPEEDS = { 105, 140, 175, 210, 245 }   -- px/s: start, 4th hit, 12th hit, orange row, red row
local ROW_POINTS = { 7, 7, 5, 5, 3, 3, 1, 1 }
local BALLS = 5

local function has(actions, name)
  for _, a in ipairs(actions) do if a == name then return true end end
  return false
end

Game = {}
Game.__index = Game
Game.LW, Game.LH, Game.COLS, Game.ROWS, Game.BW, Game.BH, Game.TOP = LW, LH, COLS, ROWS, BW, BH, TOP

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.score, g.balls, g.wall, g.attract = 0, BALLS, 1, attract or false
  g.state, g.t, g.over_t = "serve", 0.0, 0.0
  g.events = {}
  g:new_wall()
  g:new_ball()
  return g
end

function Game:new_wall()
  self.bricks, self.bricks_left = {}, 0
  for r = 0, ROWS - 1 do
    for c = 0, COLS - 1 do self.bricks[r * COLS + c] = true; self.bricks_left = self.bricks_left + 1 end
  end
end

function Game:has_brick(r, c) return r >= 0 and r < ROWS and c >= 0 and c < COLS and self.bricks[r * COLS + c] == true end

-- A fresh ball: on the paddle, full-width paddle, the speed tiers reset.
function Game:new_ball()
  self.paddle_w = PAD_W
  self.paddle = LW / 2
  self.hits, self.tier, self.top_hit = 0, 1, false
  self.ball = { self.paddle, PAD_Y - BALL_R - 0.5 }
  self.vel = { 0.0, 0.0 }
  self.state = "serve"
  self.serve_t = 0.0
end

function Game:speed() return SPEEDS[self.tier] end

function Game:set_tier(t)
  if t > self.tier then
    self.tier = t
    local v = self.vel
    local n = sqrt(v[1] ^ 2 + v[2] ^ 2)
    if n > 0 then v[1], v[2] = v[1] / n * self:speed(), v[2] / n * self:speed() end
  end
end

function Game:launch()
  local a = rad(math.random(-25, 25))
  local s = self:speed()
  self.vel = { s * sin(a), -s * cos(a) }
  self.state = "play"
  self.events[#self.events + 1] = "paddle"
end

-- The ball leaves the paddle at up to 62 degrees from vertical, by where it hit (the classic had eight zones).
function Game:paddle_bounce()
  local off = max(-1, min(1, (self.ball[1] - self.paddle) / (self.paddle_w / 2)))
  local a = rad(off * 62)
  local s = self:speed()
  self.vel = { s * sin(a), -s * cos(a) }
  self.ball[2] = PAD_Y - BALL_R - 0.01
  self.hits = self.hits + 1
  if self.hits >= 12 then self:set_tier(3) elseif self.hits >= 4 then self:set_tier(2) end
  self.events[#self.events + 1] = "paddle"
end

-- Returns the row and column of a brick the ball overlaps, if any.
function Game:brick_at(x, y)
  local c0, c1 = floor((x - BALL_R) / BW), floor((x + BALL_R) / BW)
  local r0, r1 = floor((y - BALL_R - TOP) / BH), floor((y + BALL_R - TOP) / BH)
  for r = r0, r1 do
    for c = c0, c1 do
      if self:has_brick(r, c) then
        local bx, by = c * BW, TOP + r * BH
        local nx, ny = max(bx, min(x, bx + BW)), max(by, min(y, by + BH))
        if (x - nx) ^ 2 + (y - ny) ^ 2 <= BALL_R * BALL_R then return r, c end
      end
    end
  end
  return nil
end

function Game:break_brick(r, c)
  self.bricks[r * COLS + c] = nil
  self.bricks_left = self.bricks_left - 1
  self.score = self.score + ROW_POINTS[r + 1]
  self.hits = self.hits + 1
  if r <= 1 then self:set_tier(5) elseif r <= 3 then self:set_tier(4) end
  if self.hits >= 12 then self:set_tier(3) elseif self.hits >= 4 then self:set_tier(2) end
  self.broken = self.broken or {}
  self.broken[#self.broken + 1] = { r, c }
  self.events[#self.events + 1] = "brick"
end

function Game:move_ball(dt)
  local b, v = self.ball, self.vel
  local n = max(1, ceil(self:speed() * dt / 1.2))
  local h = dt / n
  for _ = 1, n do
    v = self.vel   -- a bounce replaces the velocity table
    local px, py = b[1], b[2]
    b[1], b[2] = b[1] + v[1] * h, b[2] + v[2] * h
    if b[1] < BALL_R then b[1] = BALL_R; v[1] = abs(v[1]); self.events[#self.events + 1] = "wall" end
    if b[1] > LW - BALL_R then b[1] = LW - BALL_R; v[1] = -abs(v[1]); self.events[#self.events + 1] = "wall" end
    if b[2] < CEIL + BALL_R then
      b[2] = CEIL + BALL_R; v[2] = abs(v[2]); self.events[#self.events + 1] = "wall"
      if not self.top_hit then self.top_hit = true; self.paddle_w = PAD_W / 2; self.events[#self.events + 1] = "shrink" end
    end
    if v[2] > 0 and b[2] + BALL_R >= PAD_Y and py + BALL_R <= PAD_Y + PAD_H + 1 and abs(b[1] - self.paddle) <= self.paddle_w / 2 + BALL_R then
      self:paddle_bounce()
    end
    local r, c = self:brick_at(b[1], b[2])
    if r then
      local bx, by = c * BW, TOP + r * BH
      -- Came in from above or below: turn vertically; from the side: turn horizontally.
      if py + BALL_R <= by or py - BALL_R >= by + BH then v[2] = -v[2] else v[1] = -v[1] end
      b[1], b[2] = px, py
      self:break_brick(r, c)
      if self.bricks_left == 0 then
        self.wall = self.wall + 1
        self.score = self.score + 0
        self:new_wall()
        self:new_ball()
        self.events[#self.events + 1] = "levelup"
        return
      end
    end
    if b[2] > LH + BALL_R then
      self.balls = self.balls - 1
      self.events[#self.events + 1] = "lose"
      if self.balls <= 0 then
        self.state = "over"
        self.over_t = 0.0
        self.events[#self.events + 1] = "gameover"
      else
        self:new_ball()
      end
      return
    end
  end
end

-- input: { left = bool, right = bool, fire = bool }
function Game:step(dt, input)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then input = self:autopilot() end
  local dir = (input.right and 1 or 0) - (input.left and 1 or 0)
  self.paddle = max(self.paddle_w / 2, min(LW - self.paddle_w / 2, self.paddle + dir * PADDLE_SPEED * dt))
  if self.state == "serve" then
    self.serve_t = self.serve_t + dt
    self.ball = { self.paddle, PAD_Y - BALL_R - 0.5 }
    if input.fire then self:launch() end
    return
  end
  self:move_ball(dt)
end

-- The attract mode plays itself: aim the paddle at where the ball will arrive, a little late, and serve after a moment.
function Game:autopilot()
  local input = { fire = self.state == "serve" and self.serve_t > 0.7 }
  local target = self.ball[1]
  if self.state == "play" and self.vel[2] > 0 then
    local t = (PAD_Y - self.ball[2]) / self.vel[2]
    target = self.ball[1] + self.vel[1] * t
    while target < 0 or target > LW do target = target < 0 and -target or 2 * LW - target end
  end
  if target < self.paddle - 3 then input.left = true elseif target > self.paddle + 3 then input.right = true end
  return input
end

-- ---------------------------------------------------------------- the scene

-- Two looks. With 256 colours or more the bricks are bevelled and tinted; on the 16-colour console a tint of a hue collapses to
-- white or grey, so the bricks use the console's own saturated colours and the shade glyphs do the blending.
local RICH = {
  base = { "#e8403a", "#e8403a", "#f08a2c", "#f08a2c", "#3cc65a", "#3cc65a", "#f2d63c", "#f2d63c" },
  light = { "#ff8d82", "#ff8d82", "#ffc27a", "#ffc27a", "#93f0a4", "#93f0a4", "#fff09a", "#fff09a" },
  dark = { "#8e1d1a", "#8e1d1a", "#97500f", "#97500f", "#1c7a32", "#1c7a32", "#9a8412", "#9a8412" },
}
local BASIC = {
  base = { "#ff0000", "#ff0000", "#c4a100", "#c4a100", "#00ff00", "#00ff00", "#ffff00", "#ffff00" },
  dark = { "#800000", "#800000", "#6b5800", "#6b5800", "#008000", "#008000", "#808000", "#808000" },
}
local ROW_COLORS = RICH.base
local HOLD = 0.28   -- a terminal sends a key press, a pause, then repeats: a direction stays latched this long
local highs = { 0, 0, 0, 0, 0 }

local Scene = { title = "Shatter", min_size = { 60, 24 } }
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
  self.game = Game.new(1, true)
  self.mode = "attract"
  self.carry, self.time = 0.0, 0.0
  self.held = { left = -1, right = -1 }
  self.fire = false
  self.sparks = gfx.sparks(7, 140)
  self.fxq = {}
  self.trail = {}
  self.shake, self.flash = 0.0, 0.0
  self.recorded = false
  self.rich = ctx.depth == "256" or ctx.depth == "truecolor"
  if not self.rich then ROW_COLORS = BASIC.base else ROW_COLORS = RICH.base end
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  local now = self.time
  for _, a in ipairs(actions) do
    if a == "left" then self.held.left = now + HOLD; self.held.right = -1
    elseif a == "right" then self.held.right = now + HOLD; self.held.left = -1
    elseif a == "fire" or a == "select" then self.fire = true end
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
    g:step(step, { left = self.held.left > now, right = self.held.right > now, fire = self.fire })
    self.fire = false
    if g.broken then
      for _, rc in ipairs(g.broken) do
        local r, c = rc[1], rc[2]
        self:fx(c * BW + BW / 2, TOP + r * BH + BH / 2, 10, 70, 0.7, ROW_COLORS[r + 1], 360, 0)
      end
      g.broken = nil
      self.shake = 0.25
    end
    if not ctx.reduced then
      local b = g.ball
      self.trail[#self.trail + 1] = { b[1], b[2] }
      if #self.trail > 9 then table.remove(self.trail, 1) end
    end
    for _, e in ipairs(g.events) do
      if self.mode == "play" or e == "levelup" then
        if e == "paddle" then ctx.audio:blip(330, 40, "sq", 0.25)
        elseif e == "wall" then ctx.audio:blip(200, 30, "sq", 0.2)
        elseif e == "brick" then ctx.audio:blip(500 + 70 * (8 - min(8, g.tier * 2)), 45, "tri", 0.3)
        elseif e == "shrink" then ctx.audio:cue("bounce")
        elseif e == "lose" then ctx.audio:cue("hit")
        elseif e == "levelup" then ctx.audio:cue("levelup")
        elseif e == "gameover" then ctx.audio:cue("gameover") end
      end
      if e == "lose" then self.flash = 0.4 end
    end
    self.sparks:step(step)
    self.shake = max(0, self.shake - step)
    self.flash = max(0, self.flash - step)
    if g.state == "over" then
      if self.mode == "play" and not self.recorded then record(g.score); self.recorded = true end
      if self.mode == "attract" and g.over_t > 1.0 then self.game = Game.new(floor(now * 1000), true) end
    end
  end
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  if self.rich then s:gradient_v(0, 0, pw, ph, { "#0a1030", "#05060f", "#0a0720" }) end
  -- Whole-pixel brick rows: the scale is snapped so a brick row is an integer number of pixels, and the field is placed so the
  -- top of the bricks falls on a cell edge (4 pixels), which keeps the rows crisp at every terminal size.
  local sc = min(pw / LW, ph / LH)
  local bp = max(3, floor(BH * sc))
  sc = bp / BH
  local ox, oy = floor((pw - LW * sc) / 2), floor((ph - LH * sc) / 2)
  oy = oy - ((oy + floor(TOP * sc)) % 4)
  if self.shake > 0 and not ctx.reduced then
    ox = ox + (math.random() - 0.5) * 2 * self.shake * 6 * sc
    oy = oy + (math.random() - 0.5) * 2 * self.shake * 6 * sc
  end
  local function X(x) return ox + x * sc end
  local function Y(y) return oy + y * sc end
  flush(self, X, Y, sc)
  -- playfield and walls
  s:rect(floor(X(0)), floor(Y(CEIL)), ceil(LW * sc), ceil((LH - CEIL) * sc), self.rich and "#070a1c" or "#000000")
  local wall = max(1, floor(2.5 * sc))
  s:gradient_v(floor(X(0)) - wall, floor(Y(CEIL)) - wall, wall, ceil((LH - CEIL) * sc) + wall, { "#9fb6ff", "#3a4a9a" })
  s:gradient_v(floor(X(LW)), floor(Y(CEIL)) - wall, wall, ceil((LH - CEIL) * sc) + wall, { "#9fb6ff", "#3a4a9a" })
  s:gradient_h(floor(X(0)) - wall, floor(Y(CEIL)) - wall, ceil(LW * sc) + 2 * wall, wall, { "#3a4a9a", "#cfd9ff", "#3a4a9a" })
  -- bricks: a lit top edge, a shaded bottom edge
  local bw, bh = BW * sc, BH * sc
  for r = 0, ROWS - 1 do
    for c = 0, COLS - 1 do
      if g:has_brick(r, c) then
        local x0, y0 = floor(X(c * BW)) + 1, floor(Y(TOP + r * BH)) + 1
        local w, h = max(1, floor(bw) - 1), max(1, floor(bh) - 1)
        if self.rich then s:gradient_v(x0, y0, w, h, { RICH.light[r + 1], RICH.base[r + 1], RICH.dark[r + 1] })
        else s:rect(x0, y0, w, h, BASIC.base[r + 1]); if h > 1 then s:rect(x0, y0 + h - 1, w, 1, BASIC.dark[r + 1]) end end
      end
    end
  end
  -- paddle
  local pwid, px = g.paddle_w * sc, X(g.paddle - g.paddle_w / 2)
  s:round_rect(px, Y(PAD_Y), pwid, PAD_H * sc + 1, 2 * sc, "#cfd9ff")
  s:gradient_v(floor(px) + 1, floor(Y(PAD_Y)), max(1, floor(pwid) - 2), max(1, floor((PAD_H * sc) / 2)), { "#ffffff", "#9fb6ff" })
  -- ball: trail, glow, body
  for i, p in ipairs(self.trail) do
    local k = i / #self.trail
    s:disc(X(p[1]), Y(p[2]), BALL_R * sc * (0.5 + 0.5 * k), { 255, 230, 160, floor(70 * k) })
  end
  if g.state ~= "over" then
    s:radial(X(g.ball[1]), Y(g.ball[2]), BALL_R * sc * 3.4, { 255, 240, 200, 150 }, { 255, 200, 90, 0 })
    s:disc(X(g.ball[1]), Y(g.ball[2]), max(1.1, BALL_R * sc), "#fff6d6")
    s:disc(X(g.ball[1]) - 0.3 * sc, Y(g.ball[2]) - 0.3 * sc, max(0.6, BALL_R * sc * 0.45), "#ffffff")
  end
  self.sparks:draw(s, max(1.5, sc * 1.3))
  if self.flash > 0 then s:fade_to("#ff4040", self.flash * 0.5) end
  -- titles
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 90))
    local tw = gfx.text_width("SHATTER", scl)
    s:text_gradient(floor((pw - tw) / 2), floor(ph * 0.5), "SHATTER", { "#ffffff", "#ff8d82", "#845df9" }, scl, true)
  end
  canvas:surface(s, 0, 1, "quad")
  local top = string.format(" HIGH %05d ", highs[1])
  if self.mode == "play" then
    local g2 = self.game
    sdk.arcade.hud(canvas, "SHATTER", g2.score, g2.balls, g2.wall)
  else
    canvas:put(0, 0, " SHATTER   attract mode" .. string.rep(" ", max(0, canvas.width - 24 - #top)) .. top, { fg = sdk.palette.GRAY })
  end
  if self.mode == "attract" then
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     left/right move     m mute     q quit")
    else sdk.arcade.footer(canvas, "high scores  " .. table.concat((function() local t = {} for i, v in ipairs(highs) do t[i] = string.format("%d", v) end return t end)(), "  ")) end
  else
    sdk.arcade.footer(canvas, "left/right move   space serve   p pause   m mute   q quit")
    if g.state == "serve" then sdk.arcade.banner(canvas, "", "SPACE to serve") end
    if g.state == "over" then
      sdk.arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: attract   q: leave", false)
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Shatter needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
