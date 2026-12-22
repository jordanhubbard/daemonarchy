-- Shatter: a brick-breaking homage. A paddle, a ball, a wall to take apart.
-- Original code and art. Rules in Game (no terminal, seeded), drawing in the scene.
local palette, arcade = sdk.palette, sdk.arcade
local floor, sin, cos, rad, sqrt = math.floor, math.sin, math.cos, math.rad, math.sqrt

local W, H = 40, 20
local BRICK_W, BRICK_ROWS, BRICK_COLS, BRICK_TOP = 4, 5, 10, 2
local PADDLE_W, PADDLE_SPEED = 7.0, 30.0
local ROW_POINTS = { 50, 40, 30, 20, 10 }
local ROW_COLORS = { palette.RED, palette.ORANGE, palette.YELLOW, palette.GREEN, palette.CYAN }

local function has(actions, name)
  for _, a in ipairs(actions) do if a == name then return true end end
  return false
end
local function uniform(a, b) return a + (b - a) * math.random() end

Game = {}
Game.__index = Game
Game.W, Game.H = W, H

function Game.new(seed)
  local g = setmetatable({}, Game)
  if seed then math.randomseed(floor(seed * 1000003) % 2147483647) end
  g.score, g.lives, g.level = 0, 3, 1
  g.state = "play"
  g.paddle = (W - PADDLE_W) / 2
  g.events = {}
  g:new_wall()
  g:serve()
  return g
end

function Game:new_wall()
  self.bricks, self.brick_count = {}, 0
  for r = 0, BRICK_ROWS - 1 do
    for c = 0, BRICK_COLS - 1 do self.bricks[r * BRICK_COLS + c] = true; self.brick_count = self.brick_count + 1 end
  end
end

function Game:has_brick(r, c) return r >= 0 and r < BRICK_ROWS and c >= 0 and c < BRICK_COLS and self.bricks[r * BRICK_COLS + c] == true end

function Game:serve()
  self.ball, self.velocity, self.stuck = { self.paddle + PADDLE_W / 2, H - 3.0 }, { 0.0, 0.0 }, true
end

function Game:speed() return 15.0 + 2.5 * (self.level - 1) end

function Game:launch()
  local angle = rad(uniform(-35, 35))
  local s = self:speed()
  self.velocity, self.stuck = { s * sin(angle) * 1.4, -s * cos(angle) }, false
end

function Game:step(dt, actions)
  self.events = {}
  if self.state ~= "play" then
    if has(actions, "fire") or has(actions, "select") then
      local fresh = Game.new(math.random())
      for k, v in pairs(fresh) do self[k] = v end
    end
    return
  end
  local move = (has(actions, "left") and -1 or 0) + (has(actions, "right") and 1 or 0)
  self.paddle = math.min(W - PADDLE_W, math.max(0.0, self.paddle + move * PADDLE_SPEED * dt))
  if self.stuck then
    self.ball = { self.paddle + PADDLE_W / 2, H - 3.0 }
    if has(actions, "fire") then self:launch() end
    return
  end
  self:move_ball(dt)
end

function Game:move_ball(dt)
  -- Move in small slices so a fast ball cannot pass through a brick or the paddle.
  local speed = sqrt(self.velocity[1] ^ 2 + self.velocity[2] ^ 2)
  local slices = math.max(1, floor(speed * dt / 0.4) + 1)
  for _ = 1, slices do
    self.ball[1] = self.ball[1] + self.velocity[1] * dt / slices
    self.ball[2] = self.ball[2] + self.velocity[2] * dt / slices
    self:walls()
    if not self:hit_brick() then self:hit_paddle() end
    if self.ball[2] >= H - 1 then return self:drop() end
  end
end

