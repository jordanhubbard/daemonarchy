-- Rule tests for Volley (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local g = Game.new(4)
assert(g.sl == 0 and g.sr == 0 and g.state == "play" and g.speed == 95)
-- the ball waits a moment before it is served, then moves
local x0 = g.ball[1]
steps(g, 30)
assert(g.ball[1] == x0)
steps(g, 60)
assert(g.ball[1] ~= x0)
-- the right bat follows the keys and stays on the table
g = Game.new(4)
g.pause = 100
steps(g, 200, { up = true })
assert(math.abs(g.right - Game.BAT_H / 2) < 1e-9)
steps(g, 400, { down = true })
assert(math.abs(g.right - (Game.LH - Game.BAT_H / 2)) < 1e-9)
-- a return leaves at an angle set by where it hit, and each return is faster
g = Game.new(4)
g.pause = 0
g.right = 70
g.ball = { Game.LW - Game.BAT_X - 6, 70 + 10 }
g.vel = { 95, 0 }
g:step(1 / 60, {})
assert(g.vel[1] < 0 and g.vel[2] > 0 and g.returns == 1 and g.speed > 95)
g = Game.new(4)
g.pause = 0; g.right = 70
g.ball = { Game.LW - Game.BAT_X - 6, 70 }
g.vel = { 95, 0 }
g:step(1 / 60, {})
assert(math.abs(g.vel[2]) < 1e-6)
-- the speed is capped
g.returns = 1000
g:bounce_off(70, -1)
assert(g.speed == 260)
-- walls bounce
g = Game.new(4)
g.pause = 0
g.ball = { 100, 2 }; g.vel = { 0, -95 }
g:step(1 / 60, {})
assert(g.vel[2] > 0)
-- a missed ball scores for the other side and the serve changes hands
g = Game.new(4)
g.pause = 0; g.right = 10
g.ball = { Game.LW - 2, 120 }; g.vel = { 95, 0 }
local server = g.server
steps(g, 30)
assert(g.sl == 1 and g.server == -server)
-- the first to eleven wins
g = Game.new(4)
g.sr = 10; g.pause = 0; g.left = 10
g.ball = { 3, 120 }; g.vel = { -95, 0 }
steps(g, 30)
assert(g.sr == 11 and g.state == "over")
-- the machine can be beaten and can win: an unattended game keeps scoring for both sides
g = Game.new(4, true)
for _ = 1, 60 * 60 * 4 do g:step(1 / 60, {}) if g.state == "over" then break end end
assert(g.sl + g.sr >= 5 and g.sl > 0 and g.sr > 0)
