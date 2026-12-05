-- Daemonarchy live desktop: Hyprland, a terminal and the graphical installer.
-- This is deliberately not Omarchy's full desktop, which is installed later.
local installer = "/usr/local/libexec/daemonarchy-installer/live-installer"

hl.monitor({ output = "", mode = "preferred", position = "auto", scale = "auto" })

hl.config({
  input = {
    kb_layout = "us",
    follow_mouse = 1,
  },
  general = {
    gaps_in = 4,
    gaps_out = 8,
    border_size = 2,
  },
  misc = {
    disable_hyprland_logo = true,
    disable_splash_rendering = true,
  },
})

-- EFI firmware scanout uses CPU rendering. Partial redraw currently produces
-- blank frames on Pi4; redraw the whole monitor until that path is repaired.
-- live-gpu sets this marker only after validating the efifb_drm display.
-- Prepared in RAM by the keyboard/localization-only live setup.
local setup = "/var/run/daemonarchy-live/keyboard.lua"
local input_config = io.open(setup, "r")
if input_config then
  input_config:close()
  dofile(setup)
end

if os.getenv("DAEMONARCHY_EFIFB_DRM") == "1" then
  hl.config({ debug = { damage_tracking = 1 } })
end

hl.bind("SUPER + RETURN", hl.dsp.exec_cmd("foot"))
hl.bind("SUPER + I", hl.dsp.exec_cmd(installer))
hl.bind("SUPER + Q", hl.dsp.window.close())
hl.bind("SUPER + W", hl.dsp.window.close())

hl.on("hyprland.start", function()
  -- Live mode enters the desktop directly. Installation is explicit (Super+I).
  hl.exec_cmd("/usr/local/libexec/daemonarchy-installer/sound chime greeting")
end)
