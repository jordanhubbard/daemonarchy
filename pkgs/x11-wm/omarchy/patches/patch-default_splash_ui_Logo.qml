--- default/splash/ui/Logo.qml.orig
+++ default/splash/ui/Logo.qml
@@ -1,10 +1,10 @@
 import QtQuick
 import QtQuick.Shapes
 
-// The Omarchy wordmark from logo.svg, shaded into five horizontal bands from
-// the theme's accent to match the shutdown icon (omarchy-theme-set-splash-icon).
-// Two thirds of the SVG's size puts its 15-unit pixels on a 10px grid (81x19),
-// about the 800px width of Plymouth's logo.png.
+// Daemonarchy: the Daemonarchy mark (the horned A from daemonarchy-desktop's
+// mark.svg, 760x910) in place of the Omarchy wordmark, centred in the box the
+// callers give the wordmark (81x19) and shaded into the same five horizontal
+// bands from the theme's accent (omarchy-theme-set-splash-icon).
 Item {
   id: logo
 
@@ -13,10 +13,12 @@
   width: 810
   height: 190
 
-  readonly property string wordmarkPath: "M720 120h-15v15h-14.998v14.999l-60.002.001v15.002l90-.002v.002h.002l-.002 89.998h-15v15h-13v15h-17v-89.998h-45v90l-45-.002v-89.998h-14.998v-30h14.998v-15.002h-14.998v-30.001h14.998v-75h15v-14.997h15v-15.002h105.002zm-90-.001h45v-74.997h-45z M105 30.002h15v14.997h15v180.001h-15v15h-15v15.002h-75v-15.002h-15v-15h-15v-180.001h15v-14.997h15v-15.002h75zm-60 194.998h45v-179.998h-45z M300 15h60v15h15v14.999h15v180.001h-15v15h-15v15h-15l-.004-209.998h-44.994v-.002h-.002v210.002h-45v-210h-44.998v179.997h-.002v30.003h-15v-15.002h-15v-15h-14.998v-180.001h14.998v-14.999h15v-15h60v-15h45z M555 225h-15v15h-15v15h-15v-105.001l-44.998.001v105.002h-45.002v-105.002h-15v-30.001h15v-75h15.002v-14.997h15v-15.002h105zm-89.998-105.001h44.998v-74.997h-44.998z M885 75h-15v15h-15v15h-15v-59.998h-45v179.998h45v-59.998h15v14.997h15v15.001h15v30h-15v15h-15v15.002l-105-.002v-210.001h14.998v-14.997h15.002v-15.002h105z M960 119.999h45v-104.999h15v15h15v14.999h15v75.001h15v15h-15v90h-15v15h-15v15h-15v-105h-45v105.002l-45-.002v-105h-30v-15h15v-15.001h15v-75h15v-14.997h15v-15.002h15z M1125 119.999h45v-104.999h15v15h15v15h15v180h-15v15h-15v15.002l-75-.002v-15h-15v-15h-15v-45.001h15v-14.997-.002h30v60h45v-75h-90v-105.001h15v-14.997h15v-15.002h15z"
+  readonly property real markScale: height / 910
+  readonly property string hornsPath: "M 326,202 C 280,180 210,150 176,58 C 170,170 208,270 270,322 Z M 434,202 C 480,180 550,150 584,58 C 590,170 552,270 490,322 Z"
+  readonly property string markPath: "M 380,84 L 760,909 L 580,909 L 508,744 L 252,744 L 180,909 L 0,909 Z M 380,344 L 452,614 L 308,614 Z"
 
   // Same five-step lightness and saturation curve as omarchy-theme-set-splash-icon,
-  // mapped onto the wordmark's 19-row pixel grid (rows 0..4, 5..6, 7..10, 11..13, 14..18).
+  // mapped onto 19 rows of the box (rows 0..4, 5..6, 7..10, 11..13, 14..18).
   readonly property var bands: {
     const h = color.hslHue < 0 ? 0 : color.hslHue
     const l = color.hslLightness
@@ -44,18 +46,33 @@
       clip: true
 
       Shape {
+        x: (logo.width - 760 * logo.markScale) / 2
         y: -parent.y
-        width: logo.width
+        width: 760 * logo.markScale
         height: logo.height
+        preferredRendererType: Shape.CurveRenderer
+
+        // Two paths: the horns meet the A's edges, and one even-odd path
+        // would cut a hairline where they overlap.
+        ShapePath {
+          fillColor: modelData.color
+          strokeColor: "transparent"
+          fillRule: ShapePath.WindingFill
+          scale: Qt.size(logo.markScale, logo.markScale)
+
+          PathSvg {
+            path: logo.hornsPath
+          }
+        }
 
         ShapePath {
           fillColor: modelData.color
           strokeColor: "transparent"
           fillRule: ShapePath.OddEvenFill
-          scale: Qt.size(logo.width / 1215, logo.height / 285)
+          scale: Qt.size(logo.markScale, logo.markScale)
 
           PathSvg {
-            path: logo.wordmarkPath
+            path: logo.markPath
           }
         }
       }
