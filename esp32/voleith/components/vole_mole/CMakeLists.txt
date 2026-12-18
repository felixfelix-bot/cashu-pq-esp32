# Pre-built Xtensa static library bundling libvole-mole + faest + pqov + xkcp,
# built with the scalar FAEST backend (-DFAEST_FORCE_SCALAR).
# See esp32/build_xtensa_libs.sh for the exact build commands.
set(VOLE_MOLE_LIB "${CMAKE_CURRENT_LIST_DIR}/lib/libvole_mole_all.a")

idf_component_register(
    SRCS ""
    INCLUDE_DIRS "include"
    REQUIRES esp_timer
)

target_link_libraries(${COMPONENT_LIB} INTERFACE "${VOLE_MOLE_LIB}")
