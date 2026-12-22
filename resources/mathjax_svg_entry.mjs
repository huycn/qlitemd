// Bundle entry for MathJax TeX to SVG, without a DOM.
//
// The result, mathjax-svg.min.js next to this file, is in the repository. It is
// plain JS and the same on Windows and Linux (their SVG output was found to be
// byte-identical). qjsc compiles it to bytecode at build time (see
// src/mdhtml/CMakeLists.txt), so node is not needed normally. Rerun this only
// to upgrade MathJax; node package versions are pinned below:
//
//   npm install mathjax-full@3.2.2 esbuild@0.28.2
//   <NPM_DIR>/node_modules/.bin/esbuild resources/mathjax_svg_entry.mjs \
//     --bundle --minify --format=iife \
//     --alias:mathjax-full=<NPM_DIR>/node_modules/mathjax-full \
//     --define:process.env.NODE_ENV='"production"' \
//     --define:PACKAGE_VERSION='"3.2.2"' --outfile=mathjax-svg.min.js
//
// Both --define options are required: mathjax-full's version check uses
// eval("require") to read package.json, and QuickJS has no require.
//
// Compare the md5 after a rebuild: 9a676c5d67ddf8818b9d9e8999c12e7d (1618069
// bytes, confirmed to match).
//
// About the entry itself:
// - It builds from the js/ sources, not the es5/ component bundles, which are
//   meant for browsers and use window and document.
// - liteAdaptor is a minimal DOM in plain JS, made for node and embedded use.
// - fontCache:'none' puts the glyph definitions in every SVG. With 'global'
//   they are only in the first one, and later ones miss glyphs when rendered
//   alone.
// - It is attached to globalThis.MathJaxAdapter; the host calls convert() after
//   JS_Eval.
import { mathjax } from 'mathjax-full/js/mathjax.js';
import { TeX } from 'mathjax-full/js/input/tex.js';
import { SVG } from 'mathjax-full/js/output/svg.js';
import { liteAdaptor } from 'mathjax-full/js/adaptors/liteAdaptor.js';
import { RegisterHTMLHandler } from 'mathjax-full/js/handlers/html.js';

const adaptor = liteAdaptor();
RegisterHTMLHandler(adaptor);
const tex = new TeX();
const svg = new SVG({ fontCache: 'none' });
const doc = mathjax.document('', { InputJax: tex, OutputJax: svg });

globalThis.MathJaxAdapter = {
  // Returns an <svg> string that renders on its own; display=true uses display
  // style.
  convert: function (texCode, display) {
    const node = doc.convert(texCode, {
      display: !!display,
      em: 16,
      ex: 8,
      containerWidth: 1280,
    });
    return adaptor.outerHTML(node);
  },
};
