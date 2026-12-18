# On-device VOLE-in-the-Head prove/verify: ESP32-S3

Measured 2026-12-18 on the ESP32-S3 (QFN56, rev v0.2, 8 MB octal PSRAM, 16 MB
flash, 160 MHz — `cpu_start: cpu freq: 160000000 Hz` in the boot log), USB-CDC
on `/dev/ttyACM1`.

This is the number that did not exist anywhere before: the full NUT-501
post-quantum **VOLE-in-the-Head proof path** running on a microcontroller, with
a proof the verifier accepts.

## Result

| k | proof B | blind µs | sign µs | verify_issuance µs | prove | verify | verified |
|---|---|---|---|---|---|---|---|
| 1 | 9,109 | 223 | 59,976 | 62,615 | 95.84 s | 79.93 s | true |
| 2 | 15,522 | 382 | 119,427 | 125,208 | 187.41 s | 131.10 s | true |
| 4 | 28,348 | 717 | 238,376 | 250,376 | 307.13 s | 236.01 s | true |

One-time costs: `cashu_pq_public_key_from_seed` 5.42 s, `cashu_pq_sk_new` 5.41 s,
`cashu_pq_pk_new` 1.82 s.

Desktop reference (x86-64 i5-8350U, AVX2, `-O3` release with asserts): prove 9.8 ms,
verify 7.7 ms at k=1. The ESP32-S3 scalar path is **~9,800× slower** on prove.

## How it was made to run

`faest-arch-opt` only shipped `avx2/` and `aarch64/` backends behind
`#error "unsupported architecture"` (AVX2/AES-NI intrinsics). For Xtensa:

1. Wrote a portable **scalar backend** at `subprojects/faest-arch-opt/scalar/` —
   `block`, `gfsmall`, `transpose`, `transpose_secpar`, `polynomials`, `aes`,
   `constants`. Software AES (S-box, ShiftRows, MixColumns), software carry-less
   multiply, Eklundh bit transposes with explicit byte copies.
2. Selected it with `-DFAEST_FORCE_SCALAR`; all `#ifdef` chains now fall back to
   it instead of erroring.
3. Added an ESP32 branch to `randomness_os.c` (`FAEST_RANDOM_ESP32` →
   `esp_fill_random`).
4. xkcp builds its generic `plain-64bits` Keccak for Xtensa. That file needed
   `-mlongcalls -mtext-section-literals -O2`: at `-O3` the assembler fails with
   `cannot find suitable trampoline`, and without text-section literals the
   linker fails with `dangerous relocation: l32r: literal target out of range`.
5. `-Db_ndebug=false` (asserts on): the `[[assume]]`-under-`NDEBUG` defect in
   `FAEST_ASSERT` would otherwise fire exactly as it does on x86-64.

The scalar backend is validated on the host: `tests/test_cashu` passes
(`CashuTest.SingleAndAggregatedRoundtrip`, 121.8 s), and
`harness/check_cached.c` verifies proofs at k=1,2,4 with proof bytes identical
to the device.

## Memory

- PSRAM is mandatory: expanded public key is 321,300 B and the expanded secret
  key is 278,087 B; internal SRAM is ~390 KB total.
- `pk_new` (expand 46,591 B → 321,300 B) is 1.82 s.

## Caveats

- Single board, single run per k. No repetitions (a k=1 prove+verify cycle is
  ~3 minutes; a k=2 cycle is ~5 minutes).
- Scalar backend only — there is no Xtensa SIMD in this port. These are
  upper bounds on what the scheme costs on this class of hardware.
- `verify_us` is the in-process verifier on the same device; it includes no I/O
  or serialisation.
- The measured `sign`/`verify_issuance` (UOV half, 60 ms / 63 ms) agree with the
  earlier stand-alone UOV probe, so the UOV path is unchanged by the scalar port.

## Files

- `esp32/voleith/` — ESP-IDF project (`main/voleith_bench.c`, C ABI only).
- `esp32/voleith/components/vole_mole/lib/libvole_mole_all.a` — prebuilt
  Xtensa archive (48 objects: vole-mole + faest + pqov + xkcp).
- `esp32/capture_probe.py` — reset + capture.
- `results/2026-12-18-esp32s3-voleith.json` — the numbers above.
- `harness/check_cached.c` — deterministic desktop control (`fnv1a` proof hash).

## Independent confirmation: deterministic proof hash matches the host

A second probe run with a fixed 16-byte prove seed (`0x5A ^ i`) makes the proof
bytes deterministic, so the device output can be compared byte-for-byte against
the x86-64 scalar build.

| k | proof B | prove | verify | verify_ok | fnv1a (device) | fnv1a (x86-64) | match |
|---|---|---|---|---|---|---|---|
| 1 | 9,109 | 123.79 s | 80.68 s | 1 | `a58a1b4aba5eba96` | `a58a1b4aba5eba96` | yes |
| 2 | 15,522 | 270.87 s | 134.72 s | 1 | `35d1663ef8bdcb1b` | `35d1663ef8bdcb1b` | yes |

`harness/check_cached.c` on the desktop produced those same two hashes. The
scalar FAEST backend therefore returns identical proof bytes on Xtensa and on
x86-64 at both k=1 and k=2, and the verifier accepts them on device.

A third run (k=4, the parallel probe) also verified: proof 28,348 B, prove
307.13 s, verify 236.01 s, `verified: true`.

Run-to-run spread in `prove` at k=1 is visible in these runs (95.8 s, 123.8 s
on two different builds/flash of the same code) — the scalar path is CPU-bound
and the board is shared with serial logging, so treat these as single samples,
not medians.
