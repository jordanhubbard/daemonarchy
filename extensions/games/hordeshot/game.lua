-- Hordeshot: a fixed-shooter homage to the 1978 arcade original. Original code and art.
-- Rules after the classic: an 11 x 5 formation that steps sideways in unison and drops a row at each edge, stepping faster as
-- it thins (a sweep takes one tick per invader left); one cannon shot at a time; at most three bombs falling; four shields
-- that erode pixel by pixel; a saucer that crosses the top, worth 50 to 300 by the cannon's shot count; 30, 20, 20, 10, 10 points
-- by row; an extra cannon at 1500; each wave starts lower; the game ends when the horde reaches the cannon or the cannons run out.
-- The rules live in Game (no terminal, seeded); the scene draws them with the SDK pixel layer (sdk.gfx).
local gfx = sdk.gfx
local floor, ceil, abs, min, max, sin, cos = math.floor, math.ceil, math.abs, math.min, math.max, math.sin, math.cos

local LW, LH = 224, 176
local COLS, ROWS = 11, 5
local PITCH_X, PITCH_Y, ALIEN_W, ALIEN_H = 16, 13, 11, 8
local SHIP_Y, SHIP_W, SHIP_H, SHIP_SPEED = LH - 14, 13, 7, 62
local BULLET_SPEED, BOMB_SPEED = 230, 85
local SHIELD_Y, SHIELD_W, SHIELD_H = LH - 44, 22, 16
local UFO_Y, UFO_W = 20, 16
local ROW_KIND = { 1, 2, 2, 3, 3 }
local POINTS = { [1] = 30, [2] = 20, [3] = 10 }
local UFO_TABLE = { 100, 50, 50, 100, 150, 100, 100, 50, 300, 100, 100, 100, 50, 150, 100 }
local EXTRA_LIFE = 1500

Game = {}
Game.__index = Game
Game.LW, Game.LH, Game.COLS, Game.ROWS = LW, LH, COLS, ROWS
Game.PITCH_X, Game.PITCH_Y, Game.ALIEN_W, Game.ALIEN_H = PITCH_X, PITCH_Y, ALIEN_W, ALIEN_H
Game.SHIP_Y, Game.SHIELD_Y, Game.SHIELD_W, Game.SHIELD_H, Game.UFO_Y = SHIP_Y, SHIELD_Y, SHIELD_W, SHIELD_H, UFO_Y
Game.POINTS, Game.UFO_TABLE = POINTS, UFO_TABLE

-- A shield: a block with an arch cut from the bottom, as a table of pixels.
local function new_shield()
  local px = {}
  for y = 0, SHIELD_H - 1 do
    px[y] = {}
    for x = 0, SHIELD_W - 1 do
      local solid = true
      if y < 3 and (x < 3 - y or x >= SHIELD_W - 3 + y) then solid = false end   -- cut corners at the top
      if y >= SHIELD_H - 6 and x >= 6 and x < SHIELD_W - 6 then solid = false end -- the arch
      if y == SHIELD_H - 7 and x >= 8 and x < SHIELD_W - 8 then solid = false end   -- a rounded top to the arch
      px[y][x] = solid
    end
  end
  return px
end

function Game.new(seed, attract)
  local g = setmetatable({}, Game)
  math.randomseed(floor((seed or 1) * 1000003) % 2147483647)
  g.score, g.lives, g.wave, g.attract = 0, 3, 1, attract or false
  g.state, g.t, g.over_t = "play", 0.0, 0.0
  g.next_life = EXTRA_LIFE
  g.shots = 0
  g.events = {}
  g.ship_x = LW / 2
  g:new_wave()
  return g
end

