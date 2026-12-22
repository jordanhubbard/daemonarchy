-- Rockdrift: an asteroid-field homage. A drifting ship, rocks that split, a screen that wraps.
-- Original code and art. World units are square: a unit is two terminal columns wide and one row tall, so rotation looks right.
-- Rules in Game (no terminal, seeded), drawing in the scene.
local palette, arcade = sdk.palette, sdk.arcade
local floor, sin, cos, pi, sqrt = math.floor, math.sin, math.cos, math.pi, math.sqrt

local WU, HU = 28.0, 20.0
local TURN, THRUST, DRAG = 3.4, 20.0, 0.35
local BULLET_SPEED, BULLET_LIFE, MAX_BULLETS = 24.0, 1.1, 4
local RADII = { [3] = 2.6, [2] = 1.6, [1] = 0.8 }
local POINTS = { [3] = 20, [2] = 50, [1] = 100 }
local ARROWS = { "^", "/", ">", "\\", "v", "/", "<", "\\" }
local ARROWS_UNICODE = { "▲", "◥", "►", "◢", "▼", "◣", "◄", "◤" }

local function has(actions, name)
  for _, a in ipairs(actions) do if a == name then return true end end
  return false
end
local function uniform(a, b) return a + (b - a) * math.random() end
local function wrap(v, size) return v % size end
local function hypot(x, y) return sqrt(x * x + y * y) end

Game = {}
Game.__index = Game
Game.WU, Game.HU = WU, HU

function Game.new(seed)
  local g = setmetatable({}, Game)
  if seed then math.randomseed(floor(seed * 1000003) % 2147483647) end
  g.score, g.lives, g.level = 0, 3, 1
  g.state = "play"
  g.events = {}
  g:spawn_ship()
  g:new_field()
  return g
end

function Game:spawn_ship()
  self.ship = { x = WU / 2, y = HU / 2, vx = 0.0, vy = 0.0, angle = -pi / 2 }
  self.bullets = {}
  self.safe = 2.0
end

