# Architecture diagrams

The files here are the sources of the four diagrams in
`doc/doxygen/architecture/`:

| Source | Page | Shows |
|---|---|---|
| `overview.architecture.json` | `arch-overview.html` | the programs, the library and the path of one frame |
| `psymodel.dataflow.json` | `arch-psymodel.html` | the psychoacoustic model, with block switching |
| `quantize.workflow.json` | `arch-quantize.html` | quantization and bitrate control |
| `api.sequence.json` | `arch-api.html` | the order of the API calls |

Each page is a single HTML file that a web browser opens without a server.
The Doxygen documentation copies them into its output and links them.

The diagrams are drawn with Archify (https://github.com/tt-a1i/archify,
MIT license); the pages were made with version 2.17.0-dev.1.
`lame-style.mjs` gives them the colours of the LAME web site and adds
Archify's license to each page.

## Changing a diagram

Edit the JSON file, then render all four pages:

    sh maintainer/architecture/regenerate.sh <archify-dir> <git-checkout>

`<git-checkout>` is a git checkout of the LAME mirror whose top directory
holds `lame/`. The overview names a source file for each box, and Archify
reads these files at the revision in `overview.architecture.json`. Change
the revision when the files move. The script needs Node.js. It stops
without writing anything if a diagram fails Archify's checks.

Check the new pages in a browser before committing them. Archify's
`visual-check` command opens a page at four window sizes and writes its
screenshots beside the page, so run it on a copy outside the source tree:

    node <archify-dir>/bin/archify.mjs visual-check <copy>/arch-<name>.html
