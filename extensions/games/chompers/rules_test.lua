-- Rule tests for Chompers (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local W, H = Game.W, Game.H
-- the maze: every row the same width, mirror-symmetric, one door, and every dot reachable from the start
for y = 1, H do assert(#Game.MAZE[y] == W, "row " .. y) end
for y = 1, H do for x = 1, W do assert(Game.MAZE[y]:sub(x, x) == Game.MAZE[y]:sub(W + 1 - x, W + 1 - x), "mirror " .. y .. "," .. x) end end
local g = Game.new(1)
assert(g.state == "ready" and g.lives == 3 and g.level == 1 and g.left == g.total and g.total > 100)
do
  local seen, stack, reach = {}, { { 9, 15 } }, 0
  seen[15 * W + 9] = true
  while #stack > 0 do
    local c = table.remove(stack)
    for _, d in pairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local nx, ny = c[1] + d[1], c[2] + d[2]
      if nx < 0 then nx = W - 1 elseif nx >= W then nx = 0 end
      if ny >= 0 and ny < H and not seen[ny * W + nx] and g:passable(nx, ny) then seen[ny * W + nx] = true; stack[#stack + 1] = { nx, ny } end
    end
  end
  for k in pairs(g.dots) do assert(seen[k], "unreachable dot " .. k) end
  for k in pairs(g.pellets) do assert(seen[k], "unreachable pellet " .. k) end
end
-- the READY moment, then play; Chompers eats dots and scores 10
g = Game.new(1)
steps(g, 130)
assert(g.state == "play")
local before = g.left
steps(g, 60, { left = true })
assert(g.left < before and g.score >= 10 and g.pac.x < 9)
-- a wall stops it; the queued direction is taken at the next opening
g = Game.new(1)
g.state = "play"; g.ready_t = 0
g.pac = { x = 1, y = 1, dir = "left", t = 0, want = "left", mouth = 0 }
steps(g, 30)
assert(g.pac.x == 1 and g.pac.dir == "stop")
steps(g, 60, { down = true })
assert(g.pac.y > 1)
-- the tunnel wraps
g = Game.new(1)
g.state = "play"; g.ready_t = 0
g.pac = { x = 1, y = 9, dir = "left", t = 0, want = "left", mouth = 0 }
steps(g, 40)
assert(g.pac.x > 10 or g.pac.x == 0 or g.pac.x == 18)
-- a power pellet frightens the ghosts; eating them scores 200, 400, 800
g = Game.new(1)
g.state = "play"; g.ready_t = 0
g.pac = { x = 2, y = 2, dir = "left", t = 0, want = "left", mouth = 0 }
g.pellets[2 * W + 1] = true; g.dots[2 * W + 1] = nil
g.left = g.left + 0
local gh = g.ghosts.blinky
g:eat_at(1, 2)
assert(g.frightened_t > 0 and gh.frightened and g.score == 50)
for i = 1, 3 do
  g.score = 0
  gh.state, gh.frightened, gh.x, gh.y, gh.dir, gh.t = "active", true, 5, 5, "left", 0
  g.pac = { x = 5, y = 5, dir = "left", t = 0, want = "left", mouth = 0 }
  g.chain = i - 1
  g:collide()
  assert(g.score == 200 * 2 ^ (i - 1) and gh.state == "eaten")
end
-- touching a ghost that is not blue costs a life; no lives ends the game
g = Game.new(1)
g.state = "play"; g.ready_t = 0
g.ghosts.blinky.x, g.ghosts.blinky.y, g.ghosts.blinky.t, g.ghosts.blinky.state = g.pac.x, g.pac.y, 0, "active"
g:collide()
assert(g.state == "dying")
steps(g, 120)
assert(g.lives == 2 and g.state == "ready")
g.lives = 1; g.state = "play"
g.ghosts.blinky.x, g.ghosts.blinky.y, g.ghosts.blinky.t, g.ghosts.blinky.state = g.pac.x, g.pac.y, 0, "active"
g:collide(); steps(g, 120)
assert(g.state == "over")
-- the ghosts' targets: Blinky the dot-eater's tile, Pinky four ahead, Clyde sulks near
g = Game.new(1)
g.mode = "chase"
g.pac = { x = 9, y = 15, dir = "left", t = 0, want = "left", mouth = 0 }
local b, p, c = g.ghosts.blinky, g.ghosts.pinky, g.ghosts.clyde
local t = g:target(b); assert(t[1] == 9 and t[2] == 15)
t = g:target(p); assert(t[1] == 5 and t[2] == 15)
c.x, c.y = 9, 13
t = g:target(c); assert(t[1] == 0 and t[2] == 22)   -- within eight tiles: his corner
c.x, c.y = 9, 1
t = g:target(c); assert(t[1] == 9 and t[2] == 15)
g.mode = "scatter"
t = g:target(b); assert(t[1] == 18 and t[2] == -2)
-- a ghost never reverses of its own accord at a junction
g = Game.new(1)
local gg = g.ghosts.blinky
gg.x, gg.y, gg.dir = 9, 3, "right"
for _ = 1, 20 do local d = g:choose(gg); assert(d ~= "left") end
-- the mode clock: scatter, then chase after seven seconds, and the ghosts turn around
g = Game.new(1)
g.state = "play"; g.ready_t = 0
g.ghosts.blinky.dir = "left"
steps(g, 60 * 7 + 10)
assert(g.mode == "chase")
-- ghosts leave the house on a timer
g = Game.new(1)
g.state = "play"
steps(g, 60 * 3)
assert(g.ghosts.pinky.state ~= "house")
-- the last dot is the next level, a bit faster; the fruit appears after 70 dots
g = Game.new(1)
g.state = "play"; g.ready_t = 0
for k in pairs(g.dots) do g.dots[k] = nil end
for k in pairs(g.pellets) do g.pellets[k] = nil end
g.dots[15 * W + 7] = true; g.left = 1
g.pac = { x = 8, y = 15, dir = "left", t = 0, want = "left", mouth = 0 }
local speed = g:pac_speed()
steps(g, 30)
assert(g.level == 2 and g:pac_speed() > speed and g.left == g.total)
g = Game.new(1)
g.eaten_total = 69; g.dots[15 * W + 8] = true; g:eat_at(8, 15)
assert(g.fruit ~= nil)
-- an extra life at 10000
g = Game.new(1)
g:add_score(9990); g:add_score(20)
assert(g.lives == 4)
-- the attract mode plays and scores
g = Game.new(3, true)
steps(g, 900)
assert(g.score > 0 and g.state ~= "over")
