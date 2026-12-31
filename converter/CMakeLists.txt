cmake_minimum_required(VERSION 3.20)
project(w3dconv CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
# Pass -DFETCHCONTENT_SOURCE_DIR_<NAME>=/path to use local checkouts.
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm GIT_TAG 1.0.1 GIT_SHALLOW TRUE
                     SOURCE_SUBDIR do-not-add)
FetchContent_Declare(meshoptimizer GIT_REPOSITORY https://github.com/zeux/meshoptimizer GIT_TAG v0.22 GIT_SHALLOW TRUE
                     SOURCE_SUBDIR do-not-add)
FetchContent_Declare(rgetc1 GIT_REPOSITORY https://github.com/richgel999/rg-etc1 GIT_TAG master GIT_SHALLOW TRUE
                     SOURCE_SUBDIR do-not-add)
# WoWee (MIT): only the format parsers are compiled, none of the renderer.
FetchContent_Declare(wowee GIT_REPOSITORY https://github.com/Kelsidavis/WoWee GIT_TAG master GIT_SHALLOW TRUE
                     SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(glm meshoptimizer rgetc1 wowee)

# StormLib (MIT): read the client's MPQ archives directly, no extraction step.
option(W3D_CASC "Read the modern client (WoW Forever) through CascLib" OFF)   # WoWVita: WoW Forever (CASC) data not used; net/forever is not in this repo
if(W3D_CASC)
  enable_language(C)
endif()
option(W3D_STORMLIB "Read MPQ archives directly via StormLib" ON)
if(W3D_STORMLIB)
  set(STORM_USE_BUNDLED_LIBRARIES ON CACHE BOOL "" FORCE)
  set(STORM_SKIP_INSTALL ON CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(stormlib GIT_REPOSITORY https://github.com/ladislav-zezula/StormLib GIT_TAG master GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(stormlib)
endif()

file(GLOB MESHOPT_SRC ${meshoptimizer_SOURCE_DIR}/src/*.cpp)
# Recast/Detour (zlib licence, vendored): the walking map, as the vanilla server builds it (src/navmesh.cpp)
set(RECAST_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../extern/recastnavigation)
file(GLOB RECAST_SRC ${RECAST_DIR}/Recast/Source/*.cpp ${RECAST_DIR}/Detour/Source/*.cpp)

# Converter core as a static library: the tool and the tests link it.
add_library(w3dcore STATIC
  src/pack.cpp src/navmesh.cpp src/mpq.cpp src/texture.cpp src/model.cpp src/terrain.cpp src/grass.cpp src/synthetic.cpp src/wmo.cpp
  src/creature_model.cpp src/creatures.cpp src/items.cpp src/spells.cpp src/spelltext.cpp src/progress.cpp src/ui.cpp src/ui_font.cpp src/texts.cpp src/sound.cpp src/dungeon.cpp src/liquid.cpp src/all.cpp src/crashguard.cpp src/glue.cpp src/spellfx.cpp src/skybox.cpp src/water_light.cpp src/farlod.cpp src/farobj.cpp src/m2_fix.cpp src/modern_adt.cpp src/forever_data.cpp src/casc_source.cpp
  ${MESHOPT_SRC}
  ${RECAST_SRC}
  ${rgetc1_SOURCE_DIR}/rg_etc1.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/adt_loader.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/adt_alpha.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/m2_loader.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/blp_loader.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/wmo_loader.cpp
  ${wowee_SOURCE_DIR}/src/pipeline/wdt_loader.cpp
  ${wowee_SOURCE_DIR}/src/core/logger.cpp)
target_include_directories(w3dcore PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/../common
  ${CMAKE_CURRENT_SOURCE_DIR}/extern/minimp3
  ${glm_SOURCE_DIR}
  ${meshoptimizer_SOURCE_DIR}/src
  ${RECAST_DIR}/Recast/Include
  ${RECAST_DIR}/Detour/Include
  ${rgetc1_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/extern/stb
  ${wowee_SOURCE_DIR}/include)
target_compile_definitions(w3dcore PUBLIC GLM_ENABLE_EXPERIMENTAL)
if(W3D_CASC)
  set(CASC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../net/forever/extern/casclib/src)
  file(GLOB CASC_SRC ${CASC_DIR}/common/*.cpp ${CASC_DIR}/hashes/*.cpp ${CASC_DIR}/overwatch/apm.cpp ${CASC_DIR}/overwatch/cmf.cpp
       ${CASC_DIR}/overwatch/aes.cpp ${CASC_DIR}/Casc*.cpp)
  set(CASC_C ${CASC_DIR}/jenkins/lookup3.c ${CASC_DIR}/zlib/adler32.c ${CASC_DIR}/zlib/crc32.c ${CASC_DIR}/zlib/inffast.c
      ${CASC_DIR}/zlib/inflate.c ${CASC_DIR}/zlib/inftrees.c ${CASC_DIR}/zlib/zutil.c)
  add_library(w3dcasc STATIC ${CASC_SRC} ${CASC_C})
  target_include_directories(w3dcasc PUBLIC ${CASC_DIR})
  target_compile_definitions(w3dcasc PUBLIC CASCLIB_NO_AUTO_LINK_LIBRARY CASCLIB_NODEBUG)
  target_compile_options(w3dcasc PRIVATE -w)
  target_link_libraries(w3dcore PUBLIC w3dcasc)
  if(WIN32 OR MINGW)
    target_link_libraries(w3dcasc PUBLIC ws2_32 wininet bcrypt)
  endif()
  target_compile_definitions(w3dcore PUBLIC W3D_WITH_CASC)
endif()
find_package(Threads REQUIRED)
target_link_libraries(w3dcore PUBLIC Threads::Threads)
if(W3D_STORMLIB)
  target_link_libraries(w3dcore PUBLIC storm)
  target_include_directories(w3dcore PUBLIC ${stormlib_SOURCE_DIR}/src)
  target_compile_definitions(w3dcore PUBLIC W3D_WITH_STORMLIB)
endif()

add_executable(w3dconv src/main.cpp)
target_link_libraries(w3dconv PRIVATE w3dcore)

# Tests (no game data needed): creature animation/skinning against WoWee's track sampler.
option(W3D_TESTS "Build converter tests" ON)
if(W3D_TESTS AND NOT MINGW)
  add_executable(creature_test tests/creature_test.cpp)
  target_link_libraries(creature_test PRIVATE w3dcore)
  add_executable(pool_test tests/pool_test.cpp)
  target_link_libraries(pool_test PRIVATE w3dcore)
  add_executable(dxt_test tests/dxt_test.cpp)   # WoWVita: DXT textures (pass-through, encoding, decoding)
  target_link_libraries(dxt_test PRIVATE w3dcore)
  add_executable(uv_range_test tests/uv_range_test.cpp)
  target_link_libraries(uv_range_test PRIVATE w3dcore)
  add_executable(uv_anim_test tests/uv_anim_test.cpp)
  target_link_libraries(uv_anim_test PRIVATE w3dcore)
  add_executable(pose_doodad_test tests/pose_doodad_test.cpp)   # 6.45: doodads in their Stand pose
  target_link_libraries(pose_doodad_test PRIVATE w3dcore)
  add_executable(m2_ranges_test tests/m2_ranges_test.cpp)   # 6.43: vanilla key ranges read inclusive (gen_m2_ranges.py)
  target_link_libraries(m2_ranges_test PRIVATE w3dcore)
  add_executable(wmo_hole_test tests/wmo_hole_test.cpp)
  target_link_libraries(wmo_hole_test PRIVATE w3dcore)
  add_executable(wmo_lod_test tests/wmo_lod_test.cpp)   # 6.47
  target_link_libraries(wmo_lod_test PRIVATE w3dcore)
  add_executable(skin_simplify_test tests/skin_simplify_test.cpp)
  target_link_libraries(skin_simplify_test PRIVATE w3dcore)
  add_executable(lod_thin_test tests/lod_thin_test.cpp)
  target_link_libraries(lod_thin_test PRIVATE w3dcore)
  add_executable(card_lod_test tests/card_lod_test.cpp)   # 6.84
  target_link_libraries(card_lod_test PRIVATE w3dcore)
  add_executable(far_shell_test tests/far_shell_test.cpp)
  target_link_libraries(far_shell_test PRIVATE w3dcore)
  add_executable(spell_text_test tests/spell_text_test.cpp)
  target_link_libraries(spell_text_test PRIVATE w3dcore)
  add_executable(modern_adt_test tests/modern_adt_test.cpp)   # 6.86: WoW Forever split ADT
  target_link_libraries(modern_adt_test PRIVATE w3dcore)
endif()

# Debug viewer: decodes a pack back to PNGs (textures + top-down terrain).
add_executable(w3dpreview src/preview.cpp ${rgetc1_SOURCE_DIR}/rg_etc1.cpp)
target_include_directories(w3dpreview PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common ${rgetc1_SOURCE_DIR}
                           ${wowee_SOURCE_DIR}/extern)
# 6.53: what is seen from one spot vs what the client draws (occlusion measurement)
add_executable(w3docc src/occ.cpp src/occ_gpu.cpp ${rgetc1_SOURCE_DIR}/rg_etc1.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../game/source/wmo_portals.cpp)   # (6.57: the horizon's colours from the textures)
target_include_directories(w3docc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common ${wowee_SOURCE_DIR}/extern ${rgetc1_SOURCE_DIR}
                           ${CMAKE_CURRENT_SOURCE_DIR}/../game/source)
target_include_directories(w3docc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/extern/khronos)   # (--gpu)
if(WIN32 OR MINGW)
  target_link_libraries(w3docc PRIVATE opengl32 gdi32)
else()
  target_link_libraries(w3docc PRIVATE ${CMAKE_DL_LIBS})
endif()

# Self-contained .exe files when cross-building for Windows (MinGW / zig).
if(MINGW)
  target_link_options(w3dconv PRIVATE -static)
  target_link_options(w3dpreview PRIVATE -static)
  target_link_options(w3docc PRIVATE -static)
endif()

# Windows programs: version information + manifest (win/res/version.rc.in), stripped, with ASLR/DEP on.
# Unsigned .exe files without these are what antivirus heuristics flag most (docs/WINDOWS_DOWNLOAD.md).
set(W3D_CONVERTER_BUILD_NUM "0" CACHE STRING "Converter CI build number")
if(WIN32 OR MINGW)
  enable_language(RC)
  function(w3d_win_resources target description)
    set(W3D_VER_MAJOR 1)
    set(W3D_VER_MINOR 0)
    set(W3D_VER_BUILD ${W3D_CONVERTER_BUILD_NUM})
    set(W3D_FILE_DESCRIPTION "${description}")
    set(W3D_INTERNAL_NAME ${target})
    set(rc ${CMAKE_CURRENT_BINARY_DIR}/res/${target}.rc)
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/win/res/version.rc.in ${rc} @ONLY)
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/win/res/w3d.manifest ${CMAKE_CURRENT_BINARY_DIR}/res/w3d.manifest COPYONLY)
    target_sources(${target} PRIVATE ${rc})
    set_source_files_properties(${rc} PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/res/w3d.manifest)
    if(MINGW)
      target_link_options(${target} PRIVATE $<$<CONFIG:Release>:-s> -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va)
    endif()
  endfunction()
  w3d_win_resources(w3dconv "WoWVita game data converter (command line)")
  w3d_win_resources(w3dpreview "WoWVita converted data previewer")
  w3d_win_resources(w3docc "WoWVita occlusion and visibility tool")
endif()

# The converter window (stage 5.22): Windows only; it starts w3dconv.exe (next to it) step by step.
if(WIN32 OR MINGW)
  add_executable(w3dgui WIN32 gui/w3dgui.cpp)
  if(MINGW)
    target_link_options(w3dgui PRIVATE -static -municode)   # the release .exe: no DLLs, wWinMain
  endif()
  target_link_libraries(w3dgui PRIVATE comctl32 shell32 ole32 user32 gdi32)
  # The WoWVita window: drop the Data folder, one button per script (gui/vita_core.h)
  add_executable(w3dvita WIN32 gui/w3dvita.cpp)
  target_compile_definitions(w3dvita PRIVATE W3D_CONVERTER_BUILD_NUM=${W3D_CONVERTER_BUILD_NUM})
  if(MINGW)
    target_link_options(w3dvita PRIVATE -static -municode)
  endif()
  target_link_libraries(w3dvita PRIVATE comctl32 shell32 ole32 user32 gdi32)
  w3d_win_resources(w3dgui "WoWVita converter window (all options)")
  w3d_win_resources(w3dvita "WoWVita converter")
endif()
