# ESP-IDF component: liblc3 (Google, Apache-2.0) with the fast integer encoder and decoder for chips without an FPU.
# The upstream tree is under liblc3/; our edits to it are listed in NOTICE.
set(lc3_srcs
    liblc3/src/attdet.c
    liblc3/src/bits.c
    liblc3/src/bwdet.c
    liblc3/src/energy.c
    liblc3/src/lc3.c
    liblc3/src/ltpf.c
    liblc3/src/mdct.c
    liblc3/src/mdct_fx.c
    liblc3/src/plc.c
    liblc3/src/sns.c
    liblc3/src/spec.c
    liblc3/src/tables.c
    liblc3/src/tables_fx.c
    liblc3/src/tns.c
)

# Kernels for Xtensa chips with vector instructions, called from liblc3/src where LC3_XTENSA_SIMD is 1.
if(CONFIG_LC3_XTENSA_SIMD)
    file(GLOB lc3_xt_srcs RELATIVE "${CMAKE_CURRENT_LIST_DIR}" CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/xtensa/*.S" "${CMAKE_CURRENT_LIST_DIR}/xtensa/*.c")
    list(APPEND lc3_srcs ${lc3_xt_srcs})
endif()

# Per-function IRAM/DRAM placement of the code and tables that run every frame (linker.lf.in for the encoder,
# linker_tns.lf.in and linker_ltpf.lf.in for its TNS and LTPF, linker_dec.lf.in for the decoder). The archive name
# depends on the component name, so the fragments are generated.
if(CONFIG_LC3_ENCODER_HOT_IN_IRAM)
    configure_file(linker.lf.in "${CMAKE_CURRENT_BINARY_DIR}/linker.lf" @ONLY)
    set(lc3_ldfragments "${CMAKE_CURRENT_BINARY_DIR}/linker.lf")
endif()
if(CONFIG_LC3_ENCODER_TNS_IN_IRAM)
    configure_file(linker_tns.lf.in "${CMAKE_CURRENT_BINARY_DIR}/linker_tns.lf" @ONLY)
    list(APPEND lc3_ldfragments "${CMAKE_CURRENT_BINARY_DIR}/linker_tns.lf")
endif()
if(CONFIG_LC3_ENCODER_LTPF_IN_IRAM)
    configure_file(linker_ltpf.lf.in "${CMAKE_CURRENT_BINARY_DIR}/linker_ltpf.lf" @ONLY)
    list(APPEND lc3_ldfragments "${CMAKE_CURRENT_BINARY_DIR}/linker_ltpf.lf")
endif()
if(CONFIG_LC3_DECODER_HOT_IN_IRAM)
    configure_file(linker_dec.lf.in "${CMAKE_CURRENT_BINARY_DIR}/linker_dec.lf" @ONLY)
    list(APPEND lc3_ldfragments "${CMAKE_CURRENT_BINARY_DIR}/linker_dec.lf")
endif()

idf_component_register(
    SRCS ${lc3_srcs}
    INCLUDE_DIRS include liblc3/include
    PRIV_INCLUDE_DIRS liblc3/src xtensa
    LDFRAGMENTS ${lc3_ldfragments}
)

# CONFIG_LC3_REFERENCE_PATHS=n leaves out the reference float encoder and decoder, CONFIG_LC3_ENCODER=n and
# CONFIG_LC3_DECODER=n the whole encoder and decoder (see Kconfig); the linker then drops the code and tables that
# nothing references any more (the build must keep -ffunction-sections and --gc-sections, as ESP-IDF does).
foreach(opt REFERENCE_PATHS ENCODER DECODER ENCODER_LTPF XTENSA_SIMD)
    if(CONFIG_LC3_${opt})
        set(lc3_${opt} 1)
    else()
        set(lc3_${opt} 0)
    endif()
endforeach()

# LC3_WERROR in the environment (set by test_apps/bench/bench.py): warnings are errors. ESP-IDF exempts some, named here.
if(DEFINED ENV{LC3_WERROR})
    set(lc3_warnings -Wall -Wextra -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
else()
    set(lc3_warnings -w)
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE -O2 ${lc3_warnings} -DLC3_PLUS=0 -DLC3_PLUS_HR=0
    -DLC3_ENCODER=${lc3_ENCODER} -DLC3_DECODER=${lc3_DECODER} -DLC3_XTENSA_SIMD=${lc3_XTENSA_SIMD})

# LC3_REFERENCE_PATHS and LC3_ENCODER_LTPF also set the size of the encoder state (LC3_ENCODER_MEM_T, lc3_private.h):
# they are exported, so that the components that require this one see the layout the library has.
target_compile_definitions(${COMPONENT_LIB} PUBLIC LC3_REFERENCE_PATHS=${lc3_REFERENCE_PATHS}
    LC3_ENCODER_LTPF=${lc3_ENCODER_LTPF})
