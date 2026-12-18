# Reconciliation: `-O1 works, -O2/-O3 crash` = the `[[assume]]` under NDEBUG

Two sessions measured this repo. The README records "AVX2 Keccak crashes,
`-O1` works"; that is the symptom. The mechanism, isolated by matrix:

| build | NDEBUG | assert impl | result |
|---|---|---|---|
| debug (-O0) | no | `assert()` | test_cashu PASS (53 s) |
| debugoptimized (-O2 -g) | no | `assert()` | test_cashu PASS (1.6 s) |
| plain -O2 | yes | `[[assume]]` | SEGFAULT |
| release (-O3) | yes | `[[assume]]` | SEGFAULT |
| release + `-Db_ndebug=false` | no | `assert()` | test_cashu PASS, **3/3 tests** |

`faest-arch-opt/util.hpp` defines FAEST_ASSERT as `[[assume(x)]]` when NDEBUG
is set. At `kos_vole_check_both` an assertion is false at the call site, so
gcc-14 optimises on an impossible assumption and the faulting instruction
sees `rsi = 0x0` in `KeccakP1600_AVX2_AddBytes`. Not the AVX2 backend
specifically — it reproduces with plain-64-bit Keccak at -O2.

## Working release-grade build (measured)

`-Dbuildtype=release -Db_ndebug=false`, gcc-14, asserts restored:

| k | proof B | sign µs | verify-issuance µs | prove µs | verify µs |
|---|---|---|---|---|---|
| 1 | 9,109 | 71 | 30 | 15,130 | 9,773 |
| 2 | 15,522 | 174 | 85 | 19,253 | 16,354 |
| 4 | 28,348 | 220 | 121 | 30,779 | 25,785 |
| 8 | 54,000 | 337 | 216 | 57,249 | 45,481 |
| 16 | 105,304 | 666 | 429 | 114,103 | 92,361 |

`results/desktop-x86_64-i5-8350u-release-asserts.json`. Host i5-8350U.
`test_cashu` 3/3 passes in this build.

Prove k=1 at ~15 ms and verify at ~10 ms are consistent with the author's CDK
single-note numbers (5.5 ms verify on a much newer CPU).
