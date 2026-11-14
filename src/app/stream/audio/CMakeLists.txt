target_sources(moonlight-lib PRIVATE session_audio.c)
if (HAVE_AC3_ENCODER)
    target_sources(moonlight-lib PRIVATE ac3_encoder.c)
endif ()
