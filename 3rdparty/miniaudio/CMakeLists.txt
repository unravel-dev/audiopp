cmake_minimum_required(VERSION 3.8)

# miniaudio 0.11.26, the single header from https://github.com/mackron/miniaudio at 877ea4a7.
# Always static: audiopp is the only thing that talks to it.
add_library(miniaudio STATIC miniaudio.c)

target_include_directories(miniaudio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Public: these change the layout of its structs, so whoever includes the header needs them too.
# audiopp has its own decoders, and the engine's sounds come from memory, so no resource manager.
target_compile_definitions(miniaudio PUBLIC
    MA_NO_DECODING
    MA_NO_ENCODING
    MA_NO_GENERATION
    MA_NO_RESOURCE_MANAGER
)

set_target_properties(miniaudio PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

if(MSVC)
    target_compile_options(miniaudio PRIVATE /w)
else()
    target_compile_options(miniaudio PRIVATE -w)
endif()

# Everything else it loads at run time, from each system's audio library on.
if(UNIX AND NOT ANDROID AND NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
elseif(ANDROID)
    target_link_libraries(miniaudio PUBLIC ${CMAKE_DL_LIBS} m)
endif()
