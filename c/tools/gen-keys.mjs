/*
 * gen-keys.mjs - writes two C files from the TypeScript keyboard in src/keyboard.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   c/src/keys_labels.c      the key labels per national layout
 *   c/tests/keys_expected.h  what the TypeScript code answers, for c/tests/test_keys.c
 *
 * Run from anywhere: node c/tools/gen-keys.mjs [--check]
 * --check writes nothing and ends with status 1 when a file differs from what would be written.
 * Needs the esbuild and happy-dom packages of this repository (npm install).
 */
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath, pathToFileURL } from 'url';
import { createRequire } from 'module';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const require = createRequire(join(root, 'package.json'));
const esbuild = require('esbuild');
const { Window } = await import(
  pathToFileURL(join(root, 'node_modules', 'happy-dom', 'lib', 'index.js')).href);

const window = new Window();
globalThis.document = window.document;
globalThis.KeyboardEvent = window.KeyboardEvent;

const built = await esbuild.build({
  stdin: {
    contents: ['KeyboardMapper', 'TDVKeyboardMapper', 'TDV2200KeyRegistry', 'VirtualKeyboard']
      .map((f) => `export * from './src/keyboard/${f}';`).join('\n'),
    resolveDir: root, loader: 'ts',
  },
  bundle: true, write: false, format: 'esm', target: 'es2020',
});
const ts = await import('data:text/javascript;base64,' +
  Buffer.from(built.outputFiles[0].text).toString('base64'));
const registry = ts.TDV2200KeyRegistry;
const languages = ts.LANGUAGE_CODES;

/*
 * Labels where the C files differ from the TypeScript registry.
 * B0 no: the registry has the upper legend first; the key is < and, with SHIFT, >
 * (keyboard specification of the C# RetroTerm, row B, layout 965313).
 * G11: the 2200/9 guide 4.2 has AVSN in these four columns.
 */
const corrections = { B0_no: { primary: '<', shifted: '>', alternative: null } };
for (const language of ['no', 'dk', 'sv', 'sds']) {
  corrections['G11_' + language] = { primary: 'AVSN', shifted: null, alternative: null };
}

const fileHead = (name, text) => `/*
 * ${name} - ${text}
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Written by c/tools/gen-keys.mjs; not edited by hand.
 */
`;

function cString(text) {
  if (text === null) return 'NULL';
  const bytes = [...Buffer.from(text, 'utf8')];
  return '"' + bytes.map((b) => (b < 32 || b > 126 || b === 34 || b === 92)
    ? '\\' + b.toString(8).padStart(3, '0') : String.fromCharCode(b)).join('') + '"';
}

/** Bytes as the host would get them, in hex; null stays null. */
function hex(text) {
  return text === null ? null : Buffer.from(text, 'utf8').toString('hex');
}

function labelOf(grid, language) {
  return registry.getLabel(grid, language) ?? { primary: null, shifted: null, alternative: null };
}

function labelSource() {
  let out = fileHead('keys_labels.c', 'labels of the TDV 2200 keys for each national layout.');
  out += '#include "keys_internal.h"\n\n/* One row for each label and the languages that use it. */\n';
  out += '// clang-format off\nconst RtLabelRow rt_label_rows[] =\n{\n';
  for (const grid of registry.allKeys.keys()) {
    const groups = new Map();
    languages.forEach((language, bit) => {
      const l = corrections[grid + '_' + language] ?? labelOf(grid, language);
      const id = [l.primary, l.shifted, l.alternative].map(cString).join(', ');
      groups.set(id, (groups.get(id) ?? 0) | (1 << bit));
    });
    for (const [id, mask] of groups) {
      out += `    {"${grid}", 0x${mask.toString(16).padStart(3, '0')}u, {${id}}},\n`;
    }
  }
  return out + '};\n// clang-format on\nconst size_t rt_label_row_count =\n' +
    '    sizeof rt_label_rows / sizeof rt_label_rows[0];\n';
}

