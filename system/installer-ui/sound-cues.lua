-- Installer sound cues, synthesized from oscillators and noise: no sample files, nothing with an outside licence.
-- Loaded by the sound player (system/installer-ui). Primitives from the host: pitch(name), tone(freq, seconds, opts),
-- bell(freq, seconds, volume), noise(seconds, volume, low, high, seed, decay). A cue is function(step) returning a
-- Buffer: add layers with b:add(start_seconds, samples). Cues follow real installer events; no sound implies progress.

local function Buffer(seconds)
  local b = { seconds = seconds, layers = {} }
  function b:add(start, samples) self.layers[#self.layers + 1] = { start, samples }; return self end
  return b
end

local cues = {}

function cues.boot()
  local b = Buffer(2.3)
  for i, name in ipairs({ "D3", "A3", "D4", "F#4", "A4" }) do
    local at = (i - 1) * 0.035
    b:add(at, tone(pitch(name), 2.0, { wave = "triangle", volume = 0.16, attack = 0.03, release = 0.4, decay = true, curve = 2.2 }))
    b:add(at, tone(pitch(name) * 1.003, 2.0, { wave = "sine", volume = 0.10, attack = 0.05, release = 0.4, decay = true, curve = 2.0 }))
  end
  b:add(0.18, bell(pitch("D6"), 1.8, 0.22))
  b:add(0.32, bell(pitch("A6"), 1.4, 0.10))
  for i, name in ipairs({ "D6", "F#6", "A6", "D7" }) do
    b:add(0.55 + (i - 1) * 0.06, tone(pitch(name), 0.25, { wave = "sine", volume = 0.05, release = 0.15, decay = true }))
  end
  return b
end

function cues.fanfare()
  local b = Buffer(2.4)
  local lead = { { "A4", 0.0, 0.12 }, { "D5", 0.12, 0.12 }, { "F#5", 0.24, 0.12 }, { "A5", 0.36, 0.40 },
                 { "F#5", 0.80, 0.12 }, { "A5", 0.92, 0.12 }, { "D6", 1.04, 0.95 } }
  for _, n in ipairs(lead) do
    local name, start, length = n[1], n[2], n[3]
    b:add(start, tone(pitch(name), length, { wave = "square", volume = 0.16, duty = 0.25, release = 0.05,
                                             vibrato = length > 0.5 and 0.006 or 0.0 }))
    b:add(start, tone(pitch(name) / 2 ^ (4 / 12), length, { wave = "square", volume = 0.07, duty = 0.5, release = 0.05 }))
  end
  for _, n in ipairs({ { "D3", 0.0, 0.34 }, { "A2", 0.36, 0.42 }, { "D3", 0.80, 0.22 }, { "D3", 1.04, 0.95 } }) do
    b:add(n[2], tone(pitch(n[1]), n[3], { wave = "triangle", volume = 0.28, release = 0.06 }))
  end
  for _, start in ipairs({ 0.36, 1.04 }) do b:add(start, noise(0.18, 0.18, 3000, 9000)) end
  for i, name in ipairs({ "D6", "F#6", "A6", "D7", "A6", "D7", "F#7" }) do
    b:add(1.15 + (i - 1) * 0.07, tone(pitch(name), 0.18, { wave = "square", volume = 0.035, duty = 0.125, decay = true }))
  end
  b:add(1.04, bell(pitch("D7"), 1.2, 0.08))
  return b
end

function cues.error()
  local b = Buffer(1.6)
  for i, n in ipairs({ { "B3", 0.28 }, { "A#3", 0.28 }, { "A3", 0.28 } }) do
    b:add((i - 1) * 0.30, tone(pitch(n[1]), n[2], { wave = "square", volume = 0.14, duty = 0.4, release = 0.06 }))
  end
  b:add(0.90, tone(pitch("G#3"), 0.65, { wave = "square", volume = 0.14, duty = 0.4, slide = pitch("F#3"), vibrato = 0.02, release = 0.2 }))
  return b
end

function cues.warn()
  local b = Buffer(1.0)
  for i = 0, 2 do
    b:add(i * 0.30, tone(660, 0.14, { wave = "square", volume = 0.13, duty = 0.3, release = 0.02 }))
    b:add(i * 0.30 + 0.15, tone(523, 0.14, { wave = "square", volume = 0.13, duty = 0.3, release = 0.02 }))
  end
  return b
end

function cues.commit()
  local b = Buffer(1.0)
  b:add(0, tone(70, 0.3, { wave = "sine", volume = 0.55, slide = 38, decay = true, release = 0.05 }))
  b:add(0, noise(0.12, 0.25, 900, 200))
  b:add(0.12, tone(180, 0.7, { wave = "square", volume = 0.07, duty = 0.25, slide = 1400, release = 0.25 }))
  b:add(0.12, noise(0.75, 0.10, 400, 6000, 7, false))
  return b
end

function cues.stage()
  local b = Buffer(0.4)
  for i, name in ipairs({ "E5", "G#5", "B5", "E6" }) do
    b:add((i - 1) * 0.045, tone(pitch(name), i < 4 and 0.09 or 0.2, { wave = "square", volume = 0.10, duty = 0.25, release = 0.04, decay = i == 4 }))
  end
  return b
end

function cues.stage_done()
  local b = Buffer(0.8)
  b:add(0, bell(pitch("B5"), 0.6, 0.22))
  b:add(0.09, bell(pitch("E6"), 0.7, 0.22))
  return b
end

function cues.milestone()
  local b = Buffer(0.6)
  for i, name in ipairs({ "D5", "F#5", "A5" }) do
    b:add((i - 1) * 0.06, tone(pitch(name), 0.07, { wave = "square", volume = 0.10, duty = 0.125 }))
  end
  b:add(0.18, tone(pitch("D6"), 0.3, { wave = "square", volume = 0.10, duty = 0.125, decay = true, vibrato = 0.01 }))
  return b
end

function cues.net_ok()
  local b = Buffer(0.4)
  b:add(0, tone(pitch("C6"), 0.12, { wave = "sine", volume = 0.22, decay = true }))
  b:add(0.08, tone(pitch("G6"), 0.25, { wave = "sine", volume = 0.22, decay = true }))
  return b
end

function cues.net_fail()
  local b = Buffer(0.5)
  b:add(0, tone(pitch("E5"), 0.16, { wave = "square", volume = 0.10, duty = 0.5 }))
  b:add(0.17, tone(pitch("A#4"), 0.28, { wave = "square", volume = 0.10, duty = 0.5, slide = pitch("A4"), release = 0.1 }))
  return b
end

function cues.whoosh()
  local b = Buffer(0.4)
  b:add(0, noise(0.38, 0.22, 300, 5000, 7, false))
  b:add(0, tone(220, 0.38, { wave = "sine", volume = 0.04, slide = 880, release = 0.15 }))
  return b
end

function cues.click()
  return Buffer(0.03):add(0, tone(2200, 0.018, { wave = "square", volume = 0.06, duty = 0.5, decay = true, release = 0.005 }))
end

function cues.select()
  local b = Buffer(0.12)
  b:add(0, tone(pitch("A5"), 0.035, { wave = "square", volume = 0.08, duty = 0.25 }))
  b:add(0.04, tone(pitch("E6"), 0.06, { wave = "square", volume = 0.08, duty = 0.25, decay = true }))
  return b
end

function cues.greeting()
  local b = Buffer(2.0)
  for i, name in ipairs({ "D4", "F#4", "A4", "D5", "F#5", "A5", "D6" }) do b:add((i - 1) * 0.07, bell(pitch(name), 1.3, 0.13)) end
  b:add(0, tone(pitch("D3"), 1.6, { wave = "triangle", volume = 0.14, attack = 0.08, release = 0.5, decay = true }))
  return b
end

function cues.volume()
  return Buffer(0.12):add(0, tone(880, 0.09, { wave = "sine", volume = 0.25, release = 0.03 }))
end

function cues.attract() -- a soft two-note "still here" for genuine waits
  local b = Buffer(0.6)
  b:add(0, tone(pitch("A4"), 0.18, { wave = "triangle", volume = 0.12, decay = true }))
  b:add(0.2, tone(pitch("D5"), 0.3, { wave = "triangle", volume = 0.12, decay = true }))
  return b
end

local PENTATONIC = { "D", "E", "F#", "A", "B" }
function cues.tick(step) -- the ticker blip walks a pentatonic scale with the package count
  step = math.floor(step or 0) % 15
  local name = PENTATONIC[step % 5 + 1] .. tostring(5 + step // 5)
  return Buffer(0.06):add(0, tone(pitch(name), 0.045, { wave = "square", volume = 0.06, duty = 0.125, decay = true, release = 0.01 }))
end

-- Game cues (daemonarchy-games): original, generated, short, and never in quiet mode.
function cues.game_laser()
  return Buffer(0.14):add(0, tone(pitch("A6"), 0.12, { wave = "square", volume = 0.07, duty = 0.25, decay = true, slide = pitch("A4"), release = 0.02 }))
end
function cues.game_hit()
  local b = Buffer(0.25)
  b:add(0, noise(0.2, 0.16, 200, 2500))
  b:add(0, tone(pitch("E3"), 0.22, { wave = "square", volume = 0.10, decay = true, slide = pitch("A2") }))
  return b
end
function cues.game_explode()
  local b = Buffer(0.45)
  b:add(0, noise(0.42, 0.22, 100, 3000))
  b:add(0, tone(pitch("A2"), 0.4, { wave = "triangle", volume = 0.15, decay = true, slide = pitch("A1") }))
  return b
end
function cues.game_bounce()
  return Buffer(0.08):add(0, tone(pitch("E5"), 0.06, { wave = "triangle", volume = 0.12, decay = true, release = 0.01 }))
end
function cues.game_pickup()
  local b = Buffer(0.2)
  b:add(0, tone(pitch("C6"), 0.06, { wave = "square", volume = 0.07, duty = 0.25, decay = true }))
  b:add(0.06, tone(pitch("G6"), 0.1, { wave = "square", volume = 0.07, duty = 0.25, decay = true }))
  return b
end
function cues.game_levelup()
  local b = Buffer(0.5)
  for i, name in ipairs({ "C5", "E5", "G5", "C6" }) do
    b:add((i - 1) * 0.08, tone(pitch(name), 0.12, { wave = "square", volume = 0.07, duty = 0.25, decay = true }))
  end
  return b
end
function cues.game_gameover()
  local b = Buffer(0.9)
  for i, name in ipairs({ "E4", "C4", "A3" }) do
    b:add((i - 1) * 0.2, tone(pitch(name), 0.28, { wave = "triangle", volume = 0.13, decay = true }))
  end
  return b
end
function cues.game_win()
  local b = Buffer(0.7)
  for i, name in ipairs({ "G5", "C6", "E6", "G6" }) do
    b:add((i - 1) * 0.1, tone(pitch(name), 0.25, { wave = "square", volume = 0.07, duty = 0.25, decay = true }))
  end
  return b
end

return {
  cues = cues,
  descriptions = {
    boot = "boot chime: the installer has started on this console",
    stage = "an install stage started (installer @@phase/@@step marker)",
    stage_done = "an install stage finished",
    tick = "pkg reported a package; pitch follows the package count",
    milestone = "every 50 packages pkg reports",
    net_ok = "a network check passed (adapter, DHCP, DNS, clock, firmware)",
    net_fail = "a network check failed",
    warn = "disk commit warning before anything is erased",
    commit = "the operator confirmed the disk change; the install starts",
    error = "the installer reported failure",
    fanfare = "the installer reported success",
    whoosh = "screen transition in the configurator",
    select = "a choice was made",
    click = "key feedback",
    greeting = "first boot of the installed system and the live desktop greeting",
    volume = "volume or mute feedback",
    attract = "a genuine wait: no new progress report for a while",
    game_laser = "a game: a shot",
    game_hit = "a game: a hit on the player",
    game_explode = "a game: something destroyed",
    game_bounce = "a game: a bounce",
    game_pickup = "a game: food or a bonus",
    game_levelup = "a game: the next level",
    game_gameover = "a game: the game is over",
    game_win = "a game: a perfect game",
  },
}
