# TDV 2200/9 S spec: cases the C library fails

Every case of `spec/tdv2200/` (version 1.0.0) that `c/tests/test_tdv_spec.c` reports as failing,
by id, with the first reason the test gave. These stay red until the library is fixed: the test
has no tolerance count and no skip list (Ronny, 8 December 2026).

Made from the test output on 8 December 2026:

    ./c/build/tests/test_tdv_spec

```
keys.json             1142 run,   876 passed,   266 failed
host-sequences.json    653 run,   461 passed,   192 failed
pc-keymap.json         117 run,    75 passed,    42 failed
```

## keys.json (266 cases)

| id | first reason |
|---|---|
| `A50/A/shift` | the library has no key at this position |
| `A50/A/lock` | the library has no key at this position |
| `A50/B/shift` | the library has no key at this position |
| `A50/B/lock` | the library has no key at this position |
| `G50/A/plain` | the library has no key at this position |
| `G50/A/shift` | the library has no key at this position |
| `G50/A/lock` | the library has no key at this position |
| `G50/A/caps` | the library has no key at this position |
| `G50/B/plain` | the library has no key at this position |
| `G50/B/shift` | the library has no key at this position |
| `G50/B/lock` | the library has no key at this position |
| `G50/B/caps` | the library has no key at this position |
| `E50/A/plain` | the library has no key at this position |
| `E50/A/shift` | the library has no key at this position |
| `E50/A/lock` | the library has no key at this position |
| `E50/A/caps` | the library has no key at this position |
| `E50/B/plain` | the library has no key at this position |
| `E50/B/shift` | the library has no key at this position |
| `E50/B/lock` | the library has no key at this position |
| `E50/B/caps` | the library has no key at this position |
| `C50/A/plain` | the library has no key at this position |
| `C50/A/shift` | the library has no key at this position |
| `C50/A/lock` | the library has no key at this position |
| `C50/A/caps` | the library has no key at this position |
| `C50/B/plain` | the library has no key at this position |
| `C50/B/shift` | the library has no key at this position |
| `C50/B/lock` | the library has no key at this position |
| `C50/B/caps` | the library has no key at this position |
| `B50/A/plain` | the library has no key at this position |
| `B50/A/shift` | the library has no key at this position |
| `B50/A/lock` | the library has no key at this position |
| `B50/A/caps` | the library has no key at this position |
| `B50/B/plain` | the library has no key at this position |
| `B50/B/shift` | the library has no key at this position |
| `B50/B/lock` | the library has no key at this position |
| `B50/B/caps` | the library has no key at this position |
| `D54/A/plain` | sent "(character has no 7-bit code)", must be "20" |
| `D54/A/shift` | sent "(character has no 7-bit code)", must be "20" |
| `D54/A/lock` | sent "(character has no 7-bit code)", must be "20" |
| `D54/A/caps` | sent "(character has no 7-bit code)", must be "20" |
| `D54/B/plain` | sent "(character has no 7-bit code)", must be "20" |
| `D54/B/shift` | sent "(character has no 7-bit code)", must be "20" |
| `D54/B/lock` | sent "(character has no 7-bit code)", must be "20" |
| `D54/B/caps` | sent "(character has no 7-bit code)", must be "20" |
| `E53/A/plain` | sent "30", must be "3D" |
| `E53/A/shift` | sent "30", must be "3D" |
| `E53/A/caps` | sent "30", must be "3D" |
| `F50/A/plain` | the library has no key at this position |
| `F50/A/shift` | the library has no key at this position |
| `F50/A/caps` | the library has no key at this position |
| `F50/B/plain` | the library has no key at this position |
| `F50/B/shift` | the library has no key at this position |
| `F50/B/caps` | the library has no key at this position |
| `F53/A/plain` | sent "18", must be "1B" |
| `F53/A/shift` | sent "18", must be "1B" |
| `F53/A/ctrl` | sent "18", must be "" |
| `F53/A/ctrl+shift` | sent "18", must be "" |
| `F53/A/caps` | sent "18", must be "1B" |
| `F52/A/ctrl` | sent "1F", must be "" |
| `F52/A/ctrl+shift` | sent "1F", must be "" |
| `F54/B/ctrl` | sent "1B 5B 35 38 5F", must be "" |
| `F54/B/ctrl+shift` | sent "1B 5B 35 39 5F", must be "" |
| `G54/B/ctrl` | sent "1B 5B 34 38 5F", must be "" |
| `G54/B/ctrl+shift` | sent "1B 5B 34 39 5F", must be "" |
| `G53/B/ctrl` | sent "1B 5B 34 36 5F", must be "" |
| `G53/B/ctrl+shift` | sent "1B 5B 34 37 5F", must be "" |
| `G52/B/ctrl` | sent "1B 5B 34 34 5F", must be "" |
| `G52/B/ctrl+shift` | sent "1B 5B 34 35 5F", must be "" |
| `G51/A/ctrl` | sent "16", must be "" |
| `G51/A/ctrl+shift` | sent "16", must be "" |
| `G51/B/ctrl` | sent "1B 5B 34 32 5F", must be "" |
| `G51/B/ctrl+shift` | sent "1B 5B 34 33 5F", must be "" |
| `B0/A/plain` | sent "3E", must be "3C" |
| `B0/A/shift` | sent "3C", must be "3E" |
| `B0/A/ctrl` | sent "3E", must be "00" |
| `B0/A/ctrl+shift` | sent "3C", must be "00" |
| `B0/A/caps` | sent "3E", must be "3C" |
| `B0/B/plain` | sent "3E", must be "3C" |
| `B0/B/shift` | sent "3C", must be "3E" |
| `B0/B/ctrl` | sent "3E", must be "00" |
| `B0/B/ctrl+shift` | sent "3C", must be "00" |
| `B0/B/caps` | sent "3E", must be "3C" |
| `B1/A/lock` | sent "7A", must be "5A" |
| `B1/B/lock` | sent "7A", must be "5A" |
| `B2/A/lock` | sent "78", must be "58" |
| `B2/B/lock` | sent "78", must be "58" |
| `B3/A/lock` | sent "63", must be "43" |
| `B3/B/lock` | sent "63", must be "43" |
| `B4/A/lock` | sent "76", must be "56" |
| `B4/B/lock` | sent "76", must be "56" |
| `B5/A/lock` | sent "62", must be "42" |
| `B5/B/lock` | sent "62", must be "42" |
| `B6/A/lock` | sent "6E", must be "4E" |
| `B6/B/lock` | sent "6E", must be "4E" |
| `B7/A/lock` | sent "6D", must be "4D" |
| `B7/B/lock` | sent "6D", must be "4D" |
| `B8/A/ctrl` | sent "2C", must be "00" |
| `B8/A/ctrl+shift` | sent "3B", must be "00" |
| `B8/A/lock` | sent "2C", must be "3B" |
| `B8/B/ctrl` | sent "2C", must be "00" |
| `B8/B/ctrl+shift` | sent "3B", must be "00" |
| `B8/B/lock` | sent "2C", must be "3B" |
| `B9/A/ctrl` | sent "2E", must be "00" |
| `B9/A/ctrl+shift` | sent "3A", must be "00" |
| `B9/A/lock` | sent "2E", must be "3A" |
| `B9/B/ctrl` | sent "2E", must be "00" |
| `B9/B/ctrl+shift` | sent "3A", must be "00" |
| `B9/B/lock` | sent "2E", must be "3A" |
| `B10/A/ctrl` | sent "2D", must be "1F" |
| `B10/A/ctrl+shift` | sent "5F", must be "1F" |
| `B10/A/lock` | sent "2D", must be "5F" |
| `B10/B/ctrl` | sent "2D", must be "1F" |
| `B10/B/ctrl+shift` | sent "5F", must be "1F" |
| `B10/B/lock` | sent "2D", must be "5F" |
| `A5/A/ctrl` | sent "00", must be "20" |
| `A5/A/ctrl+shift` | sent "00", must be "20" |
| `A5/B/ctrl` | sent "00", must be "20" |
| `A5/B/ctrl+shift` | sent "00", must be "20" |
| `C1/A/lock` | sent "61", must be "41" |
| `C1/B/lock` | sent "61", must be "41" |
| `C2/A/lock` | sent "73", must be "53" |
| `C2/B/lock` | sent "73", must be "53" |
| `C3/A/lock` | sent "64", must be "44" |
| `C3/B/lock` | sent "64", must be "44" |
| `C4/A/lock` | sent "66", must be "46" |
| `C4/B/lock` | sent "66", must be "46" |
| `C5/A/lock` | sent "67", must be "47" |
| `C5/B/lock` | sent "67", must be "47" |
| `C6/A/lock` | sent "68", must be "48" |
| `C6/B/lock` | sent "68", must be "48" |
| `C7/A/lock` | sent "6A", must be "4A" |
| `C7/B/lock` | sent "6A", must be "4A" |
| `C8/A/lock` | sent "6B", must be "4B" |
| `C8/B/lock` | sent "6B", must be "4B" |
| `C9/A/lock` | sent "6C", must be "4C" |
| `C9/B/lock` | sent "6C", must be "4C" |
| `C10/A/ctrl` | sent "", must be "1C" |
| `C10/A/ctrl+shift` | sent "", must be "1C" |
| `C10/A/lock` | sent "7C", must be "5C" |
| `C10/B/ctrl` | sent "", must be "1C" |
| `C10/B/ctrl+shift` | sent "", must be "1C" |
| `C10/B/lock` | sent "7C", must be "5C" |
| `C11/A/ctrl` | sent "", must be "1B" |
| `C11/A/ctrl+shift` | sent "", must be "1B" |
| `C11/A/lock` | sent "7B", must be "5B" |
| `C11/B/ctrl` | sent "", must be "1B" |
| `C11/B/ctrl+shift` | sent "", must be "1B" |
| `C11/B/lock` | sent "7B", must be "5B" |
| `C12/A/ctrl` | sent "27", must be "00" |
| `C12/A/ctrl+shift` | sent "2A", must be "00" |
| `C12/A/lock` | sent "27", must be "2A" |
| `C12/B/ctrl` | sent "27", must be "00" |
| `C12/B/ctrl+shift` | sent "2A", must be "00" |
| `C12/B/lock` | sent "27", must be "2A" |
| `D1/A/lock` | sent "71", must be "51" |
| `D1/B/lock` | sent "71", must be "51" |
| `D2/A/lock` | sent "77", must be "57" |
| `D2/B/lock` | sent "77", must be "57" |
| `D3/A/lock` | sent "65", must be "45" |
| `D3/B/lock` | sent "65", must be "45" |
| `D4/A/lock` | sent "72", must be "52" |
| `D4/B/lock` | sent "72", must be "52" |
| `D5/A/lock` | sent "74", must be "54" |
| `D5/B/lock` | sent "74", must be "54" |
| `D6/A/lock` | sent "79", must be "59" |
| `D6/B/lock` | sent "79", must be "59" |
| `D7/A/lock` | sent "75", must be "55" |
| `D7/B/lock` | sent "75", must be "55" |
| `D8/A/lock` | sent "69", must be "49" |
| `D8/B/lock` | sent "69", must be "49" |
| `D9/A/lock` | sent "6F", must be "4F" |
| `D9/B/lock` | sent "6F", must be "4F" |
| `D10/A/lock` | sent "70", must be "50" |
| `D10/B/lock` | sent "70", must be "50" |
| `D11/A/ctrl` | sent "", must be "1D" |
| `D11/A/ctrl+shift` | sent "", must be "1D" |
| `D11/A/lock` | sent "7D", must be "5D" |
| `D11/B/ctrl` | sent "", must be "1D" |
| `D11/B/ctrl+shift` | sent "", must be "1D" |
| `D11/B/lock` | sent "7D", must be "5D" |
| `D50/A/plain` | the library has no key at this position |
| `D50/A/shift` | the library has no key at this position |
| `D50/A/lock` | the library has no key at this position |
| `D50/A/caps` | the library has no key at this position |
| `D50/B/plain` | the library has no key at this position |
| `D50/B/shift` | the library has no key at this position |
| `D50/B/lock` | the library has no key at this position |
| `D50/B/caps` | the library has no key at this position |
| `D12/A/ctrl` | sent "5E", must be "1E" |
| `D12/A/ctrl+shift` | sent "7E", must be "1E" |
| `D12/A/lock` | sent "5E", must be "7E" |
| `D12/B/ctrl` | sent "5E", must be "1E" |
| `D12/B/ctrl+shift` | sent "7E", must be "1E" |
| `D12/B/lock` | sent "5E", must be "7E" |
| `E1/A/ctrl` | sent "31", must be "00" |
| `E1/A/ctrl+shift` | sent "21", must be "00" |
| `E1/A/lock` | sent "31", must be "21" |
| `E1/B/ctrl` | sent "31", must be "00" |
| `E1/B/ctrl+shift` | sent "21", must be "00" |
| `E1/B/lock` | sent "31", must be "21" |
| `E2/A/ctrl` | sent "32", must be "00" |
| `E2/A/ctrl+shift` | sent "22", must be "00" |
| `E2/A/lock` | sent "32", must be "22" |
| `E2/B/ctrl` | sent "32", must be "00" |
| `E2/B/ctrl+shift` | sent "22", must be "00" |
| `E2/B/lock` | sent "32", must be "22" |
| `E3/A/ctrl` | sent "33", must be "00" |
| `E3/A/ctrl+shift` | sent "23", must be "00" |
| `E3/A/lock` | sent "33", must be "23" |
| `E3/B/ctrl` | sent "33", must be "00" |
| `E3/B/ctrl+shift` | sent "23", must be "00" |
| `E3/B/lock` | sent "33", must be "23" |
| `E4/A/ctrl` | sent "34", must be "00" |
| `E4/A/ctrl+shift` | sent "24", must be "00" |
| `E4/A/lock` | sent "34", must be "24" |
| `E4/B/ctrl` | sent "34", must be "00" |
| `E4/B/ctrl+shift` | sent "24", must be "00" |
| `E4/B/lock` | sent "34", must be "24" |
| `E5/A/ctrl` | sent "35", must be "00" |
| `E5/A/ctrl+shift` | sent "25", must be "00" |
| `E5/A/lock` | sent "35", must be "25" |
| `E5/B/ctrl` | sent "35", must be "00" |
| `E5/B/ctrl+shift` | sent "25", must be "00" |
| `E5/B/lock` | sent "35", must be "25" |
| `E6/A/ctrl` | sent "36", must be "00" |
| `E6/A/ctrl+shift` | sent "26", must be "00" |
| `E6/A/lock` | sent "36", must be "26" |
| `E6/B/ctrl` | sent "36", must be "00" |
| `E6/B/ctrl+shift` | sent "26", must be "00" |
| `E6/B/lock` | sent "36", must be "26" |
| `E7/A/ctrl` | sent "37", must be "00" |
| `E7/A/ctrl+shift` | sent "2F", must be "00" |
| `E7/A/lock` | sent "37", must be "2F" |
| `E7/B/ctrl` | sent "37", must be "00" |
| `E7/B/ctrl+shift` | sent "2F", must be "00" |
| `E7/B/lock` | sent "37", must be "2F" |
| `E8/A/ctrl` | sent "38", must be "00" |
| `E8/A/ctrl+shift` | sent "28", must be "00" |
| `E8/A/lock` | sent "38", must be "28" |
| `E8/B/ctrl` | sent "38", must be "00" |
| `E8/B/ctrl+shift` | sent "28", must be "00" |
| `E8/B/lock` | sent "38", must be "28" |
| `E9/A/ctrl` | sent "39", must be "00" |
| `E9/A/ctrl+shift` | sent "29", must be "00" |
| `E9/A/lock` | sent "39", must be "29" |
| `E9/B/ctrl` | sent "39", must be "00" |
| `E9/B/ctrl+shift` | sent "29", must be "00" |
| `E9/B/lock` | sent "39", must be "29" |
| `E10/A/ctrl` | sent "30", must be "00" |
| `E10/A/ctrl+shift` | sent "3D", must be "00" |
| `E10/A/lock` | sent "30", must be "3D" |
| `E10/B/ctrl` | sent "30", must be "00" |
| `E10/B/ctrl+shift` | sent "3D", must be "00" |
| `E10/B/lock` | sent "30", must be "3D" |
| `E11/A/ctrl` | sent "2B", must be "00" |
| `E11/A/ctrl+shift` | sent "3F", must be "00" |
| `E11/A/lock` | sent "2B", must be "3F" |
| `E11/B/ctrl` | sent "2B", must be "00" |
| `E11/B/ctrl+shift` | sent "3F", must be "00" |
| `E11/B/lock` | sent "2B", must be "3F" |
| `E12/A/ctrl` | sent "40", must be "00" |
| `E12/A/ctrl+shift` | sent "60", must be "00" |
| `E12/A/lock` | sent "40", must be "60" |
| `E12/B/ctrl` | sent "40", must be "00" |
| `E12/B/ctrl+shift` | sent "60", must be "00" |
| `E12/B/lock` | sent "40", must be "60" |