function gridTable() {
  let out = '/* getSequence: bit 0 shift, bit 1 ctrl, bit 2 pad function, bit 3 extended. */\n';
  out += 'static const GridCase s_grid_cases[] =\n{\n';
  for (const [grid, key] of registry.allKeys) {
    const cells = [];
    for (let i = 0; i < 16; i++) {
      const s = registry.getSequence(grid, !!(i & 8), !!(i & 4), !!(i & 1), !!(i & 2));
      cells.push(cString(hex(s)));
    }
    out += `    {"${grid}", ${cString(key.name)}, ${key.virtualKeyCode}, ${key.color}, ` +
      `${key.flags},\n     {`;
    for (let i = 0; i < 16; i += 4) {
      out += cells.slice(i, i + 4).join(', ') + (i < 12 ? ',\n      ' : '}},\n');
    }
  }
  return out + '};\n\n';
}

function hostTables() {
  const mapper = new ts.TDVKeyboardMapper();
  let out = '/* TDVKeyboardMapper.mapKey, answers only. mods: 1 shift, 2 ctrl, 4 alt, 8 meta.\n' +
    ' * modes: bit 0 extended, bit 1 pad function. TDV2115Mode is set when not extended. */\n' +
    'static const HostCase s_tdv_cases[] =\n{\n';
  for (let vk = 0; vk < 256; vk++) {
    for (let mods = 0; mods < 16; mods++) {
      for (let modes = 0; modes < 4; modes++) {
        mapper.extendedControlMode = !!(modes & 1);
        mapper.numericPadFuncMode = !!(modes & 2);
        const s = mapper.mapKey(vk, mods, 32 | ((modes & 1) ? 0 : 8));
        if (s !== null) out += `    {${vk}, ${mods}, ${modes}, ${cString(hex(s))}},\n`;
      }
    }
  }
  out += '};\n\n/* VT100KeyboardMapper.mapKey, answers only. modes: 1 application cursor keys. */\n' +
    'static const HostCase s_vt_cases[] =\n{\n';
  const vt = new ts.VT100KeyboardMapper();
  for (let vk = 0; vk < 256; vk++) {
    for (let mods = 0; mods < 16; mods++) {
      for (let modes = 0; modes < 2; modes++) {
        const s = vt.mapKey(vk, mods, modes);
        if (s !== null) out += `    {${vk}, ${mods}, ${modes}, ${cString(hex(s))}},\n`;
      }
    }
  }
  out += '};\n\n/* getGridForVK, 256 entries. */\nstatic const char *const s_vk_grid[256] =\n{\n';
  for (let vk = 0; vk < 256; vk++) {
    const grid = registry.getGridForVK(vk);
    if (grid !== null) out += `    [${vk}] = "${grid}",\n`;
  }
  return out + '};\n\n';
}

