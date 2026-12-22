-- Hordeshot: a fixed-shooter homage. A cannon, a descending horde, one shot at a time.
-- Original code and art. The rules live in Game, which has no terminal in it and a seeded random generator, so it can be
-- tested; the scene only draws it.
local palette, arcade = sdk.palette, sdk.arcade
local floor = math.floor

local W, H = 48, 20
local ROWS, COLS = 4, 8
local ALIEN_W, GAP_X, GAP_Y = 3, 2, 2
local SPRITES = { "<o>", "{#}", "/M\\", "|W|" }
local UNICODE_SPRITES = { "◖●◗", "▐█▌", "▟▲▙", "▐▼▌" }
local POINTS = { 30, 20, 20, 10 }
local SHIP, SHIP_ASCII = " ▲ ", "/^\\"
local PLAYER_SPEED, BULLET_SPEED, BOMB_SPEED = 26.0, 30.0, 11.0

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
  g.score, g.lives, g.level = 0, 3, 1
  g.state = "play"
  g:reset_wave()
  g.ship_x = (W - 3) / 2.0
  g.invulnerable = 0.0
  g.events = {}
  return g
end

function Game:reset_wave()
  self.aliens = {}
  self.count = 0
  for r = 0, ROWS - 1 do
    for c = 0, COLS - 1 do self.aliens[r * COLS + c] = true; self.count = self.count + 1 end
  end
  self.left, self.top, self.direction = 2.0, 1.0, 1
  self.step_clock = 0.0
  self.bullet = nil
  self.bombs = {}
  self.bomb_clock = 1.0
end

function Game:alien_x(c) return self.left + c * (ALIEN_W + GAP_X) end
function Game:alien_y(r) return self.top + r * GAP_Y end

function Game:step_interval()
  local base = 0.55 - 0.04 * (self.level - 1)
  return math.max(0.06, base * (self.count / (ROWS * COLS)) ^ 0.7 + 0.04)
end

