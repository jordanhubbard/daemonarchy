-- Rule tests for Wyrm (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function tick(g, n, actions) for _ = 1, n do g:step(g:interval() + 0.001, actions or {}) end end
local g = Game.new(5)
assert(#g.snake == 3 and g.heading == "right" and g.state == "play" and g.food ~= nil and g.level == 1)
-- the snake moves one cell a step
local hx = g.snake[1][1]
tick(g, 1)
assert(g.snake[1][1] == hx + 1 and #g.snake == 3)
-- it never reverses into itself, and keeps at most two turns waiting
g = Game.new(5)
g:turn("left")
assert(#g.queue == 0)
g:turn("up"); g:turn("left"); g:turn("down"); g:turn("right")
assert(#g.queue == 2 and g.queue[1] == "up" and g.queue[2] == "left")
-- eating grows the snake, scores 10 x level and places new food elsewhere
g = Game.new(5)
g.food = { g.snake[1][1] + 1, g.snake[1][2] }
tick(g, 1)
assert(g.score == 10 and g.grow == 1 and g.events[1] == "pickup")
tick(g, 1)
assert(#g.snake == 4)
assert(not (g.food[1] == g.snake[1][1] and g.food[2] == g.snake[1][2]))
-- ten pellets are a level, and a level is quicker
g = Game.new(5)
local iv = g:interval()
g.eaten = 9
g.food = { g.snake[1][1] + 1, g.snake[1][2] }
tick(g, 1)
assert(g.level == 2 and g:interval() < iv and g.score == 10)
-- a bonus pellet appears after every fifth pellet, worth less the longer it waits, and goes away
g = Game.new(5)
g.eaten = 4
g.food = { g.snake[1][1] + 1, g.snake[1][2] }
tick(g, 1)
assert(g.bonus ~= nil)
local fresh = g:bonus_points()
g.bonus.age = 5
assert(g:bonus_points() < fresh)
g.bonus.age = 6.99
g:step(0.02, {})
assert(g.bonus == nil)
-- the bonus is worth its points when eaten
g = Game.new(5)
g.bonus = { x = g.snake[1][1] + 1, y = g.snake[1][2], age = 0 }
g.food = { 0, 0 }
tick(g, 1)
assert(g.score >= 95 and g.score <= 100 and g.bonus == nil)
-- walls end the game; the end is not restartable by the game itself
g = Game.new(5)
for _ = 1, 40 do tick(g, 1) if g.state == "over" then break end end
assert(g.state == "over" and g.why == "wall")
-- running into itself ends the game
g = Game.new(5)
g.snake = { { 5, 5 }, { 6, 5 }, { 6, 6 }, { 5, 6 }, { 4, 6 }, { 4, 5 }, { 4, 4 } }
g.heading = "down"; g.food = { 20, 14 }
tick(g, 1)
assert(g.state == "over" and g.why == "self")
-- the tail cell is free to move into
g = Game.new(5)
g.snake = { { 5, 5 }, { 5, 6 }, { 6, 6 }, { 6, 5 } }
g.heading = "right"; g.food = { 20, 14 }
tick(g, 1)
assert(g.state == "play")
-- the attract mode plays a long time without dying and eats
g = Game.new(7, true)
for _ = 1, 700 do g:step(g:interval() + 0.001, {}) if g.state == "over" then break end end
assert(g.score >= 30 and g.state == "play")
