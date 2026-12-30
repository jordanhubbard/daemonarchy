-- Volley: a bat-and-ball homage to the 1972 table-tennis original. Original code and art.
-- Rules after the classic: two bats and a ball; the ball leaves a bat at an angle set by where it hit; every return makes the
-- rally faster; a missed ball scores for the other side; the first to eleven wins; the left bat is the machine, whose reach
-- is limited so it can be beaten; the serve alternates. The rules live in Game (no terminal, seeded).
local gfx = sdk.gfx
local floor, abs, min, max, sin, cos, rad, sqrt = math.floor, math.abs, math.min, math.max, math.sin, math.cos, math.rad, math.sqrt

local LW, LH = 224, 140
local BAT_W, BAT_H, BAT_X, BAT_SPEED = 4, 26, 10, 120
local BALL = 3
local START, STEP, TOP = 95, 7, 260   -- ball speed: the first serve, the gain per return, the limit
local WIN = 11

Game = {}
Game.__index = Game
Game.LW, Game.LH, Game.BAT_H, Game.BAT_X, Game.WIN = LW, LH, BAT_H, BAT_X, WIN

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.left, g.right = LH / 2, LH / 2      -- bat centres
  g.sl, g.sr = 0, 0
  g.attract, g.state, g.t, g.over_t = attract or false, "play", 0.0, 0.0
  g.server = 1
  g.events = {}
  g.ai_target, g.ai_clock = LH / 2, 0.0
  g:serve()
  return g
end

function Game:serve()
  self.ball = { LW / 2, LH / 2 }
  local a = rad(math.random(-30, 30))
  local dir = self.server
  self.speed = START
  self.vel = { dir * START * cos(a), START * sin(a) }
  self.pause = 0.9
  self.returns = 0
end

