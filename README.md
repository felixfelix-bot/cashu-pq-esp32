# cashu-pq-esp32

Measurements for the post-quantum half of Cashu **NUT-501** (Keyset V4, cipher
suite `HYBRID_BLS12_381_POMFRIT_UOV_128S`): a `PoMFRIT` blind signature over
NIST Round 3 UOV `ov-Ip-pkc` with `FAEST-EM-128s` v3 VOLE-in-the-Head proofs.

The upstream work is an open draft, not an audited deployment:

- Specification: <https://github.com/cashubtc/nuts/pull/501> (open draft PR)
- Reference crypto: <https://github.com/a1denvalu3/vole-mole> branch `cashu-nut-501`
- Rust mint and wallet: <https://github.com/cashubtc/cdk/pull/3150> (draft)

This repo exists to answer a measurement question nobody has published an
answer to: **what does the NUT-501 proof path actually cost, on a desktop and
on an ESP32-S3?**

## What is measured

`harness/bench_cashu_pq.c` uses only the plain C ABI (`cashu_c.h`) so the same
translation unit compiles for the host and for the microcontroller.

Per batch size `k` in {1, 2, 4, 8, 16}:

| operation | side | what it is |
|---|---|---|
| `cashu_pq_blind` | wallet | commitment `B_pq` from secret `x` and `r_pq` |
| `cashu_pq_sk_sign` | mint | deterministic UOV blind signature `C_pq_` |
| `cashu_pq_pk_verify_issuance` | wallet | check the raw 119-byte signature |
| `cashu_pq_prove_cached` | wallet | VOLE-in-the-Head proof generation |
| `cashu_pq_verify_cached` | verifier | proof check |

Plus one-time key expansion: `pk_from_seed`, `sk_new`, `pk_new`.

## Status

Results are recorded in `results/`. Nothing here is a security claim, and no
parameter has been changed to make a number fit.

## Build (desktop)

```sh
# vole-mole needs C23/C++23; on this host GCC 13 does not provide c23, so:
PATH=$HOME/venvs/pq-build/bin:$PATH meson setup build-release \
  -Dbuildtype=release -Dc_std=c2x -Dcpp_std=c++23
PATH=$HOME/venvs/pq-build/bin:$PATH meson compile -C build-release
```

That `-Dc_std=c2x -Dcpp_std=c++23` override is a host-toolchain workaround, not
a change to the library.

## Host baseline (measured so far)

Host: Intel Core i5-8350U (4 cores, 8 threads), Ubuntu 24.04, GCC 14.2.
Build: `-Dbuildtype=release -Db_ndebug=false` (optimized, asserts restored),
2026-12-18. `test_cashu` 3/3 passes in this build.
Raw data: `results/desktop-x86_64-i5-8350u-release-asserts.json`.

| k | proof bytes | prove ms | verify ms | sign µs | verify-issuance µs |
|---|---|---|---|---|---|
| 1 | 9,109 | 9.8 | 7.7 | 44 | 24 |
| 2 | 15,522 | 16.4 | 12.9 | 105 | 54 |
| 4 | 28,348 | 31.7 | 24.8 | 197 | 117 |
| 8 | 54,000 | 53.0 | 43.8 | 358 | 205 |
| 16 | 105,304 | 114.3 | 85.4 | 693 | 407 |

One-time: `pk_from_seed` 2.0 ms, `sk_new` 1.7 ms, `pk_new` 0.4 ms.

**Build caveat: `-O3`/`-O2` crash on gcc-14 because of `[[assume]]`.**
`faest-arch-opt/util.hpp` defines `FAEST_ASSERT(x)` as `assert(x)` without
`NDEBUG`, but as `[[assume(x)]]` with it. At `kos_vole_check_both` an assertion
does not hold at the call site, so in any NDEBUG build gcc-14 optimizes on an
assumption it was told is true and produces a null pointer (`rsi = 0`) in
`KeccakP1600_AVX2_AddBytes`. Matrix: debug -O0 pass; debugoptimized -O2 -g
(asserts on) pass; plain -O2 (NDEBUG) crash; release -O3 (NDEBUG) crash;
release -O3 with `-Db_ndebug=false` 3/3 pass. An earlier `-O1` run also worked —
at `-O1` gcc doesn't propagate the bogus assumption — which is why the first
README revision described it as "AVX2 backend only, `-O1` works". That was the
symptom; the `[[assume]]` under NDEBUG is the cause.
Debug (-O0) numbers in `results/2026-12-17-desktop-debug-o0.json` are ~30×
slower and kept only as consistency evidence.

## ESP32-S3: the VOLE-in-the-Head proof path

`faest-arch-opt` ships only `avx2/` and `aarch64/` backends. A portable
**scalar** third backend (software AES, bitwise carry-less multiply, explicit-
copy transposes) lives on branch `pr/scalar-xtensa-backend` of
<https://github.com/felixfelix-bot/faest-arch-opt> (commit `db418c9`), selected
with `-DFAEST_FORCE_SCALAR`.

Device numbers (ESP32-S3, PSRAM, scalar path) and the byte-identical proof-hash
check are in `docs/findings-2026-12-18-esp32s3-voleith.md` and
`results/2026-12-18-esp32s3-voleith.json`. Build with
`esp32/build_xtensa_libs.sh` (needs `-O2 -mlongcalls -mtext-section-literals`
for xkcp and `-Db_ndebug=false` for the assert fix above), then the
`esp32/voleith` ESP-IDF project.
