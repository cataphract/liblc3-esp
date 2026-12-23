file(GLOB tests RELATIVE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/test_*.c")
idf_component_register(SRCS "main.c" ${tests} PRIV_INCLUDE_DIRS ../../../xtensa ../../../liblc3/src PRIV_REQUIRES lc3 WHOLE_ARCHIVE)
if(DEFINED ENV{LC3_WERROR})
    target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
endif()
