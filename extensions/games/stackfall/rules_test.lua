-- Rule tests for Stackfall (run by //system/visual:games_test in the scene's environment: Game, sdk).
local function steps(g, n, input) for _ = 1, n do g:step(1 / 60, input or {}) end end
local g = Game.new(2)
assert(g.state == "play" and g.piece ~= nil and g.next ~= nil and g.level == 0 and g.score == 0)
-- the bag deals each of the seven shapes once before repeating
g = Game.new(2)
g.bag = {}
local seen, n = {}, 0
for _ = 1, 7 do seen[g:draw()] = true; n = n + 1 end
local count = 0
for _ in pairs(seen) do count = count + 1 end
assert(count == 7)
-- shift, rotate, and the walls
g = Game.new(2)
g.piece = { kind = "T", rot = 0, x = 3, y = 5 }
assert(g:try(-1, 0, 0) and g.piece.x == 2)
for _ = 1, 10 do g:try(-1, 0, 0) end
assert(g.piece.x == 0)
assert(g:try(0, 0, 1) and g.piece.rot == 1)
-- gravity: a level-0 piece falls a row every 48 frames
g = Game.new(2)
g.piece = { kind = "O", rot = 0, x = 4, y = 0 }
g.fall, g.lock = 0, 0
steps(g, 47)
assert(g.piece.y == 0)
steps(g, 2)
assert(g.piece.y == 1)
assert(math.abs(g:gravity_seconds() - 48 / 60) < 1e-9)
g.level = 9
assert(math.abs(g:gravity_seconds() - 6 / 60) < 1e-9)
-- hard drop lands on the floor, scores two a row and spawns the next shape
g = Game.new(2)
g.piece = { kind = "O", rot = 0, x = 4, y = 0 }
local nxt = g.next
g:hard_drop()
assert(g.board[19][5] == "O" and g.board[18][5] == "O" and g.score == 2 * 18 and g.piece.kind == nxt)
-- a locked piece waits its lock delay on the stack
g = Game.new(2)
g.piece = { kind = "O", rot = 0, x = 4, y = 18 }
g.fall, g.lock, g.resets = 0, 0, 0
steps(g, 20)
assert(g.piece ~= nil and g.piece.y == 18)
steps(g, 20)
assert(g.board[19][5] == "O")
-- one line scores 40 x (level + 1) plus the drop; two lines 100
g = Game.new(2)
for x = 0, 8 do g.board[19][x] = "J" end
g.piece = { kind = "I", rot = 1, x = 7, y = 0 }
g:hard_drop()
assert(g.lines == 1 and g.score == 40 + 2 * 16)
g = Game.new(2)
for y = 18, 19 do for x = 0, 8 do g.board[y][x] = "J" end end
g.piece = { kind = "I", rot = 1, x = 7, y = 0 }
g:hard_drop()
assert(g.lines == 2 and g.score == 100 + 2 * 16)
-- a four-line clear with an I piece
g = Game.new(2)
for y = 16, 19 do for x = 0, 9 do if x ~= 9 then g.board[y][x] = "J" end end end
g.piece = { kind = "I", rot = 1, x = 7, y = 0 }   -- the vertical I's cells sit in column x + 2 = 9
g.score = 0
g:hard_drop()
assert(g.lines == 4 and g.score >= 1200 and g.board[19][0] == nil)
-- ten lines make a level
g = Game.new(2)
g.lines = 9
for x = 0, 9 do if x ~= 9 then g.board[19][x] = "J" end end
g.piece = { kind = "I", rot = 1, x = 7, y = 0 }
g:hard_drop()
assert(g.level == 1)
-- hold swaps once per piece
g = Game.new(2)
local first = g.piece.kind
g:hold_piece()
assert(g.hold == first and g.held)
local second = g.piece.kind
g:hold_piece()
assert(g.piece.kind == second and g.hold == first)
-- a stack to the top ends the game
g = Game.new(2)
for y = 0, 19 do for x = 0, 8 do g.board[y][x] = "Z" end end
g:spawn("O")
assert(g.state == "over")
-- the attract mode plays and scores without ending quickly
g = Game.new(4, true)
for _ = 1, 700 do g:step(1 / 60, {}) if g.state == "over" then break end end
assert(g.state == "play" and g.score > 0)