function Game:point(side)
  if side == 1 then self.sr = self.sr + 1 else self.sl = self.sl + 1 end
  self.events[#self.events + 1] = "hit"
  self.server = -self.server
  if self.sl >= WIN or self.sr >= WIN then
    self.state = "over"
    self.over_t = 0.0
    self.events[#self.events + 1] = self.sr >= WIN and "win" or "gameover"
  else
    self:serve()
  end
end

function Game:bounce_off(bat_y, dir)
  local off = max(-1, min(1, (self.ball[2] - bat_y) / (BAT_H / 2)))
  local a = rad(off * 55)
  self.returns = self.returns + 1
  self.speed = min(TOP, START + STEP * self.returns)
  self.vel = { dir * self.speed * cos(a), self.speed * sin(a) }
  self.events[#self.events + 1] = "blip"
end

-- input: { up, down } for the right bat. The left bat is the machine.
function Game:step(dt, input)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then input = self:right_autopilot() end
  local dir = (input.down and 1 or 0) - (input.up and 1 or 0)
  self.right = max(BAT_H / 2, min(LH - BAT_H / 2, self.right + dir * BAT_SPEED * dt))
  self:machine(dt)
  if self.pause > 0 then self.pause = self.pause - dt; return end
  local b, v = self.ball, self.vel
  local n = max(1, math.ceil(self.speed * dt / 1.5))
  local h = dt / n
  for _ = 1, n do
    v = self.vel   -- a bounce replaces the velocity table
    b[1], b[2] = b[1] + v[1] * h, b[2] + v[2] * h
    if b[2] < BALL then b[2] = BALL; v[2] = abs(v[2]); self.events[#self.events + 1] = "bounce" end
    if b[2] > LH - BALL then b[2] = LH - BALL; v[2] = -abs(v[2]); self.events[#self.events + 1] = "bounce" end
    if v[1] < 0 and b[1] - BALL <= BAT_X + BAT_W and b[1] > BAT_X - 2 and abs(b[2] - self.left) <= BAT_H / 2 + BALL then
      b[1] = BAT_X + BAT_W + BALL; self:bounce_off(self.left, 1)
    elseif v[1] > 0 and b[1] + BALL >= LW - BAT_X - BAT_W and b[1] < LW - BAT_X + 2 and abs(b[2] - self.right) <= BAT_H / 2 + BALL then
      b[1] = LW - BAT_X - BAT_W - BALL; self:bounce_off(self.right, -1)
    end
    if b[1] < -BALL then self:point(1); return end
    if b[1] > LW + BALL then self:point(-1); return end
  end
end

-- The machine watches the ball, reacts after a moment and misjudges a little, so a hard enough return beats it.
function Game:machine(dt)
  self.ai_clock = self.ai_clock - dt
  if self.ai_clock <= 0 then
    self.ai_clock = 0.12
    if self.vel[1] < 0 then
      local t = (self.ball[1] - BAT_X) / max(1, abs(self.vel[1]))
      local y = self.ball[2] + self.vel[2] * t
      y = abs(((y % (2 * LH)) + 2 * LH) % (2 * LH)); if y > LH then y = 2 * LH - y end
      local e = 6 + 0.16 * (self.speed - START)   -- the faster the rally, the worse it judges
      self.ai_target = y + (math.random() * 2 - 1) * e
    else
      self.ai_target = LH / 2 + (self.ai_target - LH / 2) * 0.9
    end
  end
  local d = self.ai_target - self.left
  local sp = BAT_SPEED * 0.82
  self.left = max(BAT_H / 2, min(LH - BAT_H / 2, self.left + max(-sp * dt, min(sp * dt, d))))
end

function Game:right_autopilot()
  local input = {}
  local y = self.ball[2]
  self.right_err = self.right_err or 0
  if self.vel[1] > 0 then
    local t = (LW - BAT_X - self.ball[1]) / max(1, self.vel[1])
    y = self.ball[2] + self.vel[2] * t
    y = abs(((y % (2 * LH)) + 2 * LH) % (2 * LH)); if y > LH then y = 2 * LH - y end
    if (self.right_t or 0) ~= self.returns then
      self.right_t = self.returns
      local e = 4 + 0.14 * (self.speed - START)
      self.right_err = (math.random() * 2 - 1) * e
    end
    y = y + self.right_err
  else y = LH / 2 end
  if y < self.right - 4 then input.up = true elseif y > self.right + 4 then input.down = true end
  return input
end

-- ---------------------------------------------------------------- the scene

local DIGITS = {
  ["0"] = { "xxx", "x.x", "x.x", "x.x", "xxx" }, ["1"] = { ".x.", "xx.", ".x.", ".x.", "xxx" }, ["2"] = { "xxx", "..x", "xxx", "x..", "xxx" },
  ["3"] = { "xxx", "..x", "xxx", "..x", "xxx" }, ["4"] = { "x.x", "x.x", "xxx", "..x", "..x" }, ["5"] = { "xxx", "x..", "xxx", "..x", "xxx" },
  ["6"] = { "xxx", "x..", "xxx", "x.x", "xxx" }, ["7"] = { "xxx", "..x", "..x", "..x", "..x" }, ["8"] = { "xxx", "x.x", "xxx", "x.x", "xxx" },
  ["9"] = { "xxx", "x.x", "xxx", "..x", "xxx" },
}
local highs = { 0, 0, 0, 0, 0 }   -- best margins of victory
local HOLD = 0.22
local Scene = { title = "Volley", min_size = { 60, 24 } }
Scene.__index = Scene

function Scene.start(self, ctx)
  self.rich = ctx.depth == "256" or ctx.depth == "truecolor"
  self.game = Game.new(1, true)
  self.mode, self.time, self.carry, self.recorded = "attract", 0.0, 0.0, false
  self.held = { up = -1, down = -1 }
  self.trail = {}
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  local now = self.time
  for _, a in ipairs(actions) do
    if a == "up" then self.held.up = now + HOLD; self.held.down = -1
    elseif a == "down" then self.held.down = now + HOLD; self.held.up = -1
    elseif a == "fire" or a == "select" then
      if self.mode == "attract" then
        self.game = Game.new(floor(now * 1000), false)
        self.mode, self.recorded = "play", false
        ctx.audio:cue("select")
      elseif self.game.state == "over" and self.game.over_t > 0.8 then
        self.mode = "attract"
        self.game = Game.new(floor(now * 1000), true)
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
    g:step(step, { up = self.held.up > now, down = self.held.down > now })
    if not ctx.reduced then
      self.trail[#self.trail + 1] = { g.ball[1], g.ball[2] }
      if #self.trail > 8 then table.remove(self.trail, 1) end
    end
    if self.mode == "play" then
      for _, e in ipairs(g.events) do
        if e == "blip" then ctx.audio:blip(g.speed > 150 and 520 or 440, 40, "sq", 0.22)
        elseif e == "bounce" then ctx.audio:blip(250, 30, "sq", 0.2)
        elseif e == "hit" then ctx.audio:cue("hit")
        elseif e == "win" then ctx.audio:cue("win")
        elseif e == "gameover" then ctx.audio:cue("gameover") end
      end
    end
    if g.state == "over" then
      if self.mode == "play" and not self.recorded then
        highs[#highs + 1] = max(0, g.sr - g.sl)
        table.sort(highs, function(a, b) return a > b end)
        while #highs > 5 do highs[#highs] = nil end
        self.recorded = true
      end
      if self.mode == "attract" and g.over_t > 1.5 then self.game = Game.new(floor(self.time * 1000), true) end
    end
  end
end

local function digits(s, text, x, y, px, col)
  for i = 1, #text do
    local rows = DIGITS[text:sub(i, i)]
    for r = 1, 5 do
      for c = 1, 3 do
        if rows[r]:sub(c, c) == "x" then s:rect(x + ((i - 1) * 4 + c - 1) * px, y + (r - 1) * px, px, px, col) end
      end
    end
  end
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  local cols, rows = canvas.width, canvas.height - 2
  local pw, ph = cols * 2, rows * 4
  local s = gfx.new(pw, ph, "#000000")
  local sc = min(pw / LW, ph / LH)
  local ox, oy = floor((pw - LW * sc) / 2), floor((ph - LH * sc) / 2)
  oy = oy - (oy % 4)
  local function X(x) return ox + x * sc end
  local function Y(y) return oy + y * sc end
  if self.rich then
    s:rect(ox, oy, floor(LW * sc), floor(LH * sc), "#04120c")
    s:gradient_v(ox, oy, floor(LW * sc), floor(LH * sc), { "#0a2a1c", "#04120c", "#0a2a1c" })
  end
  s:frame(ox - 1, oy - 1, floor(LW * sc) + 2, floor(LH * sc) + 2, self.rich and "#9fe8c0" or "#ffffff", 1)
  for y = 0, LH - 1, 8 do s:rect(floor(X(LW / 2)) - 1, floor(Y(y)), max(1, floor(sc * 1.4)), max(1, floor(4 * sc)), self.rich and "#6fb894" or "#808080") end
  local px = max(1, floor(sc * 2.2))
  digits(s, tostring(g.sl), floor(X(LW / 2 - 40)) - (#tostring(g.sl) - 1) * 2 * px, floor(Y(8)), px, self.rich and "#cfeedd" or "#ffffff")
  digits(s, tostring(g.sr), floor(X(LW / 2 + 22)), floor(Y(8)), px, self.rich and "#cfeedd" or "#ffffff")
  local bw = max(2, floor(BAT_W * sc + 0.5))
  local bh = floor(BAT_H * sc + 0.5)
  local batcol = self.rich and "#eafff4" or "#ffffff"
  s:rect(floor(X(BAT_X)), floor(Y(g.left - BAT_H / 2)), bw, bh, batcol)
  s:rect(floor(X(LW - BAT_X - BAT_W)), floor(Y(g.right - BAT_H / 2)), bw, bh, batcol)
  for i, p in ipairs(self.trail) do
    local k = i / #self.trail
    s:rect(floor(X(p[1] - BALL)), floor(Y(p[2] - BALL)), max(2, floor(2 * BALL * sc)), max(2, floor(2 * BALL * sc)), { 255, 255, 255, floor(60 * k) })
  end
  local bs = max(2, floor(2 * BALL * sc + 0.5))
  if g.state ~= "over" then s:rect(floor(X(g.ball[1])) - bs // 2, floor(Y(g.ball[2])) - bs // 2, bs, bs, "#ffffff") end
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 110))
    s:text_gradient(floor((pw - gfx.text_width("VOLLEY", scl)) / 2), floor(ph * 0.55), "VOLLEY", { "#ffffff", "#9fe8c0", "#38a878" }, scl, true)
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "VOLLEY", g.sr, -1, g.sl)
    if g.state == "over" then
      sdk.arcade.banner(canvas, g.sr >= WIN and "YOU WIN" or "GAME OVER", g.sl .. " - " .. g.sr .. "   Space: attract   q: leave", g.sr >= WIN)
    end
    sdk.arcade.footer(canvas, "up/down move   first to " .. WIN .. "   p pause   m mute   q quit")
  else
    local top = string.format(" BEST MARGIN %d ", highs[1])
    canvas:put(0, 0, " VOLLEY   attract mode" .. string.rep(" ", max(0, canvas.width - 23 - #top)) .. top, { fg = sdk.palette.GRAY })
    sdk.arcade.footer(canvas, "SPACE to play     up/down move     m mute     q quit")
  end
end

function Scene.plain_lines(self, ctx) return { "Volley needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
