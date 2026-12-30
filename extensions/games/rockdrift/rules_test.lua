-- Rule tests for Rockdrift (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local g = Game.new(3)
assert(#g.rocks == 4 and g.lives == 3 and g.score == 0 and g.state == "play" and g.ship ~= nil and g.wave == 1)
for _, r in ipairs(g.rocks) do assert(r.size == 3) end
-- turning and thrust; the screen wraps
g.saucer_clock = 1000
local a0 = g.ship.a
steps(g, 30, { right = true })
assert(g.ship.a > a0)
g.ship.vx, g.ship.vy = 100, 0
g.ship.x = Game.WU - 1
steps(g, 10)
assert(g.ship.x < 100)
g = Game.new(3)
g.saucer_clock = 1000; g.rocks = {}
g.ship.a = 0
steps(g, 30, { up = true })
assert(g.ship.vx > 20)
-- at most four shots at a time, one per press
g = Game.new(3)
g.saucer_clock = 1000; g.rocks = {}
for _ = 1, 8 do steps(g, 1, { fire = true }); steps(g, 1, {}) end
assert(#g.bullets == 4)
-- shots have a short range
steps(g, 70)
assert(#g.bullets == 0)
-- a shot splits a large rock into two medium ones and scores 20; medium 50; small 100
g = Game.new(3)
g.saucer_clock = 1000
g.rocks = { { x = 50, y = 50, vx = 0, vy = 0, size = 3, r = Game.RADII[3], angle = 0, spin = 0, verts = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } } }
g.bullets = { { x = 50, y = 50, vx = 0, vy = 0, life = 1 } }
g:step(1 / 60, {})
assert(g.score == 20 and #g.rocks == 2 and g.rocks[1].size == 2)
g.bullets = { { x = g.rocks[1].x, y = g.rocks[1].y, vx = 0, vy = 0, life = 1 } }
g:step(1 / 60, {})
assert(g.score == 70 and #g.rocks == 3)
local small
for _, r in ipairs(g.rocks) do if r.size == 1 then small = r end end
g.rocks = { small }
g.bullets = { { x = small.x, y = small.y, vx = 0, vy = 0, life = 1 } }
g:step(1 / 60, {})
assert(g.score == 170)
-- a rock on the ship costs a ship; invulnerable while it returns; no ships left ends the game
g = Game.new(3)
g.saucer_clock = 1000
g.ship.safe = 0
g.rocks = { { x = g.ship.x, y = g.ship.y, vx = 0, vy = 0, size = 3, r = 15, angle = 0, spin = 0, verts = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } } }
g:step(1 / 60, {})
assert(g.lives == 2 and g.ship == nil)
steps(g, 150)
assert(g.ship == nil)         -- it waits while a rock sits in the middle
g.rocks = {}
steps(g, 10)
assert(g.ship ~= nil and g.ship.safe > 0)
g.lives = 1
g.ship.safe = 0
g.rocks = { { x = g.ship.x, y = g.ship.y, vx = 0, vy = 0, size = 3, r = 15, angle = 0, spin = 0, verts = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } } }
g:step(1 / 60, {})
assert(g.state == "over")
-- the next wave has two more rocks, up to eleven
g = Game.new(3)
g.saucer_clock = 1000; g.rocks = {}
steps(g, 120)
assert(g.wave == 2 and #g.rocks == 6)
g.wave = 9; g.rocks = {}; steps(g, 120)
assert(g.wave == 10 and #g.rocks == 11)
-- an extra ship at 10000
g = Game.new(3)
g.saucer_clock = 1000
g:add_score(9990)
g:add_score(20)
assert(g.lives == 4)
-- a saucer is worth 200 (large) or 1000 (small); small ones need a high score
g = Game.new(3)
g.saucer_clock = 1000
g.saucer = { x = 80, y = 80, dir = 1, small = false, r = 8, fire = 5, turn = 5, vy = 0 }
g.bullets = { { x = 80, y = 80, vx = 0, vy = 0, life = 1 } }
g:step(1 / 60, {})
assert(g.score == 200 and g.saucer == nil)
for i = 1, 40 do g.saucer = nil; g.score = 0; g:spawn_saucer(); assert(not g.saucer.small) end
for i = 1, 40 do g.saucer = nil; g.score = 60000; g:spawn_saucer() end
-- hyperspace moves the ship
g = Game.new(3)
g.saucer_clock = 1000; g.rocks = {}
local x, y = g.ship.x, g.ship.y
math.random = function() return 0.9 end
g:hyperspace()
assert(g.ship.x ~= x or g.ship.y ~= y)
-- the heartbeat quickens as the rocks thin out
g = Game.new(3)
local slow = g:beat_interval()
g.rocks = { g.rocks[1] }
assert(g:beat_interval() < slow)