## host-sequences.json (192 cases)

### A c0 (6)

| id | first reason |
|---|---|
| `A-c0-top-09` | 5 changed cells, must be 5; first difference: got 0,8 5A/00, must be 0,4 5A/00 |
| `A-c0-mid-09` | 5 changed cells, must be 5; first difference: got 12,8 5A/00, must be 12,4 5A/00 |
| `A-c0-top-0E` | 2000 changed cells, must be 2000; first difference: got 0,4 20/04, must be 0,4 14/0F |
| `A-c0-mid-0E` | 1040 changed cells, must be 1040; first difference: got 12,4 20/04, must be 12,4 14/0F |
| `A-c0-top-1F` | 5 changed cells, must be 4; first difference: got 0,4 5A/00, must be -1,-1 00/00 |
| `A-c0-mid-1F` | 5 changed cells, must be 4; first difference: got 12,4 5A/00, must be -1,-1 00/00 |

### A tab (5)

| id | first reason |
|---|---|
| `A-tab-plain` | 2 changed cells, must be 2; first difference: got 0,8 41/00, must be 0,0 41/00 |
| `A-tab-esc-h` | 21 changed cells, must be 21; first difference: got 0,0 20/00, must be 0,0 41/00 |
| `A-tab-esc-h-csi-0g` | 23 changed cells, must be 23; first difference: got 0,0 20/00, must be 0,0 41/00 |
| `A-tab-csi-3g` | 4 changed cells, must be 3; first difference: got 0,0 5B/00, must be 0,0 41/00 |
| `A-tab-at-col-20` | 21 changed cells, must be 21; first difference: got 0,24 41/00, must be 0,20 41/00 |

