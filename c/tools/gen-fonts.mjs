/*
 * gen-fonts.mjs - writes the fonts of src/fonts as two C files.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   c/src/font_tdv2200.c  FontTDV2200.ts, 1018 ROM glyphs and the two drawn ones
 *   c/src/font_vt100.c    FontVT100.ts, 128 glyphs
 *
 * Run from anywhere: node c/tools/gen-fonts.mjs [--check]
 * --check writes nothing and ends with status 1 when a file differs from what would be written.
 * Needs the esbuild package of this repository (npm install).
 */
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath } from 'url';
import { createRequire } from 'module';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const require = createRequire(join(root, 'package.json'));
const esbuild = require('esbuild');

const built = await esbuild.build({
  stdin: {
    contents: "export * from './src/fonts/FontTDV2200'; export * from './src/fonts/FontVT100';",
    resolveDir: root, loader: 'ts',
  },
  bundle: true, write: false, format: 'esm', target: 'es2020',
});
const ts = await import('data:text/javascript;base64,' +
  Buffer.from(built.outputFiles[0].text).toString('base64'));

/** The rows of a glyph that are drawn; a row of more than 8 pixels or ink below them is a fault. */
function rowsOf(bits, height, what) {
  const all = [...bits];
  if (all.some((row) => row > 0xFF) || all.slice(height).some((row) => row !== 0)) {
    throw new Error(`${what}: does not fit in 8 x ${height}`);
  }
  return all.slice(0, height);
}

function source(name, text, table, size, glyphs) {
  let out = `/*
 * ${name} - ${text}
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Written by c/tools/gen-fonts.mjs; not edited by hand. One byte a row, the left pixel is bit 7.
 */
#include "font_internal.h"

// clang-format off
const uint8_t ${table}[${size}] =
{
`;
  glyphs.forEach((rows, index) => {
    const bytes = rows.map((row) => '0x' + row.toString(16).toUpperCase().padStart(2, '0'));
    out += `    {${bytes.join(', ')}}, /* ${index} */\n`;
  });
  return out + '};\n// clang-format on\n';
}

const tdv = new ts.FontTDV2200();
const tdvRom = [];
for (let i = 0; i * tdv.height < tdv.glyphs.length; i++) {
  tdvRom.push(rowsOf(tdv.glyphs.slice(i * tdv.height, (i + 1) * tdv.height), tdv.heightToUse,
    `TDV2200 glyph ${i}`));
}
const drawn = [[0x5C, 6], [0x7E, 7]].map(([code, set]) =>
  rowsOf(tdv.getFontBits(code, set), tdv.heightToUse, 'TDV2200 drawn glyph'));
const vt = new ts.FontVT100();
const vtRom = [];
for (let i = 0; i * vt.height < vt.glyphs.length; i++) {
  vtRom.push(rowsOf(vt.glyphs.slice(i * vt.height, (i + 1) * vt.height), vt.heightToUse,
    `VT100 glyph ${i}`));
}

const files = [
  ['font_tdv2200.c', source('font_tdv2200.c',
    'the character ROM of the TDV 2200, then O with dots and sharp s, which it lacks.',
    'g_rt_font_tdv2200', 'RT_TDV_GLYPHS][RT_TDV_HEIGHT', [...tdvRom, ...drawn])],
  ['font_vt100.c', source('font_vt100.c', 'the character ROM of the VT100.',
    'g_rt_font_vt100', 'RT_VT_GLYPHS][RT_VT_HEIGHT', vtRom)],
];
let status = 0;
for (const [name, text] of files) {
  const path = join(root, 'c', 'src', name);
  if (!process.argv.includes('--check')) {
    writeFileSync(path, text);
    continue;
  }
  let now = '';
  try { now = readFileSync(path, 'utf8'); } catch { /* a missing file differs */ }
  if (now !== text) {
    console.error(`c/src/${name} differs from what gen-fonts.mjs writes`);
    status = 1;
  }
}
process.exit(status);
