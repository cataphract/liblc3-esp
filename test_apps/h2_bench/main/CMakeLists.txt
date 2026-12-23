set(data ../../../test/bench_data)
idf_component_register(SRCS "main.c" PRIV_REQUIRES esp_timer lc3
    EMBED_FILES ${data}/music_48_2.s16 ${data}/speech_48_2.s16 ${data}/speech_16_1.s16 ${data}/d48s_music.lc3
                ${data}/d48s_speech.lc3 ${data}/d48s_75_music.lc3 ${data}/d16m_speech.lc3)
if(DEFINED ENV{LC3_WERROR})
    target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Werror=extra -Werror=unused-function -Werror=unused-variable
        -Werror=unused-but-set-variable -Werror=deprecated-declarations)
endif()
