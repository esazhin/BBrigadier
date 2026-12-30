cmake_minimum_required(VERSION 3.21)
# the version is written once for the builds: plugin.json (the CLAP descriptor's own copy is checked against it)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugin.json" _PJ)
string(JSON BB_VERSION GET "${_PJ}" version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../plugin.json" "${CMAKE_CURRENT_SOURCE_DIR}/clap_entry.cpp")
project(BBrigadier VERSION ${BB_VERSION} LANGUAGES C CXX)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/clap_entry.cpp" _CE)
string(FIND "${_CE}" "\"\", \"\", \"\", \"${PROJECT_VERSION}\"," _AT)
if (_AT EQUAL -1)
    message(FATAL_ERROR "desktop/clap_entry.cpp's version is not plugin.json's ${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# Paths (overridable via -D...)
get_filename_component(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(BBRIGADIER_SDK_DIR "${PROJECT_ROOT}/external/mpc-sdk" CACHE PATH "inMusic MPC SDK root")
set(BBRIGADIER_EXT "${PROJECT_ROOT}/external" CACHE PATH "Local dependencies (clap, sst-*)")
set(CLAP_SDK_ROOT "${BBRIGADIER_EXT}/clap" CACHE PATH "CLAP SDK root")
set(VST3_SDK_ROOT "${PROJECT_ROOT}/external/vst3sdk" CACHE PATH "Steinberg VST3 SDK root")
set(WIN_DEPS_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/build-win-deps" CACHE PATH "Static Windows Cairo prefix (include/, lib/)")
set(ASSET_OUT_DIR "${CMAKE_BINARY_DIR}/out" CACHE PATH "Output directory for built plugins")

set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_COPY_AFTER_BUILD OFF CACHE BOOL "" FORCE)
set(CLAP_SUPPORTS_ALL_NOTE_EXPRESSIONS ON CACHE BOOL "" FORCE)

add_subdirectory("${PROJECT_ROOT}/external/clap-wrapper" "${CMAKE_BINARY_DIR}/clap-wrapper" EXCLUDE_FROM_ALL)

# ---- Core CLAP implementation static library (single source of truth: desktop/clap_entry.cpp) ----
add_library(bbrigadier-impl STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/clap_entry.cpp"
)

target_compile_definitions(bbrigadier-impl PRIVATE
    EXCITEBBD_DESKTOP=1
    EXCITEBBD_HQ=1
    EXCITEBBD_NO_CLAP_EXPORT=1
    FMT_HEADER_ONLY=1
    SIMDE_UNAVAILABLE=1
    NDEBUG
)

target_include_directories(bbrigadier-impl PRIVATE
    "${BBRIGADIER_SDK_DIR}/framework"
    "${PROJECT_ROOT}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_include_directories(bbrigadier-impl SYSTEM PRIVATE
    "${BBRIGADIER_EXT}/sst-filters/include"
    "${BBRIGADIER_EXT}/sst-basic-blocks/include"
    "${BBRIGADIER_EXT}/sst-effects/include"
    "${PROJECT_ROOT}/external/CloudSeedCore"
    "${PROJECT_ROOT}/external/fmt/include"
)

target_link_libraries(bbrigadier-impl PUBLIC
    clap
    clap-wrapper-extensions
)

if (MSVC)
    target_compile_options(bbrigadier-impl PRIVATE /O2 /Zc:__cplusplus /bigobj /wd4244 /wd4267 /wd4305 /wd4996)
    target_compile_definitions(bbrigadier-impl PRIVATE _USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(bbrigadier-impl PRIVATE
        -O2 -fno-math-errno -fno-trapping-math -march=x86-64-v2
        -Wall -Wextra -Wno-unused-parameter
    )
    if (CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        target_compile_options(bbrigadier-impl PRIVATE -fno-char8_t)
    endif()
endif()

# ---- Platform GUI & Cairo linking ----
if (WIN32)
    if (EXISTS "${WIN_DEPS_PREFIX}/include/cairo/cairo.h")
        message(STATUS "BBrigadier: linking static Windows Cairo + FreeType from ${WIN_DEPS_PREFIX}")
        target_compile_definitions(bbrigadier-impl PRIVATE CAIRO_WIN32_STATIC_BUILD=1)
        target_include_directories(bbrigadier-impl SYSTEM PRIVATE
            "${WIN_DEPS_PREFIX}/include"
            "${WIN_DEPS_PREFIX}/include/freetype2"
        )
        target_link_libraries(bbrigadier-impl PUBLIC
            "${WIN_DEPS_PREFIX}/lib/libcairo.a"
            "${WIN_DEPS_PREFIX}/lib/libfreetype.a"
            "${WIN_DEPS_PREFIX}/lib/libpixman-1.a"
            "${WIN_DEPS_PREFIX}/lib/libpng16.a"
            "${WIN_DEPS_PREFIX}/lib/libz.a"
            gdi32 msimg32 user32 ole32 shell32 uuid shlwapi
        )
    else()
        find_package(PkgConfig QUIET)
        find_library(CAIRO_LIB NAMES cairo libcairo REQUIRED)
        find_library(FREETYPE_LIB NAMES freetype libfreetype REQUIRED)
        find_path(CAIRO_INC NAMES cairo/cairo.h REQUIRED)
        find_path(FREETYPE_INC NAMES ft2build.h PATH_SUFFIXES freetype2 REQUIRED)
        target_include_directories(bbrigadier-impl SYSTEM PRIVATE "${CAIRO_INC}" "${FREETYPE_INC}")
        target_link_libraries(bbrigadier-impl PUBLIC "${CAIRO_LIB}" "${FREETYPE_LIB}" gdi32 msimg32 user32 ole32 shell32 uuid shlwapi)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
    pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
    pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
    target_link_libraries(bbrigadier-impl PUBLIC PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11 pthread)
endif()

# Windows: version number, name and description in the file's Properties (both plugin files)
set(BB_WIN_RC "")
if (WIN32)
    enable_language(RC)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/version.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/version.rc" @ONLY)
    set(BB_WIN_RC "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
endif()

# Helper to enforce self-contained static C++/GCC/winpthread runtime on MinGW / Linux
function(bbrigadier_apply_link_flags tgt)
    if (MINGW)
        target_link_options(${tgt} PRIVATE
            -static
            -static-libgcc
            -static-libstdc++
        )
        set_target_properties(${tgt} PROPERTIES PREFIX "")
    elseif (UNIX AND NOT APPLE)
        target_link_options(${tgt} PRIVATE -static-libstdc++ -static-libgcc)
    endif()
endfunction()

# ---- 1. CLAP target ----
add_library(bbrigadier_clap MODULE "${CMAKE_CURRENT_SOURCE_DIR}/clap_export.cpp" ${BB_WIN_RC})
target_link_libraries(bbrigadier_clap PRIVATE bbrigadier-impl)
target_add_clap_configuration(
    TARGET bbrigadier_clap
    OUTPUT_NAME "BBrigadier"
    BUNDLE_IDENTIFIER "org.excitebbd.excitebbd.clap"
    BUNDLE_VERSION "${PROJECT_VERSION}"
)
set_target_properties(bbrigadier_clap PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${ASSET_OUT_DIR}/CLAP"
    RUNTIME_OUTPUT_DIRECTORY "${ASSET_OUT_DIR}/CLAP"
)
bbrigadier_apply_link_flags(bbrigadier_clap)

# ---- 2. VST3 target (via clap-wrapper) ----
add_library(bbrigadier_vst3 MODULE "${CMAKE_CURRENT_SOURCE_DIR}/clap_export.cpp" ${BB_WIN_RC})
target_link_libraries(bbrigadier_vst3 PRIVATE bbrigadier-impl)
target_add_vst3_wrapper(
    TARGET bbrigadier_vst3
    OUTPUT_NAME "BBrigadier"
    BUNDLE_IDENTIFIER "org.excitebbd.excitebbd.vst3"
    BUNDLE_VERSION "${PROJECT_VERSION}"
    SUPPORTS_ALL_NOTE_EXPRESSIONS TRUE
    WINDOWS_FOLDER_VST3 TRUE
    ASSET_OUTPUT_DIRECTORY "${ASSET_OUT_DIR}/VST3"
)
bbrigadier_apply_link_flags(bbrigadier_vst3)

# <bundle>/Contents/Resources: factory presets, samples, the parameter guide (Content/) and moduleinfo.json (what the plugin is, so
# that a host can list it without loading it). Content is made afresh: copying over it kept files that had been renamed since
# (1.1.1 shipped 8 samples twice).
set(MI "${VST3_SDK_ROOT}/public.sdk")
add_executable(bb_moduleinfotool
    "${MI}/samples/vst-utilities/moduleinfotool/source/main.cpp"
    "${MI}/source/vst/moduleinfo/moduleinfocreator.cpp"
    "${MI}/source/vst/moduleinfo/moduleinfoparser.cpp"
    "${MI}/source/vst/hosting/module.cpp"
    "${MI}/source/vst/utility/stringconvert.cpp"
    "${MI}/source/vst/hosting/module_$<IF:$<BOOL:${WIN32}>,win32,linux>.cpp"
)
target_link_libraries(bb_moduleinfotool PRIVATE base-sdk-vst3)
bbrigadier_apply_link_flags(bb_moduleinfotool)
set(MI_RUN bb_moduleinfotool)
if (WIN32)
    target_link_libraries(bb_moduleinfotool PRIVATE ole32 uuid shell32)
    target_link_options(bb_moduleinfotool PRIVATE -municode)
    if (CMAKE_CROSSCOMPILING)
        find_program(WINE NAMES wine REQUIRED)               # (the tool loads the plugin it describes)
        set(MI_RUN ${CMAKE_COMMAND} -E env WINEDEBUG=-all "${WINE}" $<TARGET_FILE:bb_moduleinfotool>)
    endif()
endif()

# the VST3 test host (not part of the plugin): cmake --build <dir> --target bb_vst3_play, then bb_vst3_play <BBrigadier.vst3>
add_executable(bb_vst3_play EXCLUDE_FROM_ALL
    "${PROJECT_ROOT}/tools/vst3_play.cpp"
    "${MI}/source/vst/hosting/module.cpp"
    "${MI}/source/vst/hosting/module_$<IF:$<BOOL:${WIN32}>,win32,linux>.cpp"
    "${MI}/source/vst/hosting/hostclasses.cpp"
    "${MI}/source/vst/hosting/pluginterfacesupport.cpp"
    "${MI}/source/vst/hosting/eventlist.cpp"
    "${MI}/source/vst/hosting/parameterchanges.cpp"
    "${MI}/source/vst/hosting/processdata.cpp"
    "${MI}/source/common/memorystream.cpp"
    "${MI}/source/vst/utility/stringconvert.cpp"
)
target_link_libraries(bb_vst3_play PRIVATE base-sdk-vst3)
bbrigadier_apply_link_flags(bb_vst3_play)
if (WIN32)
    target_link_libraries(bb_vst3_play PRIVATE ole32 uuid shell32)
endif()

set(BB_RES "$<TARGET_FILE_DIR:bbrigadier_vst3>/../Resources")
add_custom_target(bbrigadier_presets
    DEPENDS bbrigadier_vst3 bb_moduleinfotool
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${BB_RES}/Content"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BB_RES}/Content"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_ROOT}/Content" "${BB_RES}/Content"
    COMMAND ${CMAKE_COMMAND} -E rm -f "${BB_RES}/moduleinfo.json"
    COMMAND ${MI_RUN} -create -version "${PROJECT_VERSION}" -path "${ASSET_OUT_DIR}/VST3/BBrigadier.vst3" -output "${BB_RES}/moduleinfo.json"
    COMMENT "BBrigadier.vst3: presets, samples, guide, moduleinfo.json"
    VERBATIM
)

add_custom_target(bbrigadier_all DEPENDS bbrigadier_clap bbrigadier_presets)