function nameTable() {
  const names = new Set([...registry.allKeys.values()].map((k) => k.name));
  const source = readFileSync(join(root, 'src/keyboard/TDV2200KeyRegistry.ts'), 'utf8');
  for (const m of source.matchAll(/alias\('([^']+)'/g)) names.add(m[1]);
  for (const m of source.matchAll(/\['((?:kp_|numpad)[^']*)'/g)) names.add(m[1]);
  for (let i = 1; i <= 8; i++) names.add('push' + i);
  let out = '/* getGridForName. */\nstatic const NameCase s_name_cases[] =\n{\n';
  for (const name of names) {
    out += `    {${cString(name)}, "${registry.getGridForName(name)}"},\n`;
  }
  return out + '};\n\n';
}

function charTable() {
  const mapper = new ts.TDVKeyboardMapper();
  let out = '/* remapCharacter, the answers below 0x80 for characters 0xA0 to 0x17F. */\n' +
    'static const CharCase s_char_cases[] =\n{\n';
  languages.forEach((language, index) => {
    mapper.language = language;
    for (let cp = 0xA0; cp < 0x180; cp++) {
      const code = mapper.remapCharacter(String.fromCharCode(cp)).charCodeAt(0);
      if (code < 0x80) out += `    {${index}, 0x${cp.toString(16)}, 0x${code.toString(16)}},\n`;
    }
  });
  return out + '};\n\n';
}

function altTable() {
  let out = '/* Alt targets of the PC keys. */\nstatic const AltCase s_alt_cases[] =\n{\n';
  for (let vk = 0; vk < 256; vk++) {
    const a = registry.getDefaultAltTarget(vk);
    const b = registry.getDefaultAltShiftTarget(vk);
    if (a || b) out += `    {${vk}, ${cString(a)}, ${cString(b)}},\n`;
  }
  return out + '};\n\n';
}

/** What a click on the TypeScript virtual keyboard sends, with the keyboard really clicked. */
function pressTable() {
  const container = document.createElement('div');
  const keyboard = new ts.VirtualKeyboard(container);
  let sent = null;
  keyboard.attachTerminal({ _onKey: { fire: (e) => { sent = e.key; } } }, 'test');
  const click = (grid) => {
    container.querySelector(`[data-grid="${grid}"]`).dispatchEvent(
      new window.MouseEvent('mousedown', { bubbles: true, cancelable: true }));
  };
  const rects = [...container.querySelectorAll('[data-grid]')].map((g) => {
    const r = g.querySelector('rect');
    return [g.getAttribute('data-grid'), ...['x', 'y', 'width', 'height']
      .map((a) => r.getAttribute(a))];
  });
  const viewBox = () => container.querySelector('svg').getAttribute('viewBox');
  const fullBox = viewBox();
  keyboard.setLayout('compact');
  const compact = new Set([...container.querySelectorAll('[data-grid]')]
    .map((g) => g.getAttribute('data-grid')));
  const compactBox = viewBox();
  keyboard.setLayout('full');
  let out = '/* The rectangles drawn by the TypeScript virtual keyboard. */\n' +
    'static const RectCase s_rect_cases[] =\n{\n';
  for (const [grid, x, y, w, h] of rects) {
    out += `    {"${grid}", ${x}, ${y}, ${w}, ${h}, ${compact.has(grid)}},\n`;
  }
  const size = (box) => `{${box.split(' ').slice(2).join(', ')}}`;
  out += `};\n\nstatic const int s_full_size[2] = ${size(fullBox)};\n` +
    `static const int s_compact_size[2] = ${size(compactBox)};\n\n` +
    '/* Clicks: bit 0 SHIFT, bit 1 CTRL, bit 2 CAPS. A language that is not listed has the row\n' +
    ' * of the one before it. */\n' +
    'static const PressCase s_press_cases[] =\n{\n';
  for (const [grid] of rects) {
    if (registry.getKey(grid).flags & 3) continue; // modifiers and locks send nothing
    let last = null;
    languages.forEach((language, index) => {
      keyboard.setLanguage(language);
      const cells = [];
      for (let i = 0; i < 8; i++) {
        if (i & 4) click('E0');
        if (i & 1) click('B99');
        if (i & 2) click('D0');
        sent = null;
        click(grid);
        cells.push(cString(hex(sent)));
        if (i & 4) click('E0');
      }
      const row = cells.join(', ');
      if (row === last) return;
      last = row;
      out += `    {"${grid}", ${index}, {${cells.slice(0, 4).join(', ')},\n      ` +
        `${cells.slice(4).join(', ')}}},\n`;
    });
  }
  return out + '};\n\n';
}

function labelTable() {
  let out = '/* getLabel; a language that is not listed has the label of the one before it. */\n' +
    'static const LabelCase s_label_cases[] =\n{\n';
  for (const grid of registry.allKeys.keys()) {
    let last = null;
    languages.forEach((language, index) => {
      const l = labelOf(grid, language);
      const row = [l.primary, l.shifted, l.alternative].map(cString).join(', ');
      if (row === last) return;
      last = row;
      out += `    {"${grid}", ${index}, {${row}}},\n`;
    });
  }
  return out + '};\n\n';
}

const expected = fileHead('keys_expected.h', 'answers of the TypeScript keyboard, as hex.') +
  '#ifndef KEYS_EXPECTED_H\n#define KEYS_EXPECTED_H\n\n#include "keys_cases.h"\n\n' +
  '// clang-format off\n' +
  `static const char *const s_language_codes[] =\n{\n    ${languages.map(cString).join(', ')}\n` +
  '};\n\n' + gridTable() + hostTables() + nameTable() + charTable() + altTable() +
  pressTable() + labelTable() + '// clang-format on\n#endif\n';

let status = 0;
for (const [file, text] of [['c/src/keys_labels.c', labelSource()],
  ['c/tests/keys_expected.h', expected]]) {
  const path = join(root, file);
  if (!process.argv.includes('--check')) {
    writeFileSync(path, text);
    continue;
  }
  let now = '';
  try { now = readFileSync(path, 'utf8'); } catch { /* a missing file differs */ }
  if (now !== text) {
    console.error(`${file} differs from what gen-keys.mjs writes`);
    status = 1;
  }
}
await window.happyDOM.close();
process.exit(status);
