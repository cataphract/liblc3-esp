file(GLOB tests RELATIVE "${CMAKE_CURRENT_LIST_DIR}" CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/test_*.c")
idf_component_register(SRCS "main.c" ${tests} PRIV_INCLUDE_DIRS ../../../s3 ../../../liblc3/src PRIV_REQUIRES lc3)
