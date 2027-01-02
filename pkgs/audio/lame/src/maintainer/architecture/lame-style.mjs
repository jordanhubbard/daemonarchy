// Restyle a diagram that Archify rendered in the colours of the LAME web
// site (webpages/styles/lame.css: white page, Verdana, menu blue #17529D,
// link rule green #ABD74C, hover green #82A439, release box #CFF57C), and
// add Archify's license, which covers the viewer code in the page.
//
// usage: node lame-style.mjs <rendered.html> <styled.html> <archify-dir>
//
// The rendered file is not changed. The styled copy adds one <style> block
// that overrides the variables of Archify's classic preset, and one comment
// with the text of <archify-dir>/LICENSE. Label text in the drawing keeps the
// bundled monospace font, because Archify sized every label with it.
import { readFileSync, writeFileSync, renameSync } from 'node:fs';
import { join } from 'node:path';

const [src, dst, archify] = process.argv.slice(2);
if (!src || !dst || !archify) {
  console.error('usage: node lame-style.mjs <rendered.html> <styled.html> <archify-dir>');
  process.exit(2);
}

const license = readFileSync(join(archify, 'LICENSE'), 'utf8').trim();
if (!license.startsWith('MIT License') || license.includes('--')) {
  console.error(`${archify}/LICENSE is not the MIT license text this script expects`);
  process.exit(1);
}

const css = `
  <style id="lame-site-theme">
    [data-preset="classic"][data-theme="light"] {
      --bg: #ffffff;
      --grid: #eef3e2;
      --text: #000000;
      --text-muted: #3d4a5c;
      --text-faint: #56657a;
      --panel: #ffffff;
      --panel-border: #abd74c;
      --lane-fill: rgba(207, 245, 124, 0.12);
      --lane-stroke: #82a439;
      --arrow: #7b8794;
      --arrow-emphasis: #17529d;
      --frontend-fill:   rgba(23, 82, 157, 0.10);
      --frontend-stroke: #17529d;
      --backend-fill:    rgba(207, 245, 124, 0.45);
      --backend-stroke:  #5f7d22;
      --database-fill:   rgba(171, 215, 76, 0.22);
      --database-stroke: #17529d;
      --external-fill:   rgba(192, 192, 192, 0.18);
      --external-stroke: #808080;
      --cloud-stroke:    #5f7d22;
      --messagebus-stroke: #17529d;
      --region-fill:     rgba(207, 245, 124, 0.14);
      --toolbar-bg:      rgba(255, 255, 255, 0.95);
      --toolbar-border:  #abd74c;
      --toolbar-text:    #17529d;
      --toolbar-hover:   #cff57c;
      --toolbar-menu-bg: #ffffff;
    }
    [data-preset="classic"][data-theme="dark"] {
      --bg: #0c1f3a;
      --grid: #17335a;
      --text: #ffffff;
      --text-muted: #b8c7dc;
      --text-faint: #9fb3cf;
      --panel: rgba(23, 82, 157, 0.18);
      --panel-border: #2c5d99;
      --lane-fill: rgba(171, 215, 76, 0.06);
      --lane-stroke: #82a439;
      --arrow: #8aa0bd;
      --arrow-emphasis: #abd74c;
      --mask: #0c1f3a;
      --frontend-fill:   rgba(23, 82, 157, 0.55);
      --frontend-stroke: #7fb0ec;
      --backend-fill:    rgba(130, 164, 57, 0.28);
      --backend-stroke:  #abd74c;
      --database-fill:   rgba(207, 245, 124, 0.14);
      --database-stroke: #cff57c;
      --external-fill:   rgba(128, 128, 128, 0.22);
      --external-stroke: #c0c0c0;
      --cloud-stroke:    #abd74c;
      --messagebus-stroke: #7fb0ec;
      --region-fill:     rgba(171, 215, 76, 0.06);
      --toolbar-bg:      rgba(12, 31, 58, 0.92);
      --toolbar-border:  #2c5d99;
      --toolbar-text:    #ffffff;
      --toolbar-hover:   #17529d;
      --toolbar-menu-bg: #0c1f3a;
    }
    html[data-preset="classic"] .c-region { fill: var(--region-fill); }
    html[data-preset="classic"] .header,
    html[data-preset="classic"] .header *,
    html[data-preset="classic"] .cards,
    html[data-preset="classic"] .cards * {
      font-family: Verdana, Arial, Helvetica, sans-serif !important;
    }
    html[data-preset="classic"] h1 {
      color: var(--arrow-emphasis);
      border-bottom: 2px solid #abd74c;
      padding-bottom: 0.2rem;
    }
  </style>
`;

const notice = `
  <!--
  The viewer code in this page is from Archify, https://github.com/tt-a1i/archify

${license}
  -->
`;

const html = readFileSync(src, 'utf8');
const at = html.indexOf('</head>');
if (at < 0 || html.includes('id="lame-site-theme"')) {
  console.error(`${src}: no </head>, or the page is already styled`);
  process.exit(1);
}
const out = html.slice(0, at) + notice + css + html.slice(at);
const tmp = dst + '.tmp';
writeFileSync(tmp, out, 'utf8');
renameSync(tmp, dst);
console.log(`wrote ${dst}`);
