# Omabooth

Qt 6 camera booth with nine live effects, single-photo capture, four-pose
strips and a saved-photo tray. Photos go to `Pictures/Omabooth`, or the
directory selected by `OMABOOTH_PICTURES_DIR`.

The product package is `//pkgs/multimedia/omabooth:omabooth`. On a FreeBSD
build worker:

```sh
bazel build --config=freebsd //pkgs/multimedia/omabooth:omabooth
```

For a standalone development build, install Qt 6 Base, Declarative (including
Quick Controls) and Multimedia, then build outside the source tree:

```sh
mkdir /tmp/omabooth-build
cd /tmp/omabooth-build
qmake6 /path/to/daemonarchy/pkgs/multimedia/omabooth/src/omabooth.pro
gmake -j4
```

Run `omabooth` for the camera, or `omabooth --demo` for the animated stage.
On macOS the standalone executable is `omabooth.app/Contents/MacOS/omabooth`.
`--showcase-dir DIR` renders the stage, effects matrix and photo strip into
PNG files, and returns a nonzero exit status if output cannot be written.

## Application checks

The backend tests use temporary photo directories and the demo generator:

```sh
mkdir /tmp/omabooth-tests
cd /tmp/omabooth-tests
qmake6 /path/to/daemonarchy/pkgs/multimedia/omabooth/tests/backend.pro
gmake -j4
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./omabooth_backend_test
qmake6 /path/to/daemonarchy/pkgs/multimedia/omabooth/tests/showcase.pro
gmake -j4
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./omabooth_showcase_test /path/to/omabooth
```

On a host with a real camera, test the application's FFmpeg capture path:

```sh
QT_QPA_PLATFORM=offscreen QT_MEDIA_BACKEND=ffmpeg OMABOOTH_TEST_CAMERA=1 ./omabooth_backend_test realCamera
```

This opt-in test requires five actual `QVideoSink` frames, compares the saved
single photo with the last camera frame, and captures a four-pose strip. It
fails if the camera cannot stream; synthetic fallback frames cannot pass it.
Its images stay in a temporary directory that the test removes.

The showcase test runs the actual application and QML UI, checks that the
rendered PNG files contain image data, checks both saved captures and verifies
the failure exit status for an unwritable output destination.

These demo checks do not qualify camera hardware. FreeBSD acceptance also
requires building the product package and the changed PipeWire/libudev and
kernel drivers, starting the application in a graphical session, selecting a
real camera, observing live frames and saving both photo modes. For an Apple
T2 camera, run on that hardware with the matching Apple BCE and uvideo modules.
The desktop account must belong to `video` and have access to the camera node.

The [2026-12-25 FreeBSD verification](../../../verification/omabooth-freebsd-20261225.json)
passes the standalone build, demo application tests and Hyprland rendering, but
the opt-in real-camera test fails. Direct V4L2 negotiation succeeds while the
stream produces no frames. Demo output is not evidence of working T2 capture.
