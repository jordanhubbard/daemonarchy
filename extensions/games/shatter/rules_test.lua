-- Rule tests for Shatter (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local g = Game.new(7)
assert(g.bricks_left == 112 and g.balls == 5 and g.state == "serve" and g.paddle_w == 28)
-- the ball rides the paddle until serve
steps(g, 10, { right = true })
assert(g.state == "serve" and g.ball[1] > Game.LW / 2)
g:step(1 / 60, { fire = true })
assert(g.state == "play" and g.vel[2] < 0)
-- the paddle stays inside the walls
steps(g, 300, { left = true })
assert(g.paddle >= g.paddle_w / 2 - 1e-9)
-- a brick scores by its row (red 7, orange 5, green 3, yellow 1), turns the ball and speeds it up at orange and red
g = Game.new(7)
g.state = "play"
g.ball = { 5, Game.TOP + 7 * Game.BH + Game.BH + 3.0 }   -- just under the bottom (yellow) row
g.vel = { 0, -105 }
g:step(1 / 60, {})
assert(g.bricks_left == 111 and g.score == 1 and g.vel[2] > 0)
g = Game.new(7)
g.state = "play"
g.ball = { 5, Game.TOP + 3 * Game.BH + Game.BH + 3.0 }   -- under an orange brick (row 3)
g.vel = { 0, -105 }
for r = 7, 4, -1 do g.bricks[r * Game.COLS + 0] = nil end
g:step(1 / 60, {})
assert(g.score == 5 and g.tier == 4)
-- the 4th hit and the 12th hit raise the speed
g = Game.new(7)
g.state = "play"; g.vel = { 0, 105 }
for _ = 1, 3 do g:paddle_bounce() end
assert(g.tier == 1)
g:paddle_bounce(); assert(g.tier == 2)
for _ = 1, 8 do g:paddle_bounce() end
assert(g.tier == 3 and math.abs(math.sqrt(g.vel[1] ^ 2 + g.vel[2] ^ 2) - 175) < 1e-6)
-- the paddle sends the ball back up, steered by where it lands
g = Game.new(7)
g.state = "play"
g.paddle = 100
g.ball = { 100 + 13, Game.LH - 16 - 3.2 }
g.vel = { 0, 105 }
g:step(1 / 60, {})
assert(g.vel[2] < 0 and g.vel[1] > 0)
g = Game.new(7)
g.state = "play"; g.paddle = 100
g.ball = { 100, Game.LH - 16 - 3.2 }; g.vel = { 0, 105 }
g:step(1 / 60, {})
assert(math.abs(g.vel[1]) < 1e-6 and g.vel[2] < 0)
-- the first touch of the ceiling halves the paddle
g = Game.new(7)
g.state = "play"
g.ball = { 60, 12 }; g.vel = { 0, -105 }
for r = 0, 7 do for c = 0, 13 do g.bricks[r * Game.COLS + c] = nil end end
g.bricks[7 * Game.COLS + 13] = true; g.bricks_left = 1
steps(g, 20)
assert(g.top_hit and g.paddle_w == 14)
-- missing the ball costs a ball and a new serve; the last ball ends the game
g = Game.new(7)
g.state = "play"; g.paddle = 20
g.ball = { 200, Game.LH - 1 }; g.vel = { 0, 105 }
steps(g, 20)
assert(g.balls == 4 and g.state == "serve" and g.paddle_w == 28)
g.balls = 1; g.state = "play"; g.ball = { 200, Game.LH - 1 }; g.vel = { 0, 105 }
steps(g, 20)
assert(g.state == "over")
-- walls bounce
g = Game.new(7)
g.state = "play"; g.ball = { 1, 120 }; g.vel = { -105, 0 }
g:step(1 / 60, {})
assert(g.vel[1] > 0)
-- the last brick of the wall starts the next wall
g = Game.new(7)
g.state = "play"
for r = 0, 7 do for c = 0, 13 do g.bricks[r * Game.COLS + c] = nil end end
g.bricks[7 * Game.COLS + 0] = true; g.bricks_left = 1
g.ball = { 5, Game.TOP + 7 * Game.BH + Game.BH + 3.0 }; g.vel = { 0, -105 }
g:step(1 / 60, {})
assert(g.wall == 2 and g.bricks_left == 112 and g.state == "serve")
-- the attract mode serves and plays by itself
g = Game.new(3, true)
steps(g, 600)
assert(g.state == "play" or g.state == "over")
assert(g.score > 0)
-- determinism: the same seed plays the same game
-- (the random generator is global, so each game is built and played in turn)
local a = Game.new(11, true); steps(a, 900)
local b = Game.new(11, true); steps(b, 900)
assert(a.score == b.score and a.ball[1] == b.ball[1])
