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

Host: Intel Core i5-8350U (4 cores, 8 threads), Ubuntu 24.04, GCC 14.2, `-O1`,
AVX2 Keccak backend disabled (`-Dxkcp:avx2_keccak=false`), 2026-12-17.

| k | proof bytes | prove ms | verify ms | sign µs | verify-issuance µs |
|---|---|---|---|---|---|
| 1 | 9,109 | 13.1 | 10.0 | 44 | 27 |
| 2 | 15,522 | 20.9 | 15.6 | 88 | 49 |
| 4 | 28,348 | 35.9 | 27.0 | 156 | 90 |
| 8 | 54,000 | 69.3 | 49.9 | 290 | 178 |
| 16 | 105,304 | 131.1 | 94.8 | 555 | 364 |

One-time: `pk_from_seed` 2.2 ms, `sk_new` 2.0 ms, `pk_new` 0.5 ms.
Raw data: `results/2026-12-17-desktop-o1-gcc14.json`.

**Build caveat found on this host.** The upstream default
(`-march=native`, AVX2 Keccak assembler) compiles but segfaults in
`KeccakP1600_AVX2_AddBytes` during `cashu::prove`, and still segfaults with the
plain-64-bit Keccak backend at `-O3` and `-O2`. `-O1` runs correctly. The
debug (-O0) numbers in `results/2026-12-17-desktop-debug-o0.json` are ~30×
slower and are kept only as evidence that the values are consistent.
