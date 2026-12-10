# TDV 2200/9 S spec: cases the C library fails

Every case of `spec/tdv2200/` (version 1.0.0) that `c/tests/test_tdv_spec.c` reports as failing,
by id, with the first reason the test gave. These stay red until the library is fixed: the test
has no tolerance count and no skip list (Ronny, 8 December 2026).

Made from the test output on 9 December 2026 (commit after `a950e5e`):

    ./c/build/tests/test_tdv_spec

```
keys.json             1142 run,  1142 passed,     0 failed
host-sequences.json    653 run,   630 passed,    23 failed
pc-keymap.json         117 run,   117 passed,     0 failed
```

keys.json and pc-keymap.json have no failing case. The PC key map is described in
`c/docs/pc-keymap.md`.

## host-sequences.json (23 cases)

None of these can be fixed from the manuals or the measurements alone: each waits on an answer
from the firmware, asked in the Ghidra prompt (outside the repository, on Ronny's E: drive:
`Dev/HW/Tandberg/ghidra-prompt.md`, section "Extra questions"; answers are to come in
`Dev/HW/Tandberg/ghidra-command-lists.md`, section "Open spec cases"). The column "question"
gives the number there.

| id | question | first reason |
|---|---|---|
| `A-c0-top-0E` | 3 (SO Y SI in state A) | 2000 changed cells, must be 2000; first difference: got 0,4 00/04, must be 0,4 14/0F |
| `A-c0-mid-0E` | 3 (SO Y SI in state A) | 1040 changed cells, must be 1040; first difference: got 12,4 00/04, must be 12,4 14/0F |
| `A-c0-top-1F` | 1 (US, 1Fh) | 5 changed cells, must be 4; first difference: got 0,4 5A/00, must be -1,-1 00/00 |
| `A-c0-mid-1F` | 1 (US, 1Fh) | 5 changed cells, must be 4; first difference: got 12,4 5A/00, must be -1,-1 00/00 |
| `A-so-si` | 3 (SO Y SI in state A) | 2000 changed cells, must be 2000; first difference: got 0,1 00/01, must be 0,1 11/0F |
| `A-so-y-si` | 3 (SO Y SI in state A) | 2000 changed cells, must be 2000; first difference: got 0,0 00/04, must be 0,0 14/0F |
| `A-high-80` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2; first difference: got 0,1 3F/00, must be 0,1 42/00 |
| `A-high-81` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2; first difference: got 0,1 3F/00, must be 0,1 42/00 |
| `A-high-8E` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2000; first difference: got 0,1 3F/00, must be 0,1 11/0F |
| `A-high-8F` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2; first difference: got 0,1 3F/00, must be 0,1 42/00 |
| `A-high-9B` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2; first difference: got 0,1 3F/00, must be 0,1 42/00 |
| `A-high-A0` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2000; first difference: got 0,1 3F/00, must be 0,1 12/0F |
| `A-high-C1` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2000; first difference: got 0,1 3F/00, must be 0,1 11/0F |
| `A-high-DB` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2000; first difference: got 0,1 3F/00, must be 0,1 14/0F |
| `A-high-E1` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2000; first difference: got 0,1 3F/00, must be 0,1 1F/0F |
| `A-high-FF` | 2 (state A, bytes 80h-FFh) | 3 changed cells, must be 2; first difference: got 0,1 3F/00, must be 0,1 42/00 |
| `A-high-9b-43` | 2 (state A, bytes 80h-FFh) | 4 changed cells, must be 3; first difference: got 0,1 3F/00, must be 0,1 43/00 |
| `B-c0-top-1F` | 1 (US, 1Fh) | 5 changed cells, must be 4; first difference: got 0,4 5A/00, must be -1,-1 00/00 |
| `B-c0-mid-1F` | 1 (US, 1Fh) | 5 changed cells, must be 4; first difference: got 12,4 5A/00, must be -1,-1 00/00 |
| `B-esc-5E` | 5 (ESC ^, privacy message) | 1 changed cells, must be 1; first difference: got 24,0 00/00, must be 24,0 61/00 |
| `B-esc-23-36` | 6 (ESC # 6) | 4 changed cells, must be 80; first difference: got 0,1 42/0E, must be 0,1 20/0E |
| `B-esc-privacy` | 5 (ESC ^, privacy message) | 2 changed cells, must be 2; first difference: got 24,0 00/00, must be 24,0 48/00 |
| `B-csi-69` | 4 (CSI i) | 30 changed cells, must be 30; first difference: got 1,3 2A/00, must be 1,3 4E/00 |

## Fail on purpose: "who are you" (Ronny, 10 December 2026)

The TDV 2200 answers ESC [ c, ESC [ 0 c and ESC Z as a VT100 does, ESC [ ? 1 ; 2 c, so vttest and
other VT programs find a terminal. The real 9 S gives no answer (its CSI table U93 3EDB has no c;
ESC Z measured silent), so these measured cases fail on purpose, and are not bugs to fix:
`B-csi-c`, `B-csi-0c`, `B-csi-63`, `B-esc-Z`, `B-esc-5A`, `B-c0-top-1B`, `B-c0-mid-1B`
(code: who_are_you in `c/src/tdv2200.c`).