function Game:new_wave()
  self.alive, self.count = {}, 0
  for r = 0, ROWS - 1 do
    self.alive[r] = {}
    for c = 0, COLS - 1 do self.alive[r][c] = true; self.count = self.count + 1 end
  end
  self.fx = 12
  self.fy = 28 + 8 * min(self.wave - 1, 5)
  self.dir = 1
  self.frame, self.march, self.clock = 0, 0, 0.0
  self.shields = {}
  for i = 0, 3 do self.shields[i] = new_shield() end
  self.bullet, self.bombs = nil, {}
  self.bomb_clock = 1.0
  self.ufo, self.ufo_clock = nil, 18.0
  self.respawn = 0.0
end

function Game:alien_pos(r, c) return self.fx + c * PITCH_X, self.fy + r * PITCH_Y end
function Game:shield_x(i) return 30 + i * 50 end

-- Left-most and right-most living columns, and the lowest living row.
function Game:extent()
  local lo, hi, low = COLS, -1, -1
  for r = 0, ROWS - 1 do
    for c = 0, COLS - 1 do
      if self.alive[r][c] then lo = min(lo, c); hi = max(hi, c); low = max(low, r) end
    end
  end
  return lo, hi, low
end

function Game:interval() return max(1 / 60, self.count / 60) end

