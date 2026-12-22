-- Wyrm: a growing-serpent homage. Eat, grow, do not meet yourself.
-- Original code and art. Rules in Game (no terminal, seeded), drawing in the scene. Each grid cell is drawn two columns wide
-- so cells look square.
local palette, arcade = sdk.palette, sdk.arcade
local floor = math.floor

local W, H = 24, 16
local OPPOSITE = { up = "down", down = "up", left = "right", right = "left" }
local VECTOR = { up = { 0, -1 }, down = { 0, 1 }, left = { -1, 0 }, right = { 1, 0 } }

local function has(actions, name)
  for _, a in ipairs(actions) do if a == name then return true end end
  return false
end

Game = {}
Game.__index = Game
Game.W, Game.H = W, H

function Game.new(seed)
  local g = setmetatable({}, Game)
  if seed then math.randomseed(floor(seed * 1000003) % 2147483647) end
  g.snake = { { W // 2, H // 2 }, { W // 2 - 1, H // 2 }, { W // 2 - 2, H // 2 } }  -- head first
  g.heading, g.queued = "right", nil
  g.score, g.level, g.state = 0, 1, "play"
  g.clock, g.events = 0.0, {}
  g.food = g:place_food()
  return g
end

function Game:interval() return math.max(0.05, 0.16 - 0.008 * (#self.snake - 3)) end

function Game:occupied(x, y)
  for _, s in ipairs(self.snake) do if s[1] == x and s[2] == y then return true end end
  return false
end

function Game:place_food()
  local free = {}
  for x = 0, W - 1 do
    for y = 0, H - 1 do
      if not self:occupied(x, y) then free[#free + 1] = { x, y } end
    end
  end
  if #free == 0 then return nil end
  return free[math.random(#free)]
end

function Game:turn(action)
  if VECTOR[action] and action ~= OPPOSITE[self.heading] then self.queued = action end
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
  for _, action in ipairs(actions) do self:turn(action) end
  self.clock = self.clock + dt
  while self.clock >= self:interval() and self.state == "play" do
    self.clock = self.clock - self:interval()
    self:advance()
  end
end

function Game:advance()
  if self.queued and self.queued ~= OPPOSITE[self.heading] then self.heading = self.queued end
  self.queued = nil
  local v = VECTOR[self.heading]
  local head = { self.snake[1][1] + v[1], self.snake[1][2] + v[2] }
  local growing = self.food ~= nil and head[1] == self.food[1] and head[2] == self.food[2]
  local hit = false
  local limit = growing and #self.snake or #self.snake - 1
  for i = 1, limit do
    if self.snake[i][1] == head[1] and self.snake[i][2] == head[2] then hit = true end
  end
  if head[1] < 0 or head[1] >= W or head[2] < 0 or head[2] >= H or hit then
    self.state = "over"
    self.events[#self.events + 1] = "gameover"
    return
  end
  table.insert(self.snake, 1, head)
  if growing then
    self.score = self.score + 10 * self.level
    self.level = 1 + (#self.snake - 3) // 6
    self.food = self:place_food()
    self.events[#self.events + 1] = "pickup"
    if self.food == nil then
      self.state = "over"  -- the whole grid is filled: the best possible game
      self.events[#self.events + 1] = "win"
    end
  else
    table.remove(self.snake)
  end
end

-- the scene
local Scene = { title = "Wyrm", min_size = { 50, 20 } }
Scene.__index = Scene

function Scene.start(self, ctx) self.game = Game.new() end

function Scene.update(self, dt, ctx, actions)
  self.game:step(dt, actions)
  for _, cue in ipairs(self.game.events) do ctx.audio:cue(cue) end
end

function Scene.draw(self, canvas, ctx)
  local g, glyphs = self.game, ctx.glyphs
  arcade.hud(canvas, "WYRM", g.score, nil, g.level)
  local field = arcade.playfield(canvas, W * 2, H)
  arcade.frame(canvas, field)
  for index, s in ipairs(g.snake) do
    local body = index > 1 and (glyphs.full .. glyphs.full) or (glyphs.unicode and "◉ " or "@@")
    local color = index > 1 and palette.GREEN or palette.YELLOW
    canvas:put(field.x + s[1] * 2, field.y + s[2], body, { fg = color, bold = true })
  end
  if g.food then canvas:put(field.x + g.food[1] * 2, field.y + g.food[2], glyphs.unicode and "◆ " or "<>", { fg = palette.RED, bold = true }) end
  if g.state == "over" then arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: play again   q: leave", false) end
  arcade.footer(canvas, "arrows or WASD steer   p pause   m mute   q quit")
end

function Scene.plain_lines(self, ctx) return { "Wyrm needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
