# Working on LAME

This file is for contributors and the coding agents they work with. It
states the rules a patch is reviewed by and points to the files that
explain them. Read the linked files before you change the code they cover.
For an overview of the code, open the diagrams in
`doc/doxygen/architecture/` in a web browser.

LAME is developed in Subversion at SourceForge. A change reaches the
tree as a patch that the maintainer applies.

## What must not change

- **The ABI of libmp3lame.** A program built against an older release
  keeps working with a newer one. Add to the API only after asking. A
  documented behaviour may become stricter, for example an error return
  for an argument that makes no sense. See `STYLEGUIDE` and
  `doc/maintainer-abi.md`.
- **The MP3 output.** A change to libmp3lame that is not meant to change
  the sound must leave the output the same, byte for byte. Compare two
  builds with `test/lametest.py` (see `HACKING`). A change to comments
  alone needs no comparison. If the output changes on purpose, compare
  the perceptual quality (`doc/maintainer-quality.md`).
- **The interface itself.** Only `include/lame.h` is the API. Everything
  else in the tree may change.

## Threat model

- Input data is the trust boundary: WAV, AIFF and MP3 files, ID3 tags,
  and whatever arrives on stdin. Only a defect that input data can reach
  can be a security issue.
- A program that calls the API out of order, or with an argument no
  correct program passes, has a programming error. The library may stop
  with an assertion and promises nothing else (`include/lame.h`, file
  comment). This is not a security issue.
- The user's own command line and environment are not a trust boundary.
  The security scores in `doc/html/history.html` assume that LAME runs
  under a non-privileged account and that the command line is sanitized
  or restricted before it reaches LAME (see the notes of release 4.0).
- Corrupt input: the `lame` program encodes up to the damage, finishes
  the file, and exits with an error.
- Before you call a defect a vulnerability, show how input data reaches
  it. Name every place that writes the value, and say for each one whether
  it is input data, an argument of the calling program, or the user's own
  command line.

## Reporting a security issue

Do not open a public ticket for a defect that input data can reach.
Email it to the developers who committed to trunk in the last twelve
months: `svn log` lists them, and each one is reachable as
`<name>@users.sourceforge.net`. Include the input and the command line
that reach the defect.

## Multi-threading

For the thread-safety status see `HACKING` (THREADSAFE) and the
documentation of `lame_init()` in `libmp3lame/lame.c`.

Do not add locking, and do not describe a threading model in the
documentation, as part of a patch about something else.

## Code quality

- Follow `STYLEGUIDE`. Format only the lines you add or change, with
  `.clang-format`.
- A change adds no compiler warning with gcc, clang or MSVC. Fix what the
  warning points at; do not silence it. `doc/maintainer-analyze-msvc.md`
  describes the MSVC static analysis.
- A CPU feature (SSE2, AVX2, NEON, ...) gets one availability test and one
  runtime switch, the same on every platform. See the Doxygen page
  `doc/doxygen/vector-dispatch.dox`.
- No new dependency without asking.

## Tests

- `HACKING` (Testing) lists the tests and how to run them: `make check`
  for the unit tests, `test/clients` for the Windows components, and the
  checks in `doc/maintainer-*.md`.
- A fix comes with a test that fails without the fix.
- A component that is built is also tested. A new target needs its test
  in the same patch.
- A new file must reach the release tarball. `make dist` and
  `doc/maintainer-check-dist.md` check that.

## Documentation and changelog

- Every new function gets a Doxygen comment (`STYLEGUIDE`).
- `doc/html/history.html` gets an entry only when a released version was
  affected and a user sees a difference. Describe the new behaviour and
  what the user gains.
- A new command-line option is documented as `HACKING` (Adding new
  options) describes.

## Submitting a patch

- Upload the patch to the patch tracker:
  <https://sourceforge.net/p/lame/patches/>. Report a bug that comes
  without a patch at <https://sourceforge.net/p/lame/bugs/>. A security
  issue goes by email instead (see Reporting a security issue).
- Send a unified diff against the current trunk, one topic per patch.
  Formatting changes go in a patch of their own.
- The commit message says what changed and why, in short, plain
  sentences. It does not walk through the diff.
- We suggest that you name the coding agent and the model that helped
  with the patch.

## Reporting what you did

- Say which tests ran, on which platform and with which compiler.
- Call a check passed only if it could have failed. A test that compares
  nothing passes without telling you anything.
- Say what you could not run.

## Please do not

- reformat code you did not change;
- change the API or the MP3 output as a side effect;
- copy text from the ISO MPEG audio standards into the tree.
