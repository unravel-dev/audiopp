file(GLOB_RECURSE libsrc *.h *.cpp *.hpp *.c *.cc)

if(NOT AUDIOPP_WITH_OPENAL)
    list(FILTER libsrc EXCLUDE REGEX "/impl/openal/")
endif()
if(NOT AUDIOPP_WITH_MINIAUDIO)
    list(FILTER libsrc EXCLUDE REGEX "/impl/miniaudio/")
endif()

add_library(audiopp ${libsrc})

target_include_directories(audiopp
    PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/..
)
set_target_properties(audiopp PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
    POSITION_INDEPENDENT_CODE ON
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_compile_definitions(audiopp PRIVATE
    AUDIOPP_HAS_OPENAL=$<BOOL:${AUDIOPP_WITH_OPENAL}>
    AUDIOPP_HAS_MINIAUDIO=$<BOOL:${AUDIOPP_WITH_MINIAUDIO}>
    AUDIOPP_DEFAULT_BACKEND=${AUDIOPP_DEFAULT_BACKEND}
)

target_link_libraries(audiopp PRIVATE decoders)
if(AUDIOPP_WITH_OPENAL)
    target_link_libraries(audiopp PRIVATE OpenAL)
endif()
if(AUDIOPP_WITH_MINIAUDIO)
    target_link_libraries(audiopp PRIVATE miniaudio)
endif()