### A so (2)

| id | first reason |
|---|---|
| `A-so-si` | 2000 changed cells, must be 2000; first difference: got 0,1 20/01, must be 0,1 11/0F |
| `A-so-y-si` | 2000 changed cells, must be 2000; first difference: got 0,0 20/04, must be 0,0 14/0F |

### A high (11)

| id | first reason |
|---|---|
| `A-high-80` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `A-high-81` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `A-high-8E` | 3 changed cells, must be 2000; first difference: got 0,1 FD/00, must be 0,1 11/0F |
| `A-high-8F` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `A-high-9B` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `A-high-A0` | 3 changed cells, must be 2000; first difference: got 0,1 FD/00, must be 0,1 12/0F |
| `A-high-C1` | 3 changed cells, must be 2000; first difference: got 0,1 FD/00, must be 0,1 11/0F |
| `A-high-DB` | 3 changed cells, must be 2000; first difference: got 0,1 FD/00, must be 0,1 14/0F |
| `A-high-E1` | 3 changed cells, must be 2000; first difference: got 0,1 FD/00, must be 0,1 1F/0F |
| `A-high-FF` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `A-high-9b-43` | 4 changed cells, must be 3; first difference: got 0,1 FD/00, must be 0,1 43/00 |

### A esc (27)

| id | first reason |
|---|---|
| `A-esc-23` | 2 changed cells, must be 2; first difference: got 0,0 23/00, must be 0,0 00/40 |
| `A-esc-24` | 2 changed cells, must be 2; first difference: got 0,0 24/00, must be 0,0 2B/40 |
| `A-esc-25` | 2 changed cells, must be 2; first difference: got 0,0 25/00, must be 0,0 33/40 |
| `A-esc-26` | 2 changed cells, must be 2; first difference: got 0,0 26/00, must be 0,0 34/40 |
| `A-esc-27` | 2 changed cells, must be 2; first difference: got 0,0 27/00, must be 0,0 35/40 |
| `A-esc-40` | 2 changed cells, must be 2; first difference: got 0,0 40/00, must be 0,0 01/40 |
| `A-esc-5B` | 2 changed cells, must be 2; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-esc-5C` | 2 changed cells, must be 2; first difference: got 0,0 5C/00, must be 0,0 03/40 |
| `A-esc-5D` | 2 changed cells, must be 2; first difference: got 0,0 5D/00, must be 0,0 04/40 |
| `A-esc-5E` | 2 changed cells, must be 2; first difference: got 0,0 5E/00, must be 0,0 36/40 |
| `A-esc-5F` | 2 changed cells, must be 2; first difference: got 0,0 5F/00, must be 0,0 37/40 |
| `A-esc-60` | 2 changed cells, must be 2; first difference: got 0,0 60/00, must be 0,0 05/40 |
| `A-esc-7B` | 2 changed cells, must be 2; first difference: got 0,0 7B/00, must be 0,0 06/40 |
| `A-esc-7C` | 2 changed cells, must be 2; first difference: got 0,0 7C/00, must be 0,0 07/40 |
| `A-esc-7D` | 2 changed cells, must be 2; first difference: got 0,0 7D/00, must be 0,0 08/40 |
| `A-esc-7E` | 2 changed cells, must be 2; first difference: got 0,0 7E/00, must be 0,0 09/40 |
| `A-esc-23-30` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-31` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-32` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-33` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-34` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-35` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-36` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-37` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-38` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-23-39` | 6 changed cells, must be 6; first difference: got 0,2 23/00, must be 0,2 00/40 |
| `A-esc-privacy` | 5 changed cells, must be 5; first difference: got 0,0 5E/00, must be 0,0 36/40 |

