--- shell/plugins/services/system-update/BarWidget.qml.orig
+++ shell/plugins/services/system-update/BarWidget.qml
@@ -1,4 +1,5 @@
 import QtQuick
+import Quickshell
 import qs.Commons
 import qs.Ui
 
@@ -23,7 +24,7 @@
     bar: root.bar
     text: "\uf021"
     slotSize: Style.bar.statusSlot
-    tooltipText: I18n.t("bar.pendingUpdates")
+    tooltipText: I18n.t("bar.pendingUpdates").replace(/Omarchy/g, Quickshell.env("OMARCHY_DISTRIBUTION_NAME") || "Omarchy")
     onPressed: root.runUpdate()
   }
 }