function Game:walls()
  local ball, v = self.ball, self.velocity
  if ball[1] < 0 then
    ball[1], v[1] = 0.0, math.abs(v[1])
    self.events[#self.events + 1] = "bounce"
  elseif ball[1] > W - 1 then
    ball[1], v[1] = W - 1.0, -math.abs(v[1])
    self.events[#self.events + 1] = "bounce"
  end
  if ball[2] < 0 then
    ball[2], v[2] = 0.0, math.abs(v[2])
    self.events[#self.events + 1] = "bounce"
  end
end

function Game:hit_brick()
  local row = floor(self.ball[2]) - BRICK_TOP
  local col = floor(self.ball[1] / BRICK_W)
  if self:has_brick(row, col) then
    self.bricks[row * BRICK_COLS + col] = nil
    self.brick_count = self.brick_count - 1
    self.score = self.score + ROW_POINTS[row + 1]
    self.velocity[2] = -self.velocity[2]
    self.events[#self.events + 1] = "hit"
    if self.brick_count == 0 then
      self.level = self.level + 1
      self.score = self.score + 200
      self.events[#self.events + 1] = "levelup"
      self:new_wall()
      self:serve()
    end
    return true
  end
  return false
end

function Game:hit_paddle()
  local ball = self.ball
  if self.velocity[2] > 0 and floor(ball[2]) == H - 2 and self.paddle - 0.5 <= ball[1] and ball[1] <= self.paddle + PADDLE_W + 0.5 then
    local offset = (ball[1] - (self.paddle + PADDLE_W / 2)) / (PADDLE_W / 2)
    local s = self:speed()
    local angle = offset * rad(60)
    self.velocity = { s * sin(angle) * 1.4, -s * cos(angle) }
    ball[2] = H - 2.5
    self.events[#self.events + 1] = "bounce"
    return true
  end
  return false
end

function Game:drop()
  self.lives = self.lives - 1
  self.events[#self.events + 1] = "hit"
  if self.lives <= 0 then
    self.state = "over"
    self.events[#self.events + 1] = "gameover"
  else
    self:serve()
  end
end

-- the scene
local Scene = { title = "Shatter", min_size = { 42, 24 } }
Scene.__index = Scene

function Scene.start(self, ctx)
  self.game = Game.new()
  self.carry = 0.0
end

function Scene.update(self, dt, ctx, actions)
  local step = 1 / 40
  self.carry = self.carry + math.min(dt, step * 5)
  local n = 0
  while self.carry >= step and n < 5 do
    self.carry = self.carry - step
    n = n + 1
    self.game:step(step, actions)
    for _, cue in ipairs(self.game.events) do ctx.audio:cue(cue) end
    local rest = {}
    for _, a in ipairs(actions) do if a ~= "fire" and a ~= "select" then rest[#rest + 1] = a end end
    actions = rest
  end
end

function Scene.draw(self, canvas, ctx)
  local g, glyphs = self.game, ctx.glyphs
  arcade.hud(canvas, "SHATTER", g.score, g.lives, g.level)
  local field = arcade.playfield(canvas, W, H)
  arcade.frame(canvas, field)
  local block = string.rep(glyphs.full, BRICK_W - 1) .. " "
  for r = 0, BRICK_ROWS - 1 do
    for c = 0, BRICK_COLS - 1 do
      if g:has_brick(r, c) then canvas:put(field.x + c * BRICK_W, field.y + BRICK_TOP + r, block, { fg = ROW_COLORS[r + 1] }) end
    end
  end
  canvas:put(field.x + floor(g.paddle), field.y + H - 1, string.rep(glyphs.cap, floor(PADDLE_W)), { fg = palette.WHITE, bold = true })
  canvas:put(field.x + floor(g.ball[1]), field.y + floor(g.ball[2]), glyphs.unicode and "●" or "o", { fg = palette.YELLOW, bold = true })
  if g.stuck and g.state == "play" then arcade.banner(canvas, "", "Space to serve") end
  if g.state == "over" then arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: play again   q: leave", false) end
  arcade.footer(canvas, "left/right move   space serve   p pause   m mute   q quit")
end

function Scene.plain_lines(self, ctx) return { "Shatter needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