### A csi (8)

| id | first reason |
|---|---|
| `A-csi-66l-then-csi-c` | 7 changed cells, must be 7; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-66h-then-csi-c` | 7 changed cells, must be 7; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-66l-esc-q-csi-c` | 5 changed cells, must be 5; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-6n-r3c7` | 10 changed cells, must be 10; first difference: got 3,7 5B/00, must be 3,7 02/40 |
| `A-csi-5n` | 3 changed cells, must be 3; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-c` | 2 changed cells, must be 2; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-0c` | 3 changed cells, must be 3; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-csi-x` | 2 changed cells, must be 2; first difference: got 0,0 5B/00, must be 0,0 02/40 |

### A sgr (26)

| id | first reason |
|---|---|
| `A-sgr-0` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-1` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-2` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-3` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-4` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-5` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-6` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-7` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-8` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-9` | 9 changed cells, must be 9; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-10` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-11` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-12` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-21` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-22` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-24` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-25` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-27` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-28` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-50` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-4-7` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-2-5` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-1-4` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-7-8` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-empty` | 7 changed cells, must be 7; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `A-sgr-pair-5-0` | 10 changed cells, must be 10; first difference: got 0,0 5B/00, must be 0,0 02/40 |

### B c0 (6)

| id | first reason |
|---|---|
| `B-c0-top-09` | 5 changed cells, must be 5; first difference: got 0,8 5A/00, must be 0,5 5A/00 |
| `B-c0-mid-09` | 5 changed cells, must be 5; first difference: got 12,8 5A/00, must be 12,5 5A/00 |
| `B-c0-top-1B` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-c0-mid-1B` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-c0-top-1F` | 5 changed cells, must be 4; first difference: got 0,4 5A/00, must be -1,-1 00/00 |
| `B-c0-mid-1F` | 5 changed cells, must be 4; first difference: got 12,4 5A/00, must be -1,-1 00/00 |

