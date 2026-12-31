cmake_minimum_required(VERSION 3.20)
project(DMG-Converter C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
    # Statically link the MSVC runtime so the exe needs no VC++ Redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# ── Decoders ──────────────────────────────────────────────────────────────────
# Downloaded on the first build and built into the program, the same versions on
# every system. SOURCE_SUBDIR points nowhere so only the files are fetched.
include(FetchContent)
function(fetch name url sha)
    FetchContent_Declare(${name} URL ${url} URL_HASH SHA256=${sha} SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR ${${name}_SOURCE_DIR} PARENT_SCOPE)
endfunction()
fetch(miniz https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
      ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5)
fetch(bzip2 https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz
      ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269)
fetch(lzfse https://github.com/lzfse/lzfse/archive/refs/tags/lzfse-1.0.tar.gz
      cf85f373f09e9177c0b21dbfbb427efaedc02d035d2aade65eb58a3cbf9ad267)

# LZMA blocks (Firefox and others) need liblzma; its own build file makes the library.
set(BUILD_SHARED_LIBS OFF)
foreach(tool XZ_TOOL_XZ XZ_TOOL_XZDEC XZ_TOOL_LZMADEC XZ_TOOL_LZMAINFO XZ_TOOL_SCRIPTS XZ_DOC XZ_NLS)
    set(${tool} OFF CACHE BOOL "")
endforeach()
FetchContent_Declare(xz URL https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz
    URL_HASH SHA256=7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789)
FetchContent_MakeAvailable(xz)

add_library(decoders STATIC
    ${miniz_SOURCE_DIR}/miniz.c
    ${bzip2_SOURCE_DIR}/blocksort.c ${bzip2_SOURCE_DIR}/bzlib.c ${bzip2_SOURCE_DIR}/compress.c
    ${bzip2_SOURCE_DIR}/crctable.c ${bzip2_SOURCE_DIR}/decompress.c ${bzip2_SOURCE_DIR}/huffman.c
    ${bzip2_SOURCE_DIR}/randtable.c
    ${lzfse_SOURCE_DIR}/src/lzfse_decode.c ${lzfse_SOURCE_DIR}/src/lzfse_decode_base.c
    ${lzfse_SOURCE_DIR}/src/lzfse_fse.c ${lzfse_SOURCE_DIR}/src/lzvn_decode_base.c)
target_include_directories(decoders PUBLIC
    ${miniz_SOURCE_DIR} ${bzip2_SOURCE_DIR} ${lzfse_SOURCE_DIR}/src)
target_link_libraries(decoders PUBLIC liblzma)
target_include_directories(decoders PUBLIC ${xz_SOURCE_DIR}/src/liblzma/api)
target_compile_definitions(decoders PUBLIC LZMA_API_STATIC)

# ── The program ───────────────────────────────────────────────────────────────
# Shared: the converter and the command line. Only the window differs.
if(WIN32)
    add_executable(DMG-Converter WIN32
        main.cpp cli.cpp dmg-converter.cpp
        gui.cpp             # native Windows window
        app.rc)             # embeds icon.ico as the application icon
    target_link_libraries(DMG-Converter PRIVATE
        decoders ole32 oleaut32 shell32 comdlg32 gdi32 user32 kernel32)
    target_compile_definitions(DMG-Converter PRIVATE UNICODE _UNICODE)
    if(MSVC)
        target_compile_options(DMG-Converter PRIVATE /W3 /MP)
    endif()
else()
    set(FLTK_BUILD_TEST OFF CACHE BOOL "")
    set(FLTK_BUILD_FLUID OFF CACHE BOOL "")
    set(FLTK_BUILD_FLTK_OPTIONS OFF CACHE BOOL "")
    set(FLTK_BUILD_GL OFF CACHE BOOL "")
    set(FLTK_BUILD_FORMS OFF CACHE BOOL "")
    set(FLTK_BACKEND_WAYLAND OFF CACHE BOOL "")   # X11 also runs on Wayland desktops
    set(FLTK_USE_SYSTEM_LIBJPEG OFF CACHE BOOL "")
    set(FLTK_USE_SYSTEM_LIBPNG OFF CACHE BOOL "")
    set(FLTK_USE_SYSTEM_ZLIB OFF CACHE BOOL "")
    FetchContent_Declare(fltk
        URL https://github.com/fltk/fltk/releases/download/release-1.4.1/fltk-1.4.1-source.tar.gz
        URL_HASH SHA256=7d0a5a352fde0beae44a2009c1aca1d6be15d46dd251d1c12cf34d752b429038)
    FetchContent_MakeAvailable(fltk)
    find_package(Threads REQUIRED)
    add_executable(DMG-Converter main.cpp cli.cpp dmg-converter.cpp gui_fltk.cpp)
    target_include_directories(DMG-Converter PRIVATE ${fltk_SOURCE_DIR} ${fltk_BINARY_DIR})
    target_link_libraries(DMG-Converter PRIVATE decoders fltk::fltk Threads::Threads)
endif()
