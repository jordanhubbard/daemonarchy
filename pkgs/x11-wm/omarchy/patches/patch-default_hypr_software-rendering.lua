--- default/hypr/software-rendering.lua.orig
+++ default/hypr/software-rendering.lua
@@ -11,3 +11,15 @@
 if o.software_rendering_defaults() then
   require("default.hypr.toggles.no-animations")
 end
+
+-- daemonarchy_graphics publishes this only after fixed EFI DRM validation.
+-- Keep the SDDM and user-session policy in sync; full redraw avoids scanout
+-- blanking when the software-rendered pointer moves on the Pi4 EFI display.
+local redraw_policy = io.open("/var/run/daemonarchy-graphics.full-redraw", "r")
+if redraw_policy then
+  local driver = redraw_policy:read("*a")
+  redraw_policy:close()
+  if driver == "efifb_drm\n" then
+    hl.config({ debug = { damage_tracking = 1 } })
+  end
+end
