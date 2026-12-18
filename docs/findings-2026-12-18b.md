# Measurement results, 18 Dec 2026 (desktop, first real numbers)

## Root cause of the segfault: `[[assume]]` under NDEBUG in gcc-14

The crash was **not** a logic bug. `subprojects/faest-arch-opt/util.hpp`:

    #ifndef NDEBUG
    #define FAEST_ASSERT(x) assert(x)
    #else
    #define FAEST_ASSERT(x) [[assume(x)]]
    #endif

With `NDEBUG` (any release build) every FAEST_ASSERT becomes a `[[assume]]`.
gcc-14 then optimises on assertions that are **false at the call site** in
kos_vole_check_both — our fault shows `rsi = 0` in
`KeccakP1600_AVX2_AddBytes`, i.e. gcc propagated a null pointer it was told to
assume cannot exist.

Evidence:

- `-Dbuildtype=debug` (asserts on): `test_cashu` **passes** (53 s).
- `-Dbuildtype=debugoptimized` (`-O2 -g`, asserts on): **passes** (1.6 s).
- `-Dbuildtype=release` (`-O3 -DNDEBUG`, `[[assume]]`): **segfault**.
- `-Dbuildtype=plain -Doptimization=2` (NDEBUG, no O3): **segfault**.
- `-Dbuildtype=release -Db_ndebug=false` (asserts restored at -O3): see below.

So it is a miscompilation caused by `[[assume]]` on an assertion that does
not hold at that call site — a real upstream-quality bug in faest-arch-opt's
x86 path with gcc-14, triggered by the Cashu fork's parameter set.

## Desktop measurements (gcc-14 debugoptimized, -O2, asserts ON)

Host: Intel Core i5-8350U @ 1.70 GHz, 8 threads, kernel 7.0.0-42-generic.

One-time costs (median us): pk_from_seed 3967, sk_new 3676, pk_new 664.

| k | proof bytes | sign us | verify_issuance us | prove us | verify us |
|---|---|---|---|---|---|
| 1 | 9109 | 98 | 50 | 22697 | 17141 |
| 2 | 15522 | 196 | 125 | 36584 | 29161 |
| 4 | 28348 | 366 | 225 | 63892 | 49729 |
| 8 | 54000 | 728 | 455 | 125635 | 94539 |
| 16 | 105304 | 1433 | 915 | 239345 | 183655 |

Prove and verify are medians over 5 reps (k=1,2,4) / 3 reps (k=8,16).
Sign and verify_issuance are per-note sums.

These are consistent with the author's CDK numbers (5.5 ms single-note mint
verification) only in order of magnitude: our box is much slower and this is
the C++ library path, not the Rust mint.