### B tab (4)

| id | first reason |
|---|---|
| `B-tab-plain` | 2 changed cells, must be 2; first difference: got 0,8 41/00, must be 0,1 41/00 |
| `B-tab-esc-h` | 20 changed cells, must be 22; first difference: got 0,8 41/00, must be 0,8 20/00 |
| `B-tab-esc-h-csi-0g` | 20 changed cells, must be 41; first difference: got 0,1 20/00, must be 0,1 41/00 |
| `B-tab-at-col-20` | 21 changed cells, must be 21; first difference: got 0,24 41/00, must be 0,21 41/00 |

### B high (11)

| id | first reason |
|---|---|
| `B-high-80` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `B-high-81` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `B-high-8E` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `B-high-8F` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `B-high-9B` | cursor 1,1 shown, must be 0,1 shown |
| `B-high-A0` | 3 changed cells, must be 3; first difference: got 0,1 FD/00, must be 0,1 20/00 |
| `B-high-C1` | 3 changed cells, must be 3; first difference: got 0,1 FD/00, must be 0,1 41/00 |
| `B-high-DB` | 3 changed cells, must be 3; first difference: got 0,1 FD/00, must be 0,1 02/40 |
| `B-high-E1` | 3 changed cells, must be 3; first difference: got 0,1 FD/00, must be 0,1 61/00 |
| `B-high-FF` | 3 changed cells, must be 2; first difference: got 0,1 FD/00, must be 0,1 42/00 |
| `B-high-9b-43` | 2 changed cells, must be 2; first difference: got 0,2 42/00, must be 0,1 A2/40 |

