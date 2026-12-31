# WoWVita: the WoW 1.12.1 client for the PS Vita — or, without the VitaSDK toolchain, the same build for a Linux PC (headless GLES,
# used to test the compatibility layer; see platform/src/platform_pc.cpp).
#
#   Vita:  cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake && cmake --build build-vita
#          -> build-vita/VitaWoW.vpk
#   PC:    cmake -S . -B build-pc -DKHR_INCLUDE=<EGL/GLES headers> && cmake --build build-pc   -> build-pc/wowvita_pc
cmake_minimum_required(VERSION 3.16)

if(DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE AND NOT W3D_PC)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()

project(wowvita C CXX)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(COMPAT ${CMAKE_CURRENT_SOURCE_DIR}/platform)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_C_STANDARD 11)

# ------------------------------------------------------------------ shaders: .v.pica -> <name>_shbin.h (GLSL + Cg)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
file(GLOB PICA_SHADERS ${ROOT}/game/source/*.v.pica)
set(SHBIN_HEADERS)
foreach(sh ${PICA_SHADERS})
  get_filename_component(n ${sh} NAME)
  string(REPLACE ".v.pica" "" n ${n})
  add_custom_command(OUTPUT ${GEN}/${n}_shbin.h
    COMMAND ${Python3_EXECUTABLE} -I ${COMPAT}/tools/pica2glsl.py ${sh} ${GEN}
    DEPENDS ${sh} ${COMPAT}/tools/pica2glsl.py
    COMMENT "pica2glsl ${n}")
  list(APPEND SHBIN_HEADERS ${GEN}/${n}_shbin.h)
endforeach()
add_custom_target(shaders DEPENDS ${SHBIN_HEADERS})

# ------------------------------------------------------------------ sources
file(GLOB GAME_SOURCES ${ROOT}/game/source/*.cpp)
file(GLOB NET_SOURCES ${ROOT}/net/*.cpp ${ROOT}/net/offline/*.cpp)   # net/offline: the offline world core (upstream 0.9)
file(GLOB MATHS_SOURCES ${COMPAT}/src/maths/*.c)
file(GLOB DETOUR_SOURCES ${ROOT}/extern/recastnavigation/Detour/Source/*.cpp)   # paths over the walking map (zlib licence)
set(COMPAT_SOURCES
  ${COMPAT}/src/c3d_gl.cpp ${COMPAT}/src/ctru_common.cpp ${COMPAT}/src/ndsp.cpp ${COMPAT}/src/paths.cpp
  ${COMPAT}/src/layout.cpp ${COMPAT}/src/console.cpp ${COMPAT}/src/gxm_replay.cpp ${COMPAT}/src/gxm_direct.cpp)

if(VITA)
  include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
  list(APPEND COMPAT_SOURCES ${COMPAT}/src/platform_vita.cpp)
  set(EXE wowvita)
else()
  list(APPEND COMPAT_SOURCES ${COMPAT}/src/platform_pc.cpp)
  set(EXE wowvita_pc)
endif()

add_executable(${EXE} ${GAME_SOURCES} ${NET_SOURCES} ${COMPAT_SOURCES} ${MATHS_SOURCES} ${DETOUR_SOURCES})
add_dependencies(${EXE} shaders)
# vita-elf-create needs ~4 KB of room between the end of the code segment and the data segment (placed at the next 64 KB
# boundary); when a build's code ends within that last 4 KB it fails ("Cannot allocate 4064 bytes for SCE data ... segment 1
# overlaps"). The CI retries with -DW3D_TEXT_PAD=12288: a block of code-segment padding that moves the end out of the zone.
set(W3D_TEXT_PAD "0" CACHE STRING "bytes of padding in the code segment (see above)")
if(W3D_TEXT_PAD GREATER 0)
  file(WRITE ${CMAKE_BINARY_DIR}/text_pad.c "__attribute__((used, section(\".text.w3dpad\"))) const unsigned char w3d_text_pad[${W3D_TEXT_PAD}] = {1};\n")
  target_sources(${EXE} PRIVATE ${CMAKE_BINARY_DIR}/text_pad.c)
endif()
target_include_directories(${EXE} PRIVATE ${COMPAT}/include ${GEN} ${ROOT}/game/source ${ROOT}/net ${ROOT}/common
                           ${ROOT}/extern/recastnavigation/Detour/Include)
# faster world streaming: glued reads + a second IO worker sharing the descriptors (game/source/streamer.cpp)
target_compile_definitions(${EXE} PRIVATE W3D_IO_FAST=1)
# the CI run number (vita.yml passes it): in the VPK's name and the first lines of perf_events.txt
set(W3D_BUILD_NUM "0" CACHE STRING "build number shown in the log")
target_compile_definitions(${EXE} PRIVATE W3D_BUILD_NUM=${W3D_BUILD_NUM})
# WoWVita Lite: online play and the small built-in offline sample only (no world pack in the VPK, the single-player
# world packs are not read), its own title so it installs next to the full WoWVita
option(W3D_LITE "build WoWVita Lite" OFF)
if(W3D_LITE)
  target_compile_definitions(${EXE} PRIVATE W3D_LITE=1)
endif()

# The 3DS build: -O3 -ffast-math -fno-finite-math-only, no RTTI / exceptions
set(GAME_FLAGS -O2 -ffast-math -fno-finite-math-only -Wall -Wno-psabi -Wno-unused-function -Wno-unused-variable)
target_compile_options(${EXE} PRIVATE ${GAME_FLAGS} $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti -fno-exceptions>)
target_link_options(${EXE} PRIVATE -Wl,--wrap=fopen,--wrap=open,--wrap=mkdir,--wrap=remove,--wrap=rename,--wrap=stat
  # stdout -> the touch-screen text console (console.cpp)
  -Wl,--wrap=printf,--wrap=vprintf,--wrap=puts,--wrap=putchar)

# the GL library's calls to the graphics chip pass by us: the frame replay writes them down (gxm_replay.cpp), the draws without the
# library learn from them (gxm_direct.hpp). W3D_GXM_MOCK: the same on a PC, against a pretend chip (game/tests/gxm_mock.cpp)
if(VITA OR W3D_GXM_MOCK)
foreach(f IN ITEMS SetCullMode SetFrontDepthFunc SetBackDepthFunc SetFrontDepthWriteEnable SetBackDepthWriteEnable SetFrontDepthBias SetBackDepthBias SetFrontPolygonMode SetBackPolygonMode SetFrontStencilRef SetBackStencilRef SetFrontStencilFunc SetBackStencilFunc SetFrontFragmentProgramEnable SetBackFragmentProgramEnable SetVertexDefaultUniformBuffer SetFragmentDefaultUniformBuffer SetVertexUniformBuffer SetFragmentUniformBuffer SetVertexStream SetVertexTexture SetFragmentTexture SetVertexProgram SetFragmentProgram SetRegionClip SetViewport Draw DrawPrecomputed ReserveVertexDefaultUniformBuffer ReserveFragmentDefaultUniformBuffer BeginScene EndScene)
  target_link_options(${EXE} PRIVATE -Wl,--wrap=sceGxm${f})
endforeach()
endif()
if(W3D_GXM_MOCK)
  target_compile_definitions(${EXE} PRIVATE W3D_GXM_MOCK)
  target_sources(${EXE} PRIVATE ${ROOT}/game/tests/gxm_mock.cpp)
  set_source_files_properties(${COMPAT}/src/c3d_gl.cpp PROPERTIES COMPILE_OPTIONS "-include;${ROOT}/game/tests/gxm_mock.h")
endif()
if(VITA)
  # vita-elf-create appends its SCE module data after segment 0 (the code); when the code happens to end just before the
  # data segment's 64 KB boundary there is no room ("Cannot allocate ... segment 1 overlaps", a crash). The pad (read-only
  # data, at the end of the code segment) moves that end; change W3D_ELF_PAD if the error ever comes back.
  set(W3D_ELF_PAD "45056" CACHE STRING "bytes of read-only padding at the end of the code segment")
  target_compile_definitions(${EXE} PRIVATE W3D_ELF_PAD=${W3D_ELF_PAD})
  # WoWVita: -O3 on the Vita (the 3DS build's level; the game is CPU-bound there too)
  target_compile_options(${EXE} PRIVATE -mcpu=cortex-a9 -mfpu=neon -O3)
  # Link-time optimisation: the compiler optimises across files. -DW3D_LTO=OFF builds as before, to compare.
  option(W3D_LTO "link-time optimisation" ON)
  if(W3D_LTO)
    target_compile_options(${EXE} PRIVATE -flto)
    target_link_options(${EXE} PRIVATE -flto=auto -mcpu=cortex-a9 -mfpu=neon -O3 -ffast-math -fno-finite-math-only)
  endif()
  target_link_libraries(${EXE}
    vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub SceKernelDmacMgr_stub
    SceAppMgr_stub SceAppUtil_stub SceAudio_stub SceCtrl_stub SceTouch_stub SceCommonDialog_stub SceDisplay_stub
    SceGxm_stub SceIme_stub SceNet_stub SceNetCtl_stub SceSysmodule_stub SceLibKernel_stub SceKernelThreadMgr_stub
    SceIofilemgr_stub ScePower_stub ScePgf_stub SceRtc_stub pthread m stdc++)

  # the shader cache's key includes the vitaGL library the build links: a new vitaGL never reads an older one's shaders
  find_file(W3D_VGL_LIB libvitaGL.a PATHS "$ENV{VITASDK}/arm-vita-eabi/lib" NO_DEFAULT_PATH)
  if(W3D_VGL_LIB)
    file(MD5 "${W3D_VGL_LIB}" W3D_VGL_MD5)
    string(SUBSTRING "${W3D_VGL_MD5}" 0 12 W3D_VGL_MD5)
    target_compile_definitions(${EXE} PRIVATE W3D_VGL_TAG="${W3D_VGL_MD5}")
  endif()

  if(W3D_LITE)
    set(VITA_APP_NAME "VitaWoW Lite")
    set(VITA_TITLEID "WOWV00002")
    set(W3D_VPK VitaWoWLite.vpk)
    set(W3D_PACK_FILES "")
  else()
    set(VITA_APP_NAME "VitaWoW")
    set(VITA_TITLEID "WOWV00001")
    set(W3D_VPK VitaWoW.vpk)
    set(W3D_PACK_FILES FILE ${ROOT}/data/offline_ek.w3do offline_ek.w3do)
  endif()
  set(VITA_VERSION "01.00")
  # VitaSDK samples require indexed PNGs up to 420 KB for installation.
  foreach(asset IN ITEMS icon0.png livearea/contents/bg.png livearea/contents/startup.png)
    set(image_path "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/${asset}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${image_path}")
    file(SIZE "${image_path}" image_size)
    file(READ "${image_path}" header LIMIT 29 HEX)
    if(image_size GREATER 420000 OR NOT header MATCHES "^89504e470d0a1a0a0000000d49484452................0803000000$")
      message(FATAL_ERROR "${asset} must be a non-interlaced indexed PNG-8 up to 420 KB")
    endif()
  endforeach()
  # 450 MB of the 512 MB for the game (vitaGL keeps textures in CDRAM where it can)
  set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
  vita_create_self(eboot.bin ${EXE} UNSAFE)
  vita_create_vpk(${W3D_VPK} ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME ${VITA_APP_NAME}
    # a small synthetic test region (built by converter: w3dconv --synthetic)
    FILE ${ROOT}/data/synth.w3dp synth.w3dp
    FILE ${ROOT}/tools/questdb/questdb.bin questdb.bin
    ${W3D_PACK_FILES}
    FILE ${ROOT}/data/lang_deDE.txt lang_deDE.txt
    FILE ${ROOT}/data/lang_esES.txt lang_esES.txt
    FILE ${ROOT}/data/lang_frFR.txt lang_frFR.txt
    FILE ${ROOT}/data/lang_ptBR.txt lang_ptBR.txt
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png sce_sys/icon0.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
else()
  if(NOT KHR_INCLUDE)
    set(KHR_INCLUDE ${COMPAT}/tools/khr/include)
  endif()
  target_include_directories(${EXE} PRIVATE ${KHR_INCLUDE})
  # -U_FORTIFY_SOURCE: Ubuntu turns printf into __printf_chk, which the console wrap would not see
  target_compile_options(${EXE} PRIVATE -g -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0)
  target_link_libraries(${EXE} :libEGL.so.1 :libGLESv2.so.2 pthread m)
endif()
