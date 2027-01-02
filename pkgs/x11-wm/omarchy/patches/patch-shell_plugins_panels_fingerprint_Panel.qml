--- shell/plugins/panels/fingerprint/Panel.qml.orig
+++ shell/plugins/panels/fingerprint/Panel.qml
@@ -78,7 +78,7 @@
       } else {
         // What the commands said, at the end, where the error is.
         Quickshell.execDetached(["setsid", "uwsm-app", "--", "xdg-terminal-exec", "--app-id=org.omarchy.terminal",
-          "--title=Omarchy", "-e", "less", "+G", logPath])
+          "--title=" + (Quickshell.env("OMARCHY_DISTRIBUTION_NAME") || "Daemonarchy"), "-e", "less", "+G", logPath])
       }
       // Dismissing resets the failure this handler is answering, so let the
       // change settle first.