### B esc (38)

| id | first reason |
|---|---|
| `B-esc-20` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-21` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-22` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-24` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-25` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-26` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-27` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-28` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-29` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2A` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2B` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2C` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2D` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2E` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-2F` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-41` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 41/40 |
| `B-esc-42` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 81/40 |
| `B-esc-43` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 C1/40 |
| `B-esc-44` | 1 changed cells, must be 1; first difference: got 1,0 61/00, must be 0,0 01/40 |
| `B-esc-45` | 1 changed cells, must be 1; first difference: got 1,0 61/00, must be 0,0 41/80 |
| `B-esc-46` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 81/80 |
| `B-esc-47` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 C1/80 |
| `B-esc-48` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 01/80 |
| `B-esc-49` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 41/C0 |
| `B-esc-4A` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 81/C0 |
| `B-esc-4B` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 C1/C0 |
| `B-esc-4C` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 01/C0 |
| `B-esc-4E` | 1 changed cells, must be 1; first difference: got 0,0 61/00, must be 0,0 E1/00 |
| `B-esc-4F` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 11/00 |
| `B-esc-58` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-5A` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-esc-5D` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-5E` | cursor 0,0 shown, must be 24,1 shown |
| `B-esc-5F` | 0 changed cells, must be 1; first difference: got -1,-1 00/00, must be 0,0 61/00 |
| `B-esc-23-36` | 4 changed cells, must be 80; first difference: got 0,1 42/0E, must be 0,1 20/0E |
| `B-esc-O-two` | 1 changed cells, must be 2; first difference: got 0,0 62/00, must be 0,0 11/00 |
| `B-esc-privacy` | cursor 0,0 shown, must be 24,2 shown |
| `B-esc-Z` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |

