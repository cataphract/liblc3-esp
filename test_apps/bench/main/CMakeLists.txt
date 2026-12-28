set(data ../../../test/bench_data)
set(srcs main.c synth.c)
if(CONFIG_LC3_XTENSA_SIMD AND NOT CONFIG_BENCH_IN_QEMU)
    list(APPEND srcs clobber.c)
endif()
idf_component_register(SRCS ${srcs} PRIV_REQUIRES esp_timer lc3
    EMBED_FILES ${data}/music_48_2.s16 ${data}/speech_48_2.s16 ${data}/speech_16_1.s16 ${data}/d48s_music.lc3
                ${data}/d48s_speech.lc3 ${data}/d48s_75_music.lc3 ${data}/d16m_speech.lc3)
include(../../werror.cmake)
