file(GLOB recordings ../../../test/bench_data/*.s16 ../../../test/bench_data/*.lc3)
set(srcs main.c synth.c)
if(CONFIG_LC3_XTENSA_SIMD)
    list(APPEND srcs clobber.c)
endif()
idf_component_register(SRCS ${srcs} PRIV_REQUIRES esp_timer lc3 EMBED_FILES ${recordings})
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
    -Werror=unused-but-set-variable -Werror=deprecated-declarations)