function Game:each_alien()
  local list = {}
  for key in pairs(self.aliens) do list[#list + 1] = { floor(key / COLS), key % COLS } end
  table.sort(list, function(a, b) if a[1] ~= b[1] then return a[1] < b[1] end return a[2] < b[2] end)
  return list
end

function Game:bottom_alien()
  local best = 0
  for _, a in ipairs(self:each_alien()) do best = math.max(best, self:alien_y(a[1])) end
  return best
end

function Game:remove_alien(r, c)
  if self.aliens[r * COLS + c] then self.aliens[r * COLS + c] = nil; self.count = self.count - 1 end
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
  self.invulnerable = math.max(0.0, self.invulnerable - dt)
  local move = (has(actions, "left") and -1 or 0) + (has(actions, "right") and 1 or 0)
  self.ship_x = math.min(W - 3.0, math.max(0.0, self.ship_x + move * PLAYER_SPEED * dt))
  if has(actions, "fire") and not self.bullet then
    self.bullet = { self.ship_x + 1, H - 3.0 }
    self.events[#self.events + 1] = "laser"
  end
  self:move_horde(dt)
  self:move_shots(dt)
  self:drop_bombs(dt)
  if self.count == 0 then
    self.level = self.level + 1
    self.score = self.score + 100
    self.events[#self.events + 1] = "levelup"
    self:reset_wave()
  elseif self:bottom_alien() >= H - 3 then
    self:lose_game()
  end
end

function Game:move_horde(dt)
  self.step_clock = self.step_clock + dt
  while self.step_clock >= self:step_interval() and self.count > 0 do
    self.step_clock = self.step_clock - self:step_interval()
    local lo_c, hi_c = COLS, -1
    for _, a in ipairs(self:each_alien()) do lo_c = math.min(lo_c, a[2]); hi_c = math.max(hi_c, a[2]) end
    local lo, hi = self:alien_x(lo_c), self:alien_x(hi_c) + ALIEN_W
    if (self.direction > 0 and hi + 1 >= W) or (self.direction < 0 and lo - 1 <= 0) then
      self.direction = -self.direction
      self.top = self.top + 1
      self.events[#self.events + 1] = "blip"
    else
      self.left = self.left + self.direction
    end
  end
end

function Game:move_shots(dt)
  if self.bullet then
    self.bullet[2] = self.bullet[2] - BULLET_SPEED * dt
    local hr, hc = self:hit_alien(self.bullet[1], self.bullet[2])
    if hr then
      self:remove_alien(hr, hc)
      self.score = self.score + POINTS[hr + 1]
      self.bullet = nil
      self.events[#self.events + 1] = "explode"
    elseif self.bullet[2] < 0 then
      self.bullet = nil
    end
  end
  local kept = {}
  for _, bomb in ipairs(self.bombs) do
    bomb[2] = bomb[2] + BOMB_SPEED * dt
    if bomb[2] >= H - 1 then
      -- off the bottom
    elseif bomb[2] >= H - 2 and self.ship_x - 0.5 <= bomb[1] and bomb[1] <= self.ship_x + 3.5 and self.invulnerable == 0 then
      self:lose_life()
    else
      kept[#kept + 1] = bomb
    end
  end
  self.bombs = kept
end

function Game:hit_alien(x, y)
  for _, a in ipairs(self:each_alien()) do
    local ax, ay = self:alien_x(a[2]), self:alien_y(a[1])
    if ax <= x and x < ax + ALIEN_W and ay <= y and y < ay + 1 then return a[1], a[2] end
  end
  return nil
end

function Game:drop_bombs(dt)
  self.bomb_clock = self.bomb_clock - dt
  if self.bomb_clock > 0 or self.count == 0 or #self.bombs >= 2 + self.level then return end
  self.bomb_clock = math.max(0.35, 1.1 - 0.1 * self.level) * (0.6 + 0.8 * math.random())
  local columns, seen = {}, {}
  for _, a in ipairs(self:each_alien()) do
    if not seen[a[2]] then seen[a[2]] = true; columns[#columns + 1] = a[2] end
  end
  table.sort(columns)
  local column = columns[math.random(#columns)]
  local row = -1
  for _, a in ipairs(self:each_alien()) do if a[2] == column then row = math.max(row, a[1]) end end
  self.bombs[#self.bombs + 1] = { self:alien_x(column) + 1, self:alien_y(row) + 1.0 }
end

function Game:lose_life()
  self.lives = self.lives - 1
  self.invulnerable = 1.5
  self.events[#self.events + 1] = "hit"
  if self.lives <= 0 then self:lose_game() end
end

function Game:lose_game()
  self.state = "over"
  self.events[#self.events + 1] = "gameover"
end

-- the scene
local Scene = { title = "Hordeshot", min_size = { 50, 24 } }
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

function Scene.draw(self, canvas, ctx)
  local g, glyphs = self.game, ctx.glyphs
  arcade.hud(canvas, "HORDESHOT", g.score, g.lives, g.level)
  local field = arcade.playfield(canvas, W, H)
  arcade.frame(canvas, field)
  local sprites = glyphs.unicode and UNICODE_SPRITES or SPRITES
  local colors = { palette.MAGENTA, palette.RED, palette.ORANGE, palette.YELLOW }
  for _, a in ipairs(g:each_alien()) do
    canvas:put(field.x + floor(g:alien_x(a[2])), field.y + floor(g:alien_y(a[1])), sprites[a[1] + 1], { fg = colors[a[1] + 1], bold = true })
  end
  for _, b in ipairs(g.bombs) do canvas:put(field.x + floor(b[1]), field.y + floor(b[2]), ":", { fg = palette.RED, bold = true }) end
  if g.bullet then canvas:put(field.x + floor(g.bullet[1]), field.y + floor(g.bullet[2]), "|", { fg = palette.WHITE, bold = true }) end
  local blink = g.invulnerable > 0 and floor(g.invulnerable * 8) % 2 == 0 and not ctx.reduced
  if not blink then
    canvas:put(field.x + floor(g.ship_x), field.y + H - 2, glyphs.unicode and SHIP or SHIP_ASCII, { fg = palette.GREEN, bold = true })
  end
  if g.state == "over" then arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: play again   q: leave", false) end
  arcade.footer(canvas, "left/right move   space fire   p pause   m mute   q quit")
end

function Scene.plain_lines(self, ctx) return { "Hordeshot needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