function Game:new_field()
  self.rocks = {}
  for _ = 1, 3 + self.level do
    local x, y
    repeat
      x, y = uniform(0, WU), uniform(0, HU)
    until hypot(x - WU / 2, y - HU / 2) > 6
    local speed, heading = uniform(1.5, 3.5 + 0.4 * self.level), uniform(0, 2 * pi)
    self.rocks[#self.rocks + 1] = { x = x, y = y, vx = speed * cos(heading), vy = speed * sin(heading) * 0.7, size = 3 }
  end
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
  self.safe = math.max(0.0, self.safe - dt)
  local ship = self.ship
  ship.angle = ship.angle + TURN * dt * ((has(actions, "right") and 1 or 0) - (has(actions, "left") and 1 or 0))
  if has(actions, "up") then
    ship.vx = ship.vx + cos(ship.angle) * THRUST * dt
    ship.vy = ship.vy + sin(ship.angle) * THRUST * dt * 0.7
  end
  local damp = math.max(0.0, 1.0 - DRAG * dt)
  ship.vx, ship.vy = ship.vx * damp, ship.vy * damp
  ship.x, ship.y = wrap(ship.x + ship.vx * dt, WU), wrap(ship.y + ship.vy * dt, HU)
  if has(actions, "fire") and #self.bullets < MAX_BULLETS then
    self.bullets[#self.bullets + 1] = { x = ship.x, y = ship.y, life = BULLET_LIFE,
      vx = cos(ship.angle) * BULLET_SPEED + ship.vx, vy = sin(ship.angle) * BULLET_SPEED * 0.7 + ship.vy }
    self.events[#self.events + 1] = "laser"
  end
  for _, rock in ipairs(self.rocks) do
    rock.x, rock.y = wrap(rock.x + rock.vx * dt, WU), wrap(rock.y + rock.vy * dt, HU)
  end
  local alive = {}
  for _, b in ipairs(self.bullets) do
    b.x, b.y, b.life = wrap(b.x + b.vx * dt, WU), wrap(b.y + b.vy * dt, HU), b.life - dt
    if b.life > 0 then
      local rock = self:rock_at(b.x, b.y, 0.3)
      if rock then self:split(rock) else alive[#alive + 1] = b end
    end
  end
  self.bullets = alive
  if self.safe == 0 and self:rock_at(ship.x, ship.y, 0.5) then self:crash() end
  if #self.rocks == 0 and self.state == "play" then
    self.level = self.level + 1
    self.score = self.score + 150
    self.events[#self.events + 1] = "levelup"
    self:new_field()
  end
end

function Game:distance(ax, ay, bx, by)
  local dx, dy = math.abs(ax - bx), math.abs(ay - by)
  return hypot(math.min(dx, WU - dx), math.min(dy, HU - dy))
end

function Game:rock_at(x, y, margin)
  for _, rock in ipairs(self.rocks) do
    if self:distance(x, y, rock.x, rock.y) <= RADII[rock.size] + margin then return rock end
  end
  return nil
end

function Game:split(rock)
  for i, r in ipairs(self.rocks) do if r == rock then table.remove(self.rocks, i) break end end
  self.score = self.score + POINTS[rock.size]
  self.events[#self.events + 1] = "explode"
  if rock.size > 1 then
    for _, sign in ipairs({ -1, 1 }) do
      local heading = math.atan(rock.vy, rock.vx) + sign * uniform(0.5, 1.2)
      local speed = hypot(rock.vx, rock.vy) * 1.35 + 0.5
      self.rocks[#self.rocks + 1] = { x = rock.x, y = rock.y, vx = speed * cos(heading), vy = speed * sin(heading) * 0.7, size = rock.size - 1 }
    end
  end
end

function Game:crash()
  self.lives = self.lives - 1
  self.events[#self.events + 1] = "hit"
  if self.lives <= 0 then
    self.state = "over"
    self.events[#self.events + 1] = "gameover"
  else
    self:spawn_ship()
  end
end

-- the scene
local Scene = { title = "Rockdrift", min_size = { 58, 24 } }
Scene.__index = Scene

function Scene.start(self, ctx)
  self.game = Game.new()
  self.carry = 0.0
end

function Scene.update(self, dt, ctx, actions)
  local step = 1 / 30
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

local function plot(canvas, field, x, y, char, style)
  local col, row = floor(x * 2), floor(y)
  if col >= 0 and col < field.w and row >= 0 and row < field.h then canvas:put(field.x + col, field.y + row, char, style) end
end

function Scene.draw(self, canvas, ctx)
  local g = self.game
  arcade.hud(canvas, "ROCKDRIFT", g.score, g.lives, g.level)
  local field = arcade.playfield(canvas, floor(WU * 2), floor(HU))
  arcade.frame(canvas, field)
  local rock_style = { fg = palette.GRAY, bold = true }
  for _, rock in ipairs(g.rocks) do
    local radius = RADII[rock.size]
    local count = math.max(8, floor(radius * 8))
    for step = 0, count - 1 do
      local a = 2 * pi * step / count
      plot(canvas, field, wrap(rock.x + radius * cos(a), WU), wrap(rock.y + radius * sin(a) * 0.7, HU), rock.size > 1 and "o" or "*", rock_style)
    end
  end
  for _, b in ipairs(g.bullets) do plot(canvas, field, b.x, b.y, ctx.glyphs.unicode and "·" or ".", { fg = palette.YELLOW, bold = true }) end
  local blink = g.safe > 0 and floor(g.safe * 8) % 2 == 0 and not ctx.reduced
  if not blink and g.state == "play" then
    local octant = floor(((g.ship.angle + pi / 2) / (pi / 4)) + 0.5) % 8
    local glyph = (ctx.glyphs.unicode and ARROWS_UNICODE or ARROWS)[octant + 1]
    plot(canvas, field, g.ship.x, g.ship.y, glyph, { fg = palette.GREEN, bold = true })
  end
  if g.state == "over" then arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: play again   q: leave", false) end
  arcade.footer(canvas, "left/right turn   up thrust   space fire   p pause   m mute   q quit")
end

function Scene.plain_lines(self, ctx) return { "Rockdrift needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
