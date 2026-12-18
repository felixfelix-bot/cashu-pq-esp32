#!/usr/bin/env bash
# Build the Xtensa static libraries for ESP32-S3 with the scalar FAEST backend,
# then bundle them into one archive for the ESP-IDF component.
#
# Inputs:  ~/repos/vole-mole (branch cashu-nut-501 with subprojects/faest-arch-opt/scalar/)
# Tool:    xtensa-esp32s3-elf-* from ~/.espressif, meson+ninja from ~/venvs/pq-build
# Output:  esp32/voleith/components/vole_mole/lib/libvole_mole_all.a
#
# Notes that cost us time:
#   - xtensa needs -DFAEST_FORCE_SCALAR -mlongcalls; the build picks these from
#     meson automatically for cpu_family 'xtensa'.
#   - xkcp's plain-64bits Keccak needs -O2 (not -O3) plus -mtext-section-literals,
#     or the assembler/linker fail with trampoline / l32r out-of-range errors.
#   - -Db_ndebug=false: FAEST_ASSERT becomes [[assume]] under NDEBUG and the
#     optimizer produces a null pointer in the VOLEitH prover.
set -euo pipefail

R=$HOME/repos/vole-mole
XAR=$HOME/.espressif/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/bin/xtensa-esp32s3-elf-ar
OUT=$HOME/repos/cashu-pq-esp32/esp32/voleith/components/vole_mole/lib

cd "$R"
PATH=$HOME/venvs/pq-build/bin:$PATH meson setup build-xtensa \
  --cross-file ~/repos/cashu-pq-esp32/esp32/xtensa-cross.ini \
  -Dbuildtype=release -Db_ndebug=false -Dc_std=c2x -Dcpp_std=c++23 \
  -Dexamples=false -Dbenchmarks=false -Dtests=false

PATH=$HOME/venvs/pq-build/bin:$PATH ninja -C build-xtensa \
  libvole-mole.a subprojects/faest-arch-opt/libfaest.a \
  subprojects/faest-arch-opt/librandomness_os.a subprojects/pqov/libpqov.a \
  subprojects/xkcp/libxkcp.a

cd "$R/build-xtensa"
mkdir -p "$OUT"
$XAR -M <<EOF
create $OUT/libvole_mole_all.a
addlib libvole-mole.a
addlib subprojects/faest-arch-opt/libfaest.a
addlib subprojects/faest-arch-opt/librandomness_os.a
addlib subprojects/pqov/libpqov.a
addlib subprojects/xkcp/libxkcp.a
save
end
EOF
echo "wrote $OUT/libvole_mole_all.a"
