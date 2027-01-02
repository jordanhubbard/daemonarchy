--- default/hypr/helpers.lua.orig
+++ default/hypr/helpers.lua
@@ -346,6 +346,25 @@
 -- omarchy-hyprland-software-rendering marks it once Hyprland is up, and the user
 -- hasn't turned animations back on there with omarchy-toggle-animations.
 function o.software_rendering_defaults()
+  if file_exists(paths.home .. "/.local/state/omarchy/toggles/animations-without-gpu") then
+    return false
+  end
+
+  -- daemonarchy_graphics writes this at boot, before anyone logs in, when the
+  -- only display is a fixed EFI framebuffer with no GPU (the Raspberry Pis).
+  -- Such a session always renders on the CPU, so take the lighter look from
+  -- the first config load. Waiting for omarchy-hyprland-software-rendering's
+  -- marker and reload lets the shell start with animations on; it then keeps
+  -- every frame redrawn in software, and a Pi 4 overheats and shuts down.
+  local graphics = io.open("/var/run/daemonarchy-graphics.full-redraw", "r")
+  if graphics then
+    local driver = graphics:read("*a")
+    graphics:close()
+    if driver == "efifb_drm\n" then
+      return true
+    end
+  end
+
   local runtime = os.getenv("XDG_RUNTIME_DIR")
   local signature = os.getenv("HYPRLAND_INSTANCE_SIGNATURE")
   if not runtime or runtime == "" or not signature or signature == "" then
@@ -353,7 +372,6 @@
   end
 
   return file_exists(runtime .. "/hypr/" .. signature .. "/omarchy-software-rendering")
-    and not file_exists(paths.home .. "/.local/state/omarchy/toggles/animations-without-gpu")
 end
 
 -- What makes apps float on their own account, so a floating workspace can
