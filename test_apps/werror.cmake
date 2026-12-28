# With LC3_WERROR in the environment (build.sh), the warnings of a test app are errors
if(DEFINED ENV{LC3_WERROR})
    target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
endif()
