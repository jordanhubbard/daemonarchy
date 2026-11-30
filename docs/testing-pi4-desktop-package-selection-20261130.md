# Pi4 image desktop package selection, November 30

R13's original ARM VM installation, boot and graphical desktop checks passed.
An additional selection audit nevertheless found Aquamarine 0.15.1_2 installed
instead of the image's 0.15.1_4 repair. R13 remains withheld from USB delivery.

Native read-only inspection confirmed both the prepared repository and the
actual image advertise Aquamarine 0.15.1_4 and Hyprland 0.56.2_3. Their complete
catalogue bytes match. Regenerating that catalogue again would not repair the
observed dependency selection.

With fresh private pkg databases and the image's original signed dependency
feed and mirror shards, `pkg install -n -y daemonarchy` reproduces selection of
Aquamarine 0.15.1_2 from the dependency feed and Hyprland 0.56.2_3 from the image.
Adding the exact image versions as transaction roots selects both repaired
packages from the image. Repository priority alone does not enforce this pair.

The installer now reads each archive's native package name, version and ABI
before disk writes. It rejects missing, duplicate, symlinked, mismatched and
wrong-architecture inputs, explicitly requests both image versions throughout
planning, fetching and installation, then verifies the installed versions and
package file checksums. Other archives sharing the Hyprland filename prefix
remain separate packages.

The policy controls and original GPU selection, graphics startup and live
desktop tests pass. A native aarch64 case admits the actual image archives,
resolves the repaired pair through the original signed repositories and refuses
the differently versioned installed SDK. The provider database is unchanged.
Earlier incomplete inspection and harness attempts remain retained.

The [scoped development record](../verification/pi4-desktop-package-selection-20261130.json)
binds the tested source and image identities; it is not a canonical lifecycle receipt.

These are development results. A rebuilt R14 image, complete installation with
the new installed-package checks, physical default desktop, Ethernet, native SD,
input, boot-order persistence and full 1.6 acceptance remain separate work. The
earlier physical fullscreen terminal result retains its original source and
package identities.
