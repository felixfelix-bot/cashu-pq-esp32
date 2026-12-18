#!/usr/bin/env bash
# Cross-compile pqov (portable ref implementation) for ESP32-S3 and report.
set -u
SRC=/home/c08r4d0r/.hermes/cache/scratch/vole-mole/subprojects/pqov
OUT=/home/c08r4d0r/.hermes/cache/scratch/pqov-xt
XG=$HOME/.espressif/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc
mkdir -p "$OUT"
cd "$SRC" || exit 1
FILES="src/blas_matrix.c src/ov.c src/ov_keypair.c src/ov_keypair_computation.c src/ov_publicmap.c src/parallel_matrix_op.c src/ref/blas_matrix_ref.c utils/aes128_4r_ffs.c utils/fips202.c utils/utils_hash.c utils/utils_prng.c utils/utils_randombytes.c"
for f in $FILES; do
  o="$OUT/$(basename "$f" .c).o"
  if "$XG" -std=c99 -O2 -mlongcalls -D_UTILS_BUILTIN_ -D_OV256_119_45 -D_OV_PKC -Isrc -Iutils -Isrc/ref -c "$f" -o "$o" 2>"$o.err"; then
    echo "OK  $f"
  else
    echo "ERR $f"
    head -4 "$o.err"
  fi
done
ls "$OUT"/*.o 2>/dev/null | wc -l
