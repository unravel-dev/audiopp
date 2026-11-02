cmake_minimum_required(VERSION 3.8)
cmake_policy(SET CMP0067 NEW)

set( ALSOFT_UTILS OFF CACHE BOOL "Build and install utility programs" FORCE)
set( ALSOFT_EXAMPLES OFF CACHE BOOL "Build and install example programs" FORCE)
set( ALSOFT_TESTS OFF CACHE BOOL "Build and install test programs" FORCE)
set( ALSOFT_INSTALL_CONFIG OFF CACHE BOOL "Install alsoft.conf sample configuration file" FORCE)
set( ALSOFT_INSTALL_HRTF_DATA OFF CACHE BOOL "Install HRTF definition files" FORCE)
set( ALSOFT_INSTALL_AMBDEC_PRESETS OFF CACHE BOOL "Install AmbDec preset files" FORCE)
set( ALSOFT_INSTALL OFF CACHE BOOL "Install headers and libraries" FORCE)
set( ALSOFT_BUILD_IMPORT_LIB OFF CACHE BOOL "Build an import .lib using dlltool (requires sed)" FORCE)
if (BUILD_SHARED_LIBS)
    set( LIBTYPE SHARED CACHE STRING "Build as shared.")
else()
    set( LIBTYPE STATIC CACHE STRING "Build as shared.")
endif()
#if(MINGW)
#	set( ALSOFT_STATIC_LIBGCC ON CACHE BOOL "Force -static-libgcc for static GCC runtimes" FORCE)
#endif()
# Android plays through Oboe, which drives AAudio. Without Oboe openal-soft would quietly fall back to
# OpenSL ES, which Google has deprecated, so a missing checkout fails the build instead.
if(ANDROID)
    set( OBOE_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../oboe CACHE STRING "Source directory for Oboe." FORCE)
    set( ALSOFT_REQUIRE_OBOE ON CACHE BOOL "Require Oboe backend" FORCE)
endif()

add_subdirectory( openal-soft )

# The fmt 11.1.1 that openal-soft 1.24.3 bundles calls malloc and free without including
# <cstdlib>, which newer libc++ (the Android NDK r30 one) no longer includes on the way.
if(TARGET alsoft.fmt AND NOT MSVC)
    target_compile_options(alsoft.fmt PUBLIC $<$<COMPILE_LANGUAGE:CXX>:-include cstdlib>)
endif()

target_include_directories (OpenAL PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/openal-soft/include/AL)

if(MSVC)
    target_compile_options (OpenAL PUBLIC /wd4018 /wd4267 /wd4244)
else()
    target_compile_options (OpenAL PUBLIC -Wno-invalid-offsetof -Wno-language-extension-token -Wno-deprecated-builtins -Wno-type-limits -Wno-switch -Wno-format-extra-args -Wno-format -Wno-conversion -Wno-attributes -Wno-ignored-attributes -Wno-inline)
endif()

