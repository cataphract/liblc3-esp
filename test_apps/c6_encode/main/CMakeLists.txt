idf_component_register(SRCS "main.c" PRIV_REQUIRES esp_timer lc3)
if(DEFINED ENV{LC3_WERROR})
    target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
endif()
