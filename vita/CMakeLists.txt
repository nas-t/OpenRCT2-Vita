# OpenRCT2 for the PlayStation Vita. Separate from the main project, because
# none of its platform detection, installation or dependency search fits here.
# Use build.sh, or see ../readme.md.
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "")
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

project(OpenRCT2 C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(TITLE_ID "ORCT00002")
set(APP_VERSION "01.00")
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(JSON_INCLUDE_DIR "" CACHE PATH "Folder that contains nlohmann/json.hpp")
option(ENABLE_SCRIPTING "Plugins, with the QuickJS engine" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(DEBUG_INFO "-g1" CACHE STRING "-g1: names and lines for VitaDbg. -g: variables too")
set(ARCH_FLAGS "-mtune=cortex-a9 -mfpu=neon -ftree-vectorize -fno-strict-overflow ${DEBUG_INFO}")
string(APPEND ARCH_FLAGS " -fmacro-prefix-map=${ROOT}/=") # no folders of the PC in error messages
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${ARCH_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${ARCH_FLAGS} -fno-char8_t -w -fpermissive")
set(OPTIMISATION "-O2" CACHE STRING "")
set(CMAKE_C_FLAGS_RELEASE "${OPTIMISATION} -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "${OPTIMISATION} -DNDEBUG")

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS "${ROOT}/src/openrct2/*.cpp")
file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS "${ROOT}/src/openrct2-ui/*.cpp")
list(FILTER CORE_SOURCES EXCLUDE REGEX "_pch\\.cpp$")
list(FILTER UI_SOURCES EXCLUDE REGEX "_pch\\.cpp$|/engines/opengl/")

execute_process(COMMAND git -C "${ROOT}" describe --tags --abbrev=0 OUTPUT_VARIABLE TAG OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT TAG)
  set(TAG "v0.5.8") # the version this port is based on, the repository of the port has no tags
endif()
execute_process(COMMAND git -C "${ROOT}" rev-parse --short HEAD OUTPUT_VARIABLE SHA OUTPUT_STRIP_TRAILING_WHITESPACE)
set_source_files_properties("${ROOT}/src/openrct2/Version.cpp" PROPERTIES COMPILE_DEFINITIONS
  "OPENRCT2_VERSION_TAG=\"${TAG}\";OPENRCT2_BRANCH=\"vita\";OPENRCT2_COMMIT_SHA1_SHORT=\"${SHA}\"")

option(ENABLE_LTO "Optimise across files. Many small functions are in other files than their callers" ON)
if(ENABLE_LTO)
  set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -flto=16 -fno-fat-lto-objects")
  set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -flto=16 -fno-fat-lto-objects")
  set(CMAKE_AR "${CMAKE_CXX_COMPILER_AR}")
  set(CMAKE_RANLIB "${CMAKE_CXX_COMPILER_RANLIB}")
  # The linker replaces functions of libraries with these, which it can not see in LTO objects.
  set_source_files_properties("${ROOT}/src/openrct2/platform/VitaMalloc.cpp" "${ROOT}/src/openrct2/platform/Platform.Vita.cpp"
    "${ROOT}/src/openrct2-ui/Ui.cpp" PROPERTIES COMPILE_OPTIONS "-fno-lto")
endif()

add_library(orct2 STATIC ${CORE_SOURCES})
target_include_directories(orct2 PUBLIC
  "${ROOT}/src" "${ROOT}/src/thirdparty" "${JSON_INCLUDE_DIR}"
  "${VITASDK}/arm-vita-eabi/include/freetype2" "${VITASDK}/arm-vita-eabi/include/SDL2")
target_compile_definitions(orct2 PUBLIC
  DEBUG=0 DISABLE_NETWORK DISABLE_HTTP DISABLE_VERSION_CHECKER JSON_HAS_FILESYSTEM=0 DOCDIR="app0:doc")
if(ENABLE_SCRIPTING)
  target_sources(orct2 PRIVATE "${ROOT}/src/thirdparty/quickjs-ng/quickjs-amalgam.c")
  target_include_directories(orct2 PUBLIC "${ROOT}/src/thirdparty/quickjs-ng")
  target_compile_definitions(orct2 PUBLIC ENABLE_SCRIPTING)
endif()

set(VITAGL_LIBRARY "vitaGL" CACHE STRING "Another build of vitaGL, for example one without its start picture")
add_executable(openrct2 ${UI_SOURCES})
target_link_libraries(openrct2 PRIVATE
  orct2
  ${VITAGL_LIBRARY} vitashark SceShaccCgExt mathneon
  SDL2 FLAC vorbisfile vorbis ogg speexdsp
  freetype png16 zip bz2 lzma zstd crypto z
  # libstdc++ refers to it with weak symbols, which would stay empty.
  -Wl,--whole-archive pthread -Wl,--no-whole-archive stdc++ m
  SceDisplay_stub SceCtrl_stub SceAudio_stub SceAudioIn_stub SceSysmodule_stub SceGxm_stub SceCommonDialog_stub
  SceAppUtil_stub SceAppMgr_stub SceTouch_stub SceHid_stub SceMotion_stub SceIme_stub ScePower_stub SceCamera_stub
  SceProcessmgr_stub SceKernelDmacMgr_stub SceRtc_stub SceNet_stub SceNetCtl_stub SceVshBridge_stub
  SceIofilemgr_stub SceLibKernel_stub SceSysmem_stub SceKernelThreadMgr_stub
  SceShaccCg_stub_weak taihen_stub)

# vita-elf-create appends the module info (about 4 KB) to the code segment without checking
# that it ends before the data segment. Keep a gap, or the build fails depending on the code size.
target_link_options(openrct2 PRIVATE "-Wl,--defsym,__sce_headroom=0x4000" "-Wl,--wrap=RAND_bytes"
  "-Wl,-u,__wrap___malloc_lock" "-Wl,--wrap=__malloc_lock" "-Wl,--wrap=__malloc_unlock")

option(COMPILE_SHADERS "Extended permissions, which only the compiler for changed shaders needs, see readme.md" OFF)
if(COMPILE_SHADERS)
  set(PERMISSIONS UNSAFE)
endif()
vita_create_self(eboot.bin openrct2 ${PERMISSIONS} STRIPPED)

# The data files are added by pack.py. ATTRIBUTE2=12 raises the memory of the
# application from 256 to 365 MB.
add_custom_command(OUTPUT param.sfo
  COMMAND ${VITA_MKSFOEX} -d ATTRIBUTE2=12 -s APP_VER=${APP_VERSION} -s TITLE_ID=${TITLE_ID} OpenRCT2 param.sfo VERBATIM)
add_custom_target(sfo ALL DEPENDS param.sfo)