function Game:kill(r, c)
  self.alive[r][c] = false
  self.count = self.count - 1
  self.score = self.score + POINTS[ROW_KIND[r + 1]]
  self.events[#self.events + 1] = "explode"
  self.killed = self.killed or {}
  self.killed[#self.killed + 1] = { self:alien_pos(r, c) }
  self:check_life()
end

function Game:check_life()
  if self.score >= self.next_life then
    self.next_life = math.huge   -- one extra cannon per game, as in the classic
    self.lives = self.lives + 1
    self.events[#self.events + 1] = "levelup"
  end
end

-- Remove shield pixels in a radius around a world point; returns true if any pixel was solid there.
function Game:erode(wx, wy, radius, only_hit)
  local hit = false
  for i = 0, 3 do
    local sx = self:shield_x(i)
    if wx >= sx - radius and wx <= sx + SHIELD_W + radius and wy >= SHIELD_Y - radius and wy <= SHIELD_Y + SHIELD_H + radius then
      local px = self.shields[i]
      for y = 0, SHIELD_H - 1 do
        for x = 0, SHIELD_W - 1 do
          if px[y][x] then
            local d = (sx + x + 0.5 - wx) ^ 2 + (SHIELD_Y + y + 0.5 - wy) ^ 2
            if d <= radius * radius then
              hit = true
              if not only_hit then px[y][x] = false end
            end
          end
        end
      end
    end
  end
  return hit
end

function Game:lose_life()
  self.lives = self.lives - 1
  self.events[#self.events + 1] = "hit"
  self.bombs, self.bullet = {}, nil
  self.respawn = 1.4
  if self.lives <= 0 then
    self.state = "over"
    self.over_t = 0.0
    self.events[#self.events + 1] = "gameover"
  end
end

function Game:step_formation()
  local lo, hi = self:extent()
  if hi < 0 then return end
  self.frame = 1 - self.frame
  self.march = (self.march + 1) % 4
  self.events[#self.events + 1] = "march"
  local left, right = self.fx + lo * PITCH_X, self.fx + hi * PITCH_X + ALIEN_W
  if (self.dir > 0 and right + 2 > LW - 4) or (self.dir < 0 and left - 2 < 4) then
    self.dir = -self.dir
    self.fy = self.fy + 8
  else
    self.fx = self.fx + 2 * self.dir
  end
end

function Game:fire_bomb()
  -- A column with a living invader; the lowest one in it drops the bomb. Every third bomb is aimed at the cannon.
  local cols = {}
  for c = 0, COLS - 1 do
    for r = ROWS - 1, 0, -1 do
      if self.alive[r][c] then cols[#cols + 1] = { c, r }; break end
    end
  end
  if #cols == 0 then return end
  local pick
  self.bomb_count = (self.bomb_count or 0) + 1
  if self.bomb_count % 3 == 0 then
    local best = 1e9
    for _, cr in ipairs(cols) do
      local x = self:alien_pos(cr[2], cr[1])
      local d = abs(x + ALIEN_W / 2 - self.ship_x)
      if d < best then best = d; pick = cr end
    end
  else
    pick = cols[math.random(#cols)]
  end
  local x, y = self:alien_pos(pick[2], pick[1])
  self.bombs[#self.bombs + 1] = { x + ALIEN_W / 2, y + ALIEN_H, kind = self.bomb_count % 3 }
end

-- input: { left = bool, right = bool, fire = bool }
function Game:step(dt, input)
  self.events = {}
  self.t = self.t + dt
  if self.state == "over" then self.over_t = self.over_t + dt; return end
  if self.attract then input = self:autopilot() end
  if self.respawn > 0 then self.respawn = self.respawn - dt end
  local alive_ship = self.respawn <= 0
  if alive_ship then
    local dir = (input.right and 1 or 0) - (input.left and 1 or 0)
    self.ship_x = max(SHIP_W / 2 + 2, min(LW - SHIP_W / 2 - 2, self.ship_x + dir * SHIP_SPEED * dt))
    if input.fire and not self.bullet then
      self.bullet = { self.ship_x, SHIP_Y - 2 }
      self.shots = self.shots + 1
      self.events[#self.events + 1] = "laser"
    end
  end
  -- the formation
  self.clock = self.clock + dt
  local iv = self:interval()
  local guard = 0
  while self.clock >= iv and self.count > 0 and guard < 4 do
    self.clock = self.clock - iv
    self:step_formation()
    iv = self:interval()
    guard = guard + 1
  end
  local _, _, low = self:extent()
  if low >= 0 and self.fy + low * PITCH_Y + ALIEN_H >= SHIP_Y - 2 then
    self.lives = 0
    self.state = "over"
    self.over_t = 0.0
    self.events[#self.events + 1] = "gameover"
    return
  end
  -- the cannon's shot
  local b = self.bullet
  if b then
    b[2] = b[2] - BULLET_SPEED * dt
    local done = false
    if b[2] < 12 then done = true; self.events[#self.events + 1] = "bounce" end
    if not done and self.ufo and b[2] <= UFO_Y + 7 and b[2] >= UFO_Y - 1 and abs(b[1] - (self.ufo.x + UFO_W / 2)) <= UFO_W / 2 then
      local pts = UFO_TABLE[(self.shots - 1) % #UFO_TABLE + 1]
      self.score = self.score + pts
      self.ufo_hit = { self.ufo.x, pts }
      self.ufo = nil
      self.events[#self.events + 1] = "explode"
      self:check_life()
      done = true
    end
    if not done then
      for r = ROWS - 1, 0, -1 do
        for c = 0, COLS - 1 do
          if self.alive[r][c] then
            local x, y = self:alien_pos(r, c)
            if b[1] >= x and b[1] <= x + ALIEN_W and b[2] >= y and b[2] <= y + ALIEN_H then
              self:kill(r, c)
              done = true
              break
            end
          end
        end
        if done then break end
      end
    end
    if not done and self:erode(b[1], b[2], 2.2, false) then done = true end
    if done then self.bullet = nil end
  end
  -- bombs
  self.bomb_clock = self.bomb_clock - dt
  if self.bomb_clock <= 0 and #self.bombs < 3 and self.count > 0 and alive_ship then
    self:fire_bomb()
    self.bomb_clock = max(0.3, 1.0 - 0.06 * self.wave - (self.score / 20000)) * (0.6 + 0.8 * math.random())
  end
  local kept = {}
  for _, bomb in ipairs(self.bombs) do
    bomb[2] = bomb[2] + BOMB_SPEED * dt
    local gone = false
    if alive_ship and bomb[2] >= SHIP_Y and bomb[2] <= SHIP_Y + SHIP_H and abs(bomb[1] - self.ship_x) <= SHIP_W / 2 then
      self:lose_life()
      gone = true
    elseif bomb[2] >= LH - 4 then
      gone = true
      self.splash = self.splash or {}
      self.splash[#self.splash + 1] = { bomb[1], LH - 4 }
    elseif self:erode(bomb[1], bomb[2] + 2, 3.0, false) then
      gone = true
    elseif self.bullet and abs(self.bullet[1] - bomb[1]) < 2.5 and abs(self.bullet[2] - bomb[2]) < 4 then
      gone = true
      self.bullet = nil
    end
    if not gone then kept[#kept + 1] = bomb end
    if self.state == "over" then break end
  end
  if self.state == "over" then return end
  self.bombs = kept
  -- the saucer
  if self.ufo then
    self.ufo.x = self.ufo.x + self.ufo.dir * 30 * dt
    if self.ufo.x < -UFO_W - 2 or self.ufo.x > LW + 2 then self.ufo = nil end
  else
    self.ufo_clock = self.ufo_clock - dt
    if self.ufo_clock <= 0 and self.count >= 8 then
      self.ufo_dir = -(self.ufo_dir or -1)
      self.ufo = { x = self.ufo_dir > 0 and -UFO_W or LW, dir = self.ufo_dir }
      self.ufo_clock = 25.6
    end
  end
  if self.count == 0 then
    self.wave = self.wave + 1
    self.events[#self.events + 1] = "levelup"
    self:new_wave()
  end
end

-- The attract mode: slide under the lowest invader column in range and keep firing.
function Game:autopilot()
  local input = { fire = true }
  local target, best = self.ship_x, 1e9
  for r = ROWS - 1, 0, -1 do
    for c = 0, COLS - 1 do
      if self.alive[r][c] then
        local x = self:alien_pos(r, c) + ALIEN_W / 2
        local d = abs(x - self.ship_x)
        if d < best then best = d; target = x end
      end
    end
  end
  for _, bomb in ipairs(self.bombs) do
    if abs(bomb[1] - self.ship_x) < 9 and bomb[2] > LH - 70 then target = self.ship_x + (bomb[1] >= self.ship_x and -30 or 30) end
  end
  if target < self.ship_x - 2 then input.left = true elseif target > self.ship_x + 2 then input.right = true end
  return input
end

-- ---------------------------------------------------------------- the scene

-- Original pixel art. Each invader has two frames.
local ART = {
  [1] = {
    { "...xx...", "..xxxx..", ".xxxxxx.", "xx.xx.xx", "xxxxxxxx", "..x..x..", ".x.xx.x.", "x.x..x.x" },
    { "...xx...", "..xxxx..", ".xxxxxx.", "xx.xx.xx", "xxxxxxxx", ".x.xx.x.", "x......x", ".x....x." },
  },
  [2] = {
    { "..x...x..", "...x.x...", "..xxxxx..", ".xx.x.xx.", "xxxxxxxxx", "x.xxxxx.x", "x.x...x.x", "...x.x..." },
    { "..x...x..", "x..x.x..x", "x.xxxxx.x", "xxx.x.xxx", "xxxxxxxxx", ".xxxxxxx.", "..x...x..", ".x.....x." },
  },
  [3] = {
    { "....xxxx....", ".xxxxxxxxxx.", "xxxxxxxxxxxx", "xxx..xx..xxx", "xxxxxxxxxxxx", "..xxx..xxx..", ".xx..xx..xx.", "..xx....xx.." },
    { "....xxxx....", ".xxxxxxxxxx.", "xxxxxxxxxxxx", "xxx..xx..xxx", "xxxxxxxxxxxx", "...xx..xx...", "..xx.xx.xx..", "xx........xx" },
  },
}
local SHIP_ART = { "......x......", ".....xxx.....", ".....xxx.....", ".xxxxxxxxxxx.", "xxxxxxxxxxxxx", "xxxxxxxxxxxxx", "xxxxxxxxxxxxx" }
local UFO_ART = { ".....xxxxxx.....", "...xxxxxxxxxx...", "..xxxxxxxxxxxx..", ".xx.xx.xx.xx.xx.", "xxxxxxxxxxxxxxxx", "..xxx..xx..xxx..", "...x........x..." }

local COLORS_BASIC = { [1] = "#ff00ff", [2] = "#00ffff", [3] = "#00ff00" }
local COLORS_RICH = { [1] = "#ff5fd2", [2] = "#5fe3ff", [3] = "#7dff6a" }
local HOLD = 0.28
local highs = { 0, 0, 0, 0, 0 }

local Scene = { title = "Hordeshot", min_size = { 60, 24 } }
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
  self.mode, self.carry, self.time = "attract", 0.0, 0.0
  self.held = { left = -1, right = -1 }
  self.fire, self.holdfire = false, -1
  self.sparks = gfx.sparks(3, 120)
  self.fxq = {}
  self.sprites = {}
  local col = self.rich and COLORS_RICH or COLORS_BASIC
  for k = 1, 3 do
    self.sprites[k] = {}
    for f = 1, 2 do self.sprites[k][f] = gfx.sprite(ART[k][f], { x = col[k] }) end
  end
  self.ship_sprite = gfx.sprite(SHIP_ART, { x = self.rich and "#8dff8a" or "#00ff00" })
  self.ufo_sprite = gfx.sprite(UFO_ART, { x = self.rich and "#ff6a6a" or "#ff0000" })
  self.recorded = false
end

function Scene.update(self, dt, ctx, actions)
  self.time = self.time + dt
  local now = self.time
  for _, a in ipairs(actions) do
    if a == "left" then self.held.left = now + HOLD; self.held.right = -1
    elseif a == "right" then self.held.right = now + HOLD; self.held.left = -1
    elseif a == "fire" or a == "select" then self.fire = true; self.holdfire = now + 0.18 end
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
    g:step(step, { left = self.held.left > now, right = self.held.right > now, fire = self.holdfire > now })
    if g.killed then
      for _, k in ipairs(g.killed) do self:fx(k[1] + 5, k[2] + 4, 14, 55, 0.6, "#ffe9a0", 360, 0) end
      g.killed = nil
    end
    if g.splash then
      for _, p in ipairs(g.splash) do self:fx(p[1], p[2], 5, 30, 0.4, "#ff8a40", 160, -90) end
      g.splash = nil
    end
    if g.ufo_hit then self:fx(g.ufo_hit[1] + 8, UFO_Y + 4, 24, 70, 0.8, "#ff8a8a", 360, 0); g.ufo_hit = nil end
    if self.mode == "play" then
      local march = { 98, 92, 87, 82 }
      for _, e in ipairs(g.events) do
        if e == "march" then ctx.audio:blip(march[g.march + 1], 55, "sq", 0.18)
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
      if self.mode == "attract" and g.over_t > 1.0 then self.game = Game.new(floor(now * 1000), true) end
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
  local function X(x) return ox + x * sc end
  local function Y(y) return oy + y * sc end
  flush(self, X, Y, sc)
  if self.rich then
    s:gradient_v(0, 0, pw, ph, { "#02030c", "#06091c", "#02030c" })
    for i = 1, 40 do   -- a fixed starfield
      local x, y = (i * 97) % pw, (i * 53) % ph
      s:set(x, y, i % 3 == 0 and "#9fb0ff" or "#4a5688")
    end
  end
  -- the ground line, and a bar showing the cannons left
  s:rect(floor(X(0)), floor(Y(LH - 3)), ceil(LW * sc), max(1, floor(sc)), self.rich and "#5dff7a" or "#00ff00")
  -- shields
  local shade = self.rich and "#3cff6a" or "#00ff00"
  for i = 0, 3 do
    local sx = g:shield_x(i)
    local px = g.shields[i]
    local pxs = max(1, floor(sc + 0.5))
    for y = 0, SHIELD_H - 1 do
      local run = nil
      for x = 0, SHIELD_W do
        local on = x < SHIELD_W and px[y][x]
        if on and not run then run = x end
        if (not on) and run then
          s:rect(floor(X(sx + run)), floor(Y(SHIELD_Y + y)), max(1, floor((x - run) * sc + 0.5)), max(1, floor(sc + 0.5)), shade)
          run = nil
        end
      end
    end
    local _ = pxs
  end
  -- the horde
  for r = 0, ROWS - 1 do
    for c = 0, COLS - 1 do
      if g.alive[r][c] then
        local x, y = g:alien_pos(r, c)
        local spr = self.sprites[ROW_KIND[r + 1]][g.frame + 1]
        local w = max(1, floor(spr.w * sc + 0.5))
        s:blit_scaled(spr, floor(X(x + (ALIEN_W - spr.w) / 2)), floor(Y(y)), w, max(1, floor(spr.h * sc + 0.5)), true)
      end
    end
  end
  if g.ufo then
    s:blit_scaled(self.ufo_sprite, floor(X(g.ufo.x)), floor(Y(UFO_Y)), floor(UFO_W * sc + 0.5), floor(7 * sc + 0.5), true)
  end
  -- cannon, shot, bombs
  if g.state ~= "over" and g.respawn <= 0 then
    s:blit_scaled(self.ship_sprite, floor(X(g.ship_x - 6.5)), floor(Y(SHIP_Y)), floor(13 * sc + 0.5), floor(7 * sc + 0.5), true)
  elseif g.state ~= "over" and floor(g.respawn * 10) % 2 == 0 then
    self:fx(g.ship_x, SHIP_Y + 3, 1, 25, 0.3, "#ffa040", 360, 0)
  end
  if g.bullet then
    s:rect(floor(X(g.bullet[1])), floor(Y(g.bullet[2])), max(1, floor(sc)), max(2, floor(4 * sc)), "#ffffff")
  end
  for _, b in ipairs(g.bombs) do
    local zig = floor(g.t * 12) % 2 == 0 and 0 or 1
    s:rect(floor(X(b[1])) - 1 + zig, floor(Y(b[2])), max(1, floor(sc)), max(2, floor(4 * sc)), self.rich and "#ffd060" or "#ffff00")
  end
  self.sparks:draw(s, max(1.2, sc * 1.1))
  if self.mode == "attract" then
    local scl = max(1, floor(pw / 110))
    local label = "HORDESHOT"
    s:text_gradient(floor((pw - gfx.text_width(label, scl)) / 2), floor(ph * 0.52), label, { "#ffffff", "#5fe3ff", "#845df9" }, scl, true)
  end
  canvas:surface(s, 0, 1, "quad")
  if self.mode == "play" then
    sdk.arcade.hud(canvas, "HORDESHOT", g.score, g.lives, g.wave)
    if g.state == "over" then sdk.arcade.banner(canvas, "GAME OVER", "Score " .. g.score .. "   Space: attract   q: leave", false) end
    sdk.arcade.footer(canvas, "left/right move   space fire   p pause   m mute   q quit")
  else
    local top = string.format(" HIGH %05d ", highs[1])
    canvas:put(0, 0, " HORDESHOT   attract mode" .. string.rep(" ", max(0, canvas.width - 26 - #top)) .. top, { fg = sdk.palette.GRAY })
    if floor(self.time * 2) % 2 == 0 then sdk.arcade.footer(canvas, "SPACE to play     left/right move     m mute     q quit")
    else
      local t = {}
      for i, v in ipairs(highs) do t[i] = string.format("%d", v) end
      sdk.arcade.footer(canvas, "high scores  " .. table.concat(t, "  "))
    end
  end
end

function Scene.plain_lines(self, ctx) return { "Hordeshot needs a color terminal." } end

function create(api) return setmetatable({}, Scene) end
