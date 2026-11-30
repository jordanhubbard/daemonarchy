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

R14 now passes all 25 native assembly phases, the complete original runtime
image audit and read-only kernel filesystem inspection. A second physical host
independently verifies its complete compressed and uncompressed image and all
16 MiB of the pinned ESP. All 63 selected native evidence records match their
producer hashes, including all 1,079 regular product inputs.

The fresh native ARM VM campaign completes installation, boot, graphical login,
keyboard and pointer input, native browser rendering and the Qt package UI in
1,045.221 seconds. Every original test assertion and timeout is retained; source
hashes match before and after. An additional post-check verifies all seven
selected versions, records all 1,166 installed package rows and checks four
original core binary hashes and both repaired graphics payload hashes. Aquamarine and Hyprland package
file checks pass. All 24 QA evidence records are independently reopened and
hashed; six screenshots are retained and the browser/package UI captures were
visually inspected.

This new M5 allocation uses four CPUs, 3 GiB RAM, a 64 GiB total case cap and a
150 GiB free-space floor, requiring more than 214 GiB free at admission. It does
not change the earlier Puck allocation's 375 GiB floor or recorded results.

These are development results for the recorded engineering image. Physical
default desktop, Ethernet, native SD, input, boot-order persistence after
reflashing and full 1.6 acceptance remain separate work. The stick has not been
rewritten. The earlier physical fullscreen terminal result retains its original
source and package identities.