### B csi (39)

| id | first reason |
|---|---|
| `B-csi-66l-then-csi-c` | 3 changed cells, must be 3; first difference: got 0,0 5B/00, must be 0,0 02/40 |
| `B-csi-6n-r3c7` | sent "1B 5B 34 3B 38 52", must be "1B 5B 30 34 3B 30 38 52" |
| `B-csi-c` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-csi-0c` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-csi-2-41` | 30 changed cells, must be 30; first difference: got 0,3 2A/00, must be 0,3 44/00 |
| `B-csi-45` | 30 changed cells, must be 30; first difference: got 1,3 4E/00, must be 1,3 2A/00 |
| `B-csi-2-45` | 31 changed cells, must be 30; first difference: got 1,3 4E/00, must be 1,3 2A/00 |
| `B-csi-46` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-2-46` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-47` | 30 changed cells, must be 30; first difference: got 1,0 2A/00, must be 1,0 4B/00 |
| `B-csi-2-47` | 30 changed cells, must be 30; first difference: got 1,1 2A/00, must be 1,1 4C/00 |
| `B-csi-2-48` | 30 changed cells, must be 30; first difference: got 0,1 42/00, must be 0,1 2A/00 |
| `B-csi-4C` | 31 changed cells, must be 31; first difference: got 1,0 2A/00, must be 1,3 2A/00 |
| `B-csi-2-4C` | 31 changed cells, must be 31; first difference: got 1,0 2A/00, must be 1,3 2A/00 |
| `B-csi-4D` | 20 changed cells, must be 20; first difference: got 1,0 2A/00, must be 1,0 55/00 |
| `B-csi-2-4D` | 11 changed cells, must be 11; first difference: got 1,0 2A/00, must be 1,3 2A/00 |
| `B-csi-5A` | 30 changed cells, must be 30; first difference: got 1,0 2A/00, must be 1,0 4B/00 |
| `B-csi-2-5A` | 30 changed cells, must be 30; first difference: got 1,0 2A/00, must be 1,0 4B/00 |
| `B-csi-63` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-csi-2-63` | sent "1B 5B 3F 32 32 30 3B 30 63", must be "" |
| `B-csi-64` | 30 changed cells, must be 30; first difference: got 0,3 2A/00, must be 0,3 44/00 |
| `B-csi-66` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-2-66` | 30 changed cells, must be 30; first difference: got 1,0 2A/00, must be 1,0 4B/00 |
| `B-csi-69` | 30 changed cells, must be 30; first difference: got 1,3 2A/00, must be 1,3 4E/00 |
| `B-csi-70` | 30 changed cells, must be 30; first difference: got 1,0 41/00, must be 0,0 41/00 |
| `B-csi-2-70` | 31 changed cells, must be 30; first difference: got 1,3 2A/00, must be 0,0 41/00 |
| `B-csi-71` | 20 changed cells, must be 30; first difference: got 0,0 4B/00, must be 0,0 41/00 |
| `B-csi-2-71` | 11 changed cells, must be 30; first difference: got 0,0 55/00, must be 0,0 41/00 |
| `B-csi-72` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-2-72` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-73` | 31 changed cells, must be 30; first difference: got 1,4 4E/00, must be 1,4 4F/00 |
| `B-csi-2-73` | 31 changed cells, must be 30; first difference: got 1,5 4E/00, must be 1,4 4F/00 |
| `B-csi-74` | 29 changed cells, must be 30; first difference: got 1,4 50/00, must be 1,4 4F/00 |
| `B-csi-2-74` | 28 changed cells, must be 30; first difference: got 1,4 51/00, must be 1,4 4F/00 |
| `B-csi-76` | sent "1B 5B 39 76", must be "" |
| `B-csi-7D` | 1 changed cells, must be 30; first difference: got 1,3 2A/00, must be 0,0 41/00 |
| `B-csi-2-7D` | 11 changed cells, must be 30; first difference: got 1,3 2A/00, must be 1,0 4B/00 |
| `B-csi-7E` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |
| `B-csi-2-7E` | 30 changed cells, must be 30; first difference: got 0,0 2A/00, must be 0,0 41/00 |

