idf_component_register(SRCS "main.c" PRIV_REQUIRES esp_timer lc3)
# C6_STREAM_FAST in the environment sets lc3_fast_encode for the benchmark streams (see STREAM_FAST in main.c)
if(DEFINED ENV{C6_STREAM_FAST})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE STREAM_FAST=$ENV{C6_STREAM_FAST})
endif()
if(DEFINED ENV{LC3_WERROR})
    target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
endif()
