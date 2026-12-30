-- Rule tests for Hordeshot (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local g = Game.new(1)
assert(g.count == 55 and g.lives == 3 and g.score == 0 and g.state == "play" and g.wave == 1)
-- one shot at a time
g:step(1 / 60, { fire = true }); local b = g.bullet; assert(b ~= nil and g.shots == 1)
g:step(1 / 60, { fire = true }); assert(g.bullet == b and g.shots == 1)
-- a sweep takes one tick per invader left: the formation speeds up as it thins
g = Game.new(1)
assert(math.abs(g:interval() - 55 / 60) < 1e-9)
for r = 0, 4 do for c = 1, 10 do g.alive[r][c] = false end end
g.count = 5
assert(math.abs(g:interval() - 5 / 60) < 1e-9)
g.count = 1
assert(math.abs(g:interval() - 1 / 60) < 1e-9)
-- the formation steps sideways by 2, drops 8 and turns at the edge
g = Game.new(1)
g.bomb_clock = 100
local x0 = g.fx
g:step_formation()
assert(g.fx == x0 + 2 and g.dir == 1)
g.fx = Game.LW - 4 - (10 * Game.PITCH_X + Game.ALIEN_W) - 1
local y0 = g.fy
g:step_formation()
assert(g.dir == -1 and g.fy == y0 + 8)
-- a shot through a column kills the lowest alien first; the points follow the row: 30, 20, 20, 10, 10
g = Game.new(1)
g.bomb_clock = 100; g.ufo_clock = 1000
local x = g:alien_pos(4, 0) + 4
g.ship_x = x
g.bullet = { x, g.fy + 4 * Game.PITCH_Y + 12 }
steps(g, 5)
assert(g.count == 54 and g.score == 10 and not g.alive[4][0])
local top_x = g:alien_pos(0, 3) + 4
g.alive[1][3] = false; g.alive[2][3] = false; g.alive[3][3] = false; g.alive[4][3] = false
g.bullet = { top_x, g.fy + 0 * Game.PITCH_Y + 12 }
local before = g.score
steps(g, 5)
assert(g.score == before + 30)
-- a bomb on the cannon costs a cannon; the game ends with the last one
g = Game.new(1)
g.bomb_clock = 100; g.ufo_clock = 1000
g.bombs = { { g.ship_x, Game.SHIP_Y - 1 } }
steps(g, 3)
assert(g.lives == 2 and g.respawn > 0)
g.lives = 1; g.respawn = 0
g.bombs = { { g.ship_x, Game.SHIP_Y - 1 } }
steps(g, 3)
assert(g.state == "over")
-- the horde reaching the cannon ends the game
g = Game.new(1)
g.bomb_clock = 100
g.fy = Game.SHIP_Y - 4 * Game.PITCH_Y - Game.ALIEN_H
g:step(1 / 60, {})
assert(g.state == "over")
-- shields erode pixel by pixel under a shot and a bomb
g = Game.new(1)
local sx = g:shield_x(1)
local solid = 0
for y = 0, Game.SHIELD_H - 1 do for xx = 0, Game.SHIELD_W - 1 do if g.shields[1][y][xx] then solid = solid + 1 end end end
g.bomb_clock = 100; g.ufo_clock = 1000
g.bombs = { { sx + 11, Game.SHIELD_Y - 1 } }
steps(g, 20)
local after = 0
for y = 0, Game.SHIELD_H - 1 do for xx = 0, Game.SHIELD_W - 1 do if g.shields[1][y][xx] then after = after + 1 end end end
assert(after < solid and #g.bombs == 0)
-- the saucer: its points follow the cannon's shot count; none while fewer than 8 invaders remain
g = Game.new(1)
g.bomb_clock = 100
g.ufo = { x = 100, dir = 1 }
g.shots = 1
g.bullet = { 108, Game.UFO_Y + 6 }
g:step(1 / 60, {})
assert(g.score == Game.UFO_TABLE[1] and g.ufo == nil)
g = Game.new(1)
g.bomb_clock = 100
for r = 0, 4 do for c = 0, 10 do g.alive[r][c] = (r == 4 and c < 5) end end
g.count = 5
g.ufo_clock = 0
steps(g, 3)
assert(g.ufo == nil)
-- an extra cannon at 1500, once
g = Game.new(1)
g.bomb_clock = 100; g.ufo_clock = 1000
g.score = 1490
g:kill(4, 0)
assert(g.lives == 4)
g.score = 3000; g:kill(4, 1)
assert(g.lives == 4)
-- clearing the wave starts the next one lower with fresh shields
g = Game.new(1)
g.bomb_clock = 100; g.ufo_clock = 1000
for r = 0, 4 do for c = 0, 10 do g.alive[r][c] = false end end
g.count = 0
g:step(1 / 60, {})
assert(g.wave == 2 and g.count == 55 and g.fy == 36)
-- determinism and the attract mode
-- (the random generator is global, so each game is built and played in turn)
local a = Game.new(5, true); steps(a, 1200)
local b2 = Game.new(5, true); steps(b2, 1200)
assert(a.score == b2.score and a.fx == b2.fx and a.score > 0)