### B sgr (1)

| id | first reason |
|---|---|
| `B-sgr-pair-7-8` | 3 changed cells, must be 3; first difference: got 0,0 41/00, must be 0,0 41/0F |

### B cup (6)

| id | first reason |
|---|---|
| `B-cup-26-1H` | 1 changed cells, must be 1; first difference: got 24,0 5A/00, must be 0,0 5A/00 |
| `B-cup-1-81H` | 1 changed cells, must be 1; first difference: got 0,79 5A/00, must be 0,0 5A/00 |
| `B-cup-99-99H` | 1 changed cells, must be 1; first difference: got 24,79 5A/00, must be 0,0 5A/00 |
| `B-cup-12-40f` | 1 changed cells, must be 1; first difference: got 11,39 5A/00, must be 0,0 5A/00 |
| `B-cup-5H` | 1 changed cells, must be 1; first difference: got 4,0 5A/00, must be 0,4 5A/00 |
| `B-cup--5H` | 1 changed cells, must be 1; first difference: got 0,4 5A/00, must be 0,0 5A/00 |

### B move (2)

| id | first reason |
|---|---|
| `B-move-30B` | 1 changed cells, must be 1; first difference: got 24,19 5A/00, must be 9,19 5A/00 |
| `B-move-90C` | 1 changed cells, must be 1; first difference: got 9,79 5A/00, must be 9,19 5A/00 |

## pc-keymap.json (0 cases)

All 117 cases pass since 9 December 2026: the C library and the web terminal take the map
from `spec/tdv2200/pc-keymap.json` through `c/tools/gen-pc-keymap.mjs`. The map, and the two
exceptions Ronny decided (F12 opens the menu, the Windows key only on the board), are in
`c/docs/pc-keymap.md`.
