# Daemonarchy newcomer tutorial movie

A narrated walkthrough for a complete newcomer: what Daemonarchy is, how to get,
verify and write the image and install it, the first login and the desktop,
updates and rollback with generations, and for developers the Daemonarchy way
of building from one source tree. It follows the `literate-ai/video-course@1`
format of `litai video`.

- [`course.json`](course.json): the editable source. Edit this, not the video.
- [NARRATIVE.md](NARRATIVE.md): the script, with the source of each scene's claims.
- [EVIDENCE.md](EVIDENCE.md): where the facts come from and what is not claimed.
- `assets/`: screenshots copied from [`../images/`](../images/).

Imp (a small daemon) guides and Robin (a newcomer) asks. Displayed commands are
inert text; `litai video` never runs them.

The handbook in [`../handbook/`](../handbook/README.md) is the reference for
the behaviour the movie describes.

## Rebuild

Needs `ffmpeg`, `ffprobe`, `magick` (ImageMagick 7), a TrueType font file, and either `espeak-ng` or an `audio` file for every dialogue turn.

```sh
litai video plan docs/tutorial/course.json
litai video build docs/tutorial/course.json --output _build/videos \
  --font /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf --narration espeak
litai video verify _build/videos/<course-dir>/video-result.json \
  --manifest docs/tutorial/course.json
```

The `voice` fields in the manifest are espeak-ng voices. Recorded audio on each
turn (`audio`) is the preferred narration. See Literate AI's
instructional-video guide for the backends. A person must listen to the speech
and check the frames before the film is published.
