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
| 1 | 9,109 | 44 | 24 | 9,809 | 7,651 |
| 2 | 15,522 | 105 | 54 | 16,441 | 12,915 |
| 4 | 28,348 | 197 | 117 | 31,708 | 24,756 |
| 8 | 54,000 | 358 | 205 | 52,967 | 43,842 |
| 16 | 105,304 | 693 | 407 | 114,304 | 85,432 |

`results/desktop-x86_64-i5-8350u-release-asserts.json`. Host i5-8350U.
`test_cashu` 3/3 passes in this build.

**Replicated 2026-12-18 (later session).** The same `build-rel-nondebug`
(`-O3`, asserts restored) harness was re-run three times. Per-run medians at
k=1: prove 10.6 / 12.3 / 9.4 ms, verify 7.9 / 8.6 / 7.5 ms — matching the
committed JSON above, not the earlier 15.1 / 9.8 ms table that this doc first
carried (that appears to have been a single slower run). Raw replicates:
`results/2026-12-18-desktop-release-asserts-run{1,2,3}.json`.

Prove k=1 at ~10 ms and verify at ~8 ms are consistent with the author's CDK
single-note numbers (5.5 ms verify on a much newer CPU).
