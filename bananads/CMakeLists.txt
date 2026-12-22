cmake_minimum_required(VERSION 3.16)

# BananaDS: a standalone DS emulator for Linux handhelds. The emulation core is melonDS (GPL-3.0-or-later),
# pinned below; the frontend (display, audio, microphone, Wi-Fi, input) is BananaDS's own, built from what
# SuperDrastic learned on the RG DS. See README.md.

project(BananaDS VERSION 0.1.0 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(BANANADS_SDL "SDL2 frontend (a desktop window, for development)" ON)
option(BANANADS_ALSA "ALSA audio out and microphone in (the handheld path)" ON)
option(BANANADS_LAN "Local wireless between two handhelds over the network (needs libenet)" OFF)
# The handheld frontend (frontend=kms: both screens on the panels through DRM/KMS, evdev input; needs libdrm): auto
# builds it when libdrm is there, ON requires it (BananaLinux's package), OFF leaves it out.
set(BANANADS_KMS "auto" CACHE STRING "The KMS frontend: auto, ON or OFF")
set(BANANADS_MELONDS_DIR "" CACHE PATH "A melonDS checkout to build against instead of the pinned one")
set(BANANADS_JIT "melonds" CACHE STRING "The CPU recompiler on aarch64: melonds (melonDS's) or banana (BananaJIT, docs/JIT.md)")

# The core. The commit is pinned: a new one is a reviewed change (docs/CORE.md says how to move it).
set(BANANADS_MELONDS_COMMIT 068ef39083b4983819ee4ee25c748ff4be59f049)

# The handhelds' CPU: the RG DS and RG DS Plus have Cortex-A55s (in order, ARMv8.2). Tuning for it schedules
# instructions for its pipeline and allows its v8.2 instructions; behaviour is the same. Empty for generic ARMv8.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(BANANADS_CPU "cortex-a55" CACHE STRING "-mcpu for aarch64 builds (empty: generic)")
    if(BANANADS_CPU)
        add_compile_options(-mcpu=${BANANADS_CPU})
    endif()
endif()
# Link-time optimization over the core and the frontend (inlining across files): on for the handhelds' aarch64
# builds (membench's main thread -5% under qemu-count, the binary 7% smaller; pictures and RAM identical), off for
# the PC. melonDS's own ENABLE_LTO_RELEASE stays off: this one covers BananaDS's executable too.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(BANANADS_LTO_DEFAULT ON)
else()
    set(BANANADS_LTO_DEFAULT OFF)
endif()
option(BANANADS_LTO "Link-time optimization" ${BANANADS_LTO_DEFAULT})
# PGO (GCC): BANANADS_PGO = auto (the default: use the profiles in pgo/ when there are any and the compiler is GCC for
# aarch64) | use | generate | off. The profiles come from a -fprofile-generate build run through the dsreal stress ROM
# on a handheld's panels (stressrom/real; docs/PERF.md "PGO"); -fprofile-prefix-path makes their names relative to the
# build folder, so a Buildroot build elsewhere finds them. They match this source: after code changes, train again
# (a function whose code changed just goes without its profile: -Wno-coverage-mismatch).
set(BANANADS_PGO "auto" CACHE STRING "auto | use | generate | off")
set(BANANADS_PGO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/pgo" CACHE STRING "the .gcda directory (generate: where the handheld writes them)")
set(_pgo "${BANANADS_PGO}")
if(_pgo STREQUAL "auto")
    file(GLOB _gcda "${BANANADS_PGO_DIR}/*.gcda")
    if(_gcda AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
        set(_pgo "use")
    endif()
endif()
if(_pgo STREQUAL "generate")
    add_compile_options(-fprofile-generate=${BANANADS_PGO_DIR} -fprofile-update=prefer-atomic -fprofile-prefix-path=${CMAKE_BINARY_DIR})
    add_link_options(-fprofile-generate=${BANANADS_PGO_DIR} -fprofile-update=prefer-atomic)
elseif(_pgo STREQUAL "use")
    message(STATUS "BananaDS: PGO with the profiles in ${BANANADS_PGO_DIR}")
    add_compile_options(-fprofile-use=${BANANADS_PGO_DIR} -fprofile-prefix-path=${CMAKE_BINARY_DIR} -fprofile-correction
        -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch)
    add_link_options(-fprofile-use=${BANANADS_PGO_DIR} -fprofile-correction -fprofile-partial-training)
endif()
if(BANANADS_LTO)
    add_compile_options(-flto=auto)
    add_link_options(-flto=auto)
endif()

set(BUILD_QT_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_OGLRENDERER OFF CACHE BOOL "" FORCE)
set(ENABLE_GDBSTUB OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO_RELEASE OFF CACHE BOOL "" FORCE)

if(BANANADS_MELONDS_DIR)
    set(MELONDS_SRC ${BANANADS_MELONDS_DIR})
else()
    include(FetchContent)
    FetchContent_Declare(melonds
        GIT_REPOSITORY https://github.com/melonDS-emu/melonDS.git
        GIT_TAG ${BANANADS_MELONDS_COMMIT})
    FetchContent_GetProperties(melonds)
    if(NOT melonds_POPULATED)
        FetchContent_Populate(melonds)
    endif()
    set(MELONDS_SRC ${melonds_SOURCE_DIR})
endif()
# BananaDS's changes to melonDS itself (patches/melonds/*.patch, in order; docs/PERF.md says what they do): applied
# once to the melonDS tree, left alone where they already are. They go on in order, so the tree holds the first k
# of them: k is the last patch that comes off cleanly (git apply --reverse --check, newest first; an earlier one
# can fail that check once a later one has changed its context), and the rest are applied. OFF builds stock
# melonDS, for A/B runs (in a build directory of its own: the fetched tree is per build directory).
option(BANANADS_MELONDS_PATCHES "Apply patches/melonds/*.patch to melonDS" ON)
if(BANANADS_MELONDS_PATCHES)
    file(GLOB MELONDS_PATCHES ${CMAKE_CURRENT_SOURCE_DIR}/patches/melonds/*.patch)
    list(SORT MELONDS_PATCHES)
    list(LENGTH MELONDS_PATCHES NPATCHES)
    set(APPLIED 0)
    set(I ${NPATCHES})
    while(I GREATER 0)
        math(EXPR J "${I} - 1")
        list(GET MELONDS_PATCHES ${J} P)
        execute_process(COMMAND git apply --reverse --check ${P} WORKING_DIRECTORY ${MELONDS_SRC}
            RESULT_VARIABLE ALREADY OUTPUT_QUIET ERROR_QUIET)
        if(ALREADY EQUAL 0)
            set(APPLIED ${I})
            break()
        endif()
        set(I ${J})
    endwhile()
    set(I 0)
    foreach(P ${MELONDS_PATCHES})
        if(I GREATER_EQUAL APPLIED)
            execute_process(COMMAND git apply ${P} WORKING_DIRECTORY ${MELONDS_SRC} RESULT_VARIABLE R)
            if(NOT R EQUAL 0)
                message(FATAL_ERROR "${P} doesn't apply to ${MELONDS_SRC}")
            endif()
            message(STATUS "melonDS: applied ${P}")
        endif()
        math(EXPR I "${I} + 1")
    endforeach()
endif()
add_subdirectory(${MELONDS_SRC} melonds EXCLUDE_FROM_ALL)
# melonDS builds everything position-independent (CMAKE_POSITION_INDEPENDENT_CODE), so GCC may not inline or
# call directly any of the core's non-inline functions (another module could interpose them). BananaDS links the
# core statically into one executable: nothing can, so say so. The same code, fewer calls (BANANADS_CORE_NOINTERPOSE).
option(BANANADS_CORE_NOINTERPOSE "Build melonDS's core with -fno-semantic-interposition" ON)
if(BANANADS_CORE_NOINTERPOSE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(core PRIVATE -fno-semantic-interposition)
endif()

# BananaJIT: our own code generator in melonDS's JIT framework, in place of melonDS's ARMJIT_A64 compiler.
# melonDS picks its compiler in src/ARMJIT_Compiler.h; one guarded line there lets BANANADS_JIT pick ours
# (a no-op for builds without it). The define is PUBLIC: every file that sees melonDS's NDS must agree on
# which compiler it holds.
if(BANANADS_JIT STREQUAL "banana")
    if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        message(FATAL_ERROR "BANANADS_JIT=banana generates AArch64 code: build for aarch64")
    endif()
    set(SEL ${MELONDS_SRC}/src/ARMJIT_Compiler.h)
    file(READ ${SEL} SELTXT)
    if(NOT SELTXT MATCHES "BANANADS_JIT")
        string(REPLACE "#elif defined(__aarch64__)\n#include \"ARMJIT_A64/ARMJIT_Compiler.h\""
            "#elif defined(__aarch64__) && defined(BANANADS_JIT)\n#include \"bananajit.h\"\n#elif defined(__aarch64__)\n#include \"ARMJIT_A64/ARMJIT_Compiler.h\""
            SELTXT2 "${SELTXT}")
        if(SELTXT2 STREQUAL SELTXT)
            message(FATAL_ERROR "melonDS's ARMJIT_Compiler.h changed; BananaJIT's hook needs updating")
        endif()
        file(WRITE ${SEL} "${SELTXT2}")
    endif()
    # ...and in ARMJIT.cpp, where the framework retires or invalidates a block, a call that unlinks the exits
    # jumping straight to it (BananaJIT's block chaining, docs/JIT.md)
    set(FW ${MELONDS_SRC}/src/ARMJIT.cpp)
    file(READ ${FW} FWTXT)
    if(NOT FWTXT MATCHES "UnlinkBlock")
        set(FWTXT2 "${FWTXT}")
        string(REPLACE "void ARMJIT::RetireJitBlock(JitBlock* block) noexcept\n{\n"
            "void ARMJIT::RetireJitBlock(JitBlock* block) noexcept\n{\n#ifdef BANANADS_JIT\n    JITCompiler.UnlinkBlock(block->EntryPoint);\n#endif\n"
            FWTXT2 "${FWTXT2}")
        string(REPLACE "        FastBlockLookupRegions[block->StartAddrLocal >> 27][(block->StartAddrLocal & 0x7FFFFFF) / 2] = (u64)UINT32_MAX << 32;"
            "#ifdef BANANADS_JIT\n        JITCompiler.UnlinkBlock(block->EntryPoint);\n#endif\n        FastBlockLookupRegions[block->StartAddrLocal >> 27][(block->StartAddrLocal & 0x7FFFFFF) / 2] = (u64)UINT32_MAX << 32;"
            FWTXT2 "${FWTXT2}")
        string(REGEX MATCHALL "UnlinkBlock" HOOKS "${FWTXT2}")
        list(LENGTH HOOKS NHOOKS)
        if(NOT NHOOKS EQUAL 2)
            message(FATAL_ERROR "melonDS's ARMJIT.cpp changed; BananaJIT's unlink hooks need updating")
        endif()
        file(WRITE ${FW} "${FWTXT2}")
    endif()
    get_target_property(CORE_SRCS core SOURCES)
    list(FILTER CORE_SRCS EXCLUDE REGEX "ARMJIT_A64/")
    set_property(TARGET core PROPERTY SOURCES ${CORE_SRCS})
    target_sources(core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/jit/bananajit.cpp ${CMAKE_CURRENT_SOURCE_DIR}/jit/linkage.S)
    target_include_directories(core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/jit ${MELONDS_SRC}/src)
    target_compile_definitions(core PUBLIC BANANADS_JIT=1)
endif()

# Gengis Engine (gengis/, docs/GENGIS.md): SuperDrastic's 3D rasterizer as melonDS's 3D renderer, at 1x, on aarch64
# (NEON and the generated assembly kernels). render.renderer=gengis picks it at run time.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(BANANADS_GENGIS_DEFAULT ON)
else()
    set(BANANADS_GENGIS_DEFAULT OFF)
endif()
option(BANANADS_GENGIS "Gengis Engine 3D renderer (aarch64)" ${BANANADS_GENGIS_DEFAULT})
if(BANANADS_GENGIS)
    set(GX ${CMAKE_CURRENT_SOURCE_DIR}/gengis)
    add_library(gengis STATIC ${GX}/gx.c ${GX}/gx2.c ${GX}/gx3.c ${GX}/gx4.c ${GX}/gx4q.c ${GX}/gx4e.c ${GX}/gx3q.c ${GX}/gx3e.c ${GX}/gx2q.c ${GX}/gx2e.c ${GX}/fused.c ${GX}/fused_neon.c ${GX}/fused_asm.c ${GX}/hrneon.c ${GX}/defer.c ${GX}/rast_kern.S)
    target_include_directories(gengis PUBLIC ${GX})
    # the rasterizer's float steps are exact only without contraction (its sources say so with a clang pragma)
    target_compile_options(gengis PRIVATE $<$<COMPILE_LANGUAGE:C>:-O2 -ffp-contract=off -Wno-unused-function>)
    set_target_properties(gengis PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
endif()

# The Banana 2D engine (gpu2d/, from ROCKNIXDS's bananads/ at 99cac23, its PR #66): melonDS's 2D renderer
# replaced, pixel for pixel (render.2d). It needs two friend declarations in melonDS's GPU_Soft.h, its
# melonds-core.patch.
option(BANANADS_2D "Banana 2D engine in place of melonDS's 2D renderer" ON)
if(BANANADS_2D)
    set(SOFTH ${MELONDS_SRC}/src/GPU_Soft.h)
    file(READ ${SOFTH} SOFTTXT)
    if(NOT SOFTTXT MATCHES "friend class BananaRenderer2D")
        string(REPLACE "    friend class SoftRenderer3D;\n"
            "    friend class SoftRenderer3D;\n    friend class BananaRenderer2D;\n    friend class BananaRenderer;\n"
            SOFTTXT2 "${SOFTTXT}")
        if(SOFTTXT2 STREQUAL SOFTTXT)
            message(FATAL_ERROR "melonDS's GPU_Soft.h changed; the Banana 2D engine's friend declarations need updating")
        endif()
        file(WRITE ${SOFTH} "${SOFTTXT2}")
    endif()
    add_library(banana2d STATIC gpu2d/GPU2D_Banana.cpp gpu2d/GPU_Banana.cpp)
    target_include_directories(banana2d PUBLIC gpu2d)
    target_link_libraries(banana2d PUBLIC core)
    target_compile_definitions(banana2d PUBLIC BANANADS_2D=1)
endif()

# melonDS's network helpers, without its Qt frontend. LAN and netplay need ENet; slirp (Nintendo WFC) doesn't.
find_package(PkgConfig REQUIRED)
set(NET ${MELONDS_SRC}/src/net)
add_subdirectory(${NET}/libslirp ${CMAKE_BINARY_DIR}/libslirp EXCLUDE_FROM_ALL)
add_library(bananads-net STATIC ${NET}/Net.cpp ${NET}/Net_Slirp.cpp ${NET}/PacketDispatcher.cpp ${NET}/LocalMP.cpp)
target_include_directories(bananads-net PUBLIC ${NET} ${MELONDS_SRC}/src)
target_link_libraries(bananads-net PUBLIC core slirp)
if(BANANADS_LAN)
    pkg_check_modules(ENet REQUIRED IMPORTED_TARGET libenet)
    target_sources(bananads-net PRIVATE ${NET}/LAN.cpp ${NET}/Netplay.cpp ${NET}/MPInterface.cpp)
    target_link_libraries(bananads-net PUBLIC PkgConfig::ENet)
    target_compile_definitions(bananads-net PUBLIC BANANADS_LAN=1)
endif()

add_executable(bananads
    src/main.cpp
    src/config.cpp
    src/emu.cpp
    src/prof.cpp
    src/platform.cpp
    src/mic.cpp
    src/wifi.cpp
    src/video_headless.cpp)
target_include_directories(bananads PRIVATE src)
target_link_libraries(bananads PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
if(BANANADS_2D)
    target_link_libraries(bananads PRIVATE banana2d)
endif()
if(BANANADS_GENGIS)
    target_sources(bananads PRIVATE src/gengis_renderer.cpp)
    target_link_libraries(bananads PRIVATE gengis)
    target_compile_definitions(bananads PRIVATE BANANADS_GENGIS=1)
endif()
target_compile_definitions(bananads PRIVATE BANANADS_VERSION="${PROJECT_VERSION}")
# A build id on --version's line and the log's first line (tools/build-device.sh passes the commit): a build put on the
# handheld beside the shipped one, which also says 0.1.0, is told apart in the logs the owner sends back (BananaLinux
# #270). Empty, as Buildroot builds it: the line is the version alone.
set(BANANADS_BUILD_ID "" CACHE STRING "an id after the version on --version's line (empty: none)")
if(BANANADS_BUILD_ID)
    target_compile_definitions(bananads PRIVATE BANANADS_BUILD_ID="${BANANADS_BUILD_ID}")
endif()

if(BANANADS_SDL)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    target_sources(bananads PRIVATE src/frontend_sdl.cpp)
    target_link_libraries(bananads PRIVATE PkgConfig::SDL2)
    target_compile_definitions(bananads PRIVATE BANANADS_SDL=1)
endif()
if(BANANADS_KMS STREQUAL "auto")
    pkg_check_modules(DRM QUIET IMPORTED_TARGET libdrm)
    if(NOT DRM_FOUND)
        message(STATUS "BananaDS: no libdrm, so no KMS frontend (BANANADS_KMS=ON requires it)")
    endif()
elseif(BANANADS_KMS)
    pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
endif()
if(DRM_FOUND AND BANANADS_KMS)
    target_sources(bananads PRIVATE src/frontend_kms.cpp src/cpugov.cpp src/menu.c src/lang.c src/shader.c src/cheats.cpp src/screenshot.cpp)
    target_link_libraries(bananads PRIVATE PkgConfig::DRM)
    target_compile_definitions(bananads PRIVATE BANANADS_KMS=1)
    # RetroAchievements (src/ra.c): SuperDrastic's rcheevos (../src/third_party/rcheevos, the same repository), a
    # library of its own so its C keeps its own warnings; libcurl is dlopen()ed at run time
    set(RC ${CMAKE_CURRENT_SOURCE_DIR}/../src/third_party/rcheevos)
    file(GLOB RC_SRCS ${RC}/src/rc_client.c ${RC}/src/rc_compat.c ${RC}/src/rc_util.c ${RC}/src/rc_version.c
        ${RC}/src/rcheevos/*.c ${RC}/src/rapi/*.c ${RC}/src/rhash/*.c)
    add_library(rcheevos STATIC ${RC_SRCS})
    target_include_directories(rcheevos PUBLIC ${RC}/include)
    target_compile_definitions(rcheevos PUBLIC RC_DISABLE_LUA RC_CLIENT_SUPPORTS_HASH)
    set_target_properties(rcheevos PROPERTIES C_VISIBILITY_PRESET hidden)
    target_sources(bananads PRIVATE src/ra.c)
    # the universal companion's producer (src/companion.cpp; bcomp.c from ~/banana-emu/common, the spec's owner's)
    target_sources(bananads PRIVATE src/companion.cpp src/third_party/bcomp/bcomp.c)
    # the companion overlay's presenter (src/compoverlay.cpp; bovl.c from common, COMPANION-SPEC section 10)
    target_sources(bananads PRIVATE src/compoverlay.cpp src/third_party/bcomp/bovl.c)
    target_link_libraries(bananads PRIVATE rcheevos ${CMAKE_DL_LIBS})
endif()
if(BANANADS_ALSA)
    pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
    target_sources(bananads PRIVATE src/alsa.cpp src/stretch.cpp)
    target_link_libraries(bananads PRIVATE PkgConfig::ALSA)
    target_compile_definitions(bananads PRIVATE BANANADS_ALSA=1)
endif()

# Host tests: no ROM needed (tests/tests.cpp).
enable_testing()
# (src/lang.c: the in-game menu's language, for the Fast-forward row's label -- it is built at runtime, so it
# has to be looked up here rather than by the menu)
add_executable(bananads-tests tests/tests.cpp src/config.cpp src/emu.cpp src/prof.cpp src/platform.cpp src/mic.cpp src/wifi.cpp src/lang.c)
target_include_directories(bananads-tests PRIVATE src)
target_link_libraries(bananads-tests PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
add_test(NAME host COMMAND bananads-tests)

# --version's line: the version, then the build id when one was given (BANANADS_BUILD_ID, BananaLinux #270). Run where
# the build runs; cross builds have build-device.sh's look for the id in the binary instead.
if(NOT CMAKE_CROSSCOMPILING)
    string(REPLACE "." "\\." version_re "${PROJECT_VERSION}")
    if(BANANADS_BUILD_ID)
        string(APPEND version_re " \\(${BANANADS_BUILD_ID}\\)")
    endif()
    add_test(NAME version COMMAND bananads --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "^BananaDS ${version_re}\n$")
endif()

# Which RetroArch .cht a game gets: its name's region, else its header's (tests/cheats_test.cpp, BananaLinux #301).
add_executable(bananads-cheats-test tests/cheats_test.cpp src/cheats.cpp src/config.cpp src/emu.cpp src/prof.cpp src/platform.cpp src/mic.cpp src/wifi.cpp)
target_include_directories(bananads-cheats-test PRIVATE src)
target_link_libraries(bananads-cheats-test PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
add_test(NAME cheats COMMAND bananads-cheats-test)

# The CPU governor against a simulated game on a made-up cpufreq folder (tests/cpugov_test.cpp, ~90 s).
add_executable(bananads-cpugov-test tests/cpugov_test.cpp src/cpugov.cpp src/config.cpp src/emu.cpp src/prof.cpp src/platform.cpp src/mic.cpp src/wifi.cpp)
target_include_directories(bananads-cpugov-test PRIVATE src)
target_link_libraries(bananads-cpugov-test PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
add_test(NAME cpugov COMMAND bananads-cpugov-test ${CMAKE_CURRENT_BINARY_DIR}/cpugov-test HeartGold.nds)

# The sound thread's time stretch: pitch kept, length and joins checked on test tones (tests/stretch_test.cpp).
add_executable(bananads-stretch-test tests/stretch_test.cpp src/stretch.cpp)
target_include_directories(bananads-stretch-test PRIVATE src)
add_test(NAME stretch COMMAND bananads-stretch-test)

# kms.pace_phase's arithmetic (src/pacephase.h): where the emulator's frames start in the refresh.
add_executable(bananads-pacephase-test tests/pacephase_test.cpp)
target_include_directories(bananads-pacephase-test PRIVATE src)
add_test(NAME pacephase COMMAND bananads-pacephase-test)

# The companion overlay's presenter against a painter made with bovl.c (tests/compoverlay_test.cpp).
add_executable(bananads-compoverlay-test tests/compoverlay_test.cpp src/compoverlay.cpp src/third_party/bcomp/bovl.c)
target_include_directories(bananads-compoverlay-test PRIVATE src)
add_test(NAME compoverlay COMMAND bananads-compoverlay-test)

# The in-game menu's clicks follow BananaOS's Settings > Menu sounds (tests/menu_sounds_test.c, issue #229).
add_executable(bananads-menu-sounds-test tests/menu_sounds_test.c src/menu.c src/lang.c)
target_include_directories(bananads-menu-sounds-test PRIVATE src)
target_link_libraries(bananads-menu-sounds-test PRIVATE pthread m)
add_test(NAME menu-sounds COMMAND bananads-menu-sounds-test)
set_tests_properties(menu-sounds PROPERTIES SKIP_RETURN_CODE 77)

# The in-game Microphone page names BananaOS's five Mic sensitivity steps and keeps their red line on the meter
# (tests/menu_mic_test.c, BananaLinux #441).
add_executable(bananads-menu-mic-test tests/menu_mic_test.c src/menu.c src/lang.c)
target_include_directories(bananads-menu-mic-test PRIVATE src)
target_link_libraries(bananads-menu-mic-test PRIVATE pthread m)
add_test(NAME menu-mic COMMAND bananads-menu-mic-test)

# The Save and Load pages delete a save state: X, then A (tests/menu_delete_test.c, BananaLinux #281).
add_executable(bananads-menu-delete-test tests/menu_delete_test.c src/lang.c)
target_include_directories(bananads-menu-delete-test PRIVATE src)
target_link_libraries(bananads-menu-delete-test PRIVATE pthread m)
add_test(NAME menu-delete COMMAND bananads-menu-delete-test)
set_tests_properties(menu-delete PROPERTIES SKIP_RETURN_CODE 77)

# The Cheats page names the file its codes came from (tests/menu_cheats_test.c, BananaLinux #301).
add_executable(bananads-menu-cheats-test tests/menu_cheats_test.c src/menu.c src/lang.c)
target_include_directories(bananads-menu-cheats-test PRIVATE src)
target_link_libraries(bananads-menu-cheats-test PRIVATE pthread m)
add_test(NAME menu-cheats COMMAND bananads-menu-cheats-test)
set_tests_properties(menu-cheats PROPERTIES SKIP_RETURN_CODE 77)

# The in-game menu draws a Korean (or Chinese, Japanese) game name from the CJK pixel font with no language picked
# (tests/menu_cjk_test.c, BananaLinux #349). Fonts: $BANANA_RNDS_FONTS (BananaLinux's ui/assets/rnds/fonts); 77 without.
add_executable(bananads-menu-cjk-test tests/menu_cjk_test.c src/lang.c)
target_include_directories(bananads-menu-cjk-test PRIVATE src)
target_link_libraries(bananads-menu-cjk-test PRIVATE pthread m)
add_test(NAME menu-cjk COMMAND bananads-menu-cjk-test)
set_tests_properties(menu-cjk PROPERTIES SKIP_RETURN_CODE 77)

# The shaders made for whole DS pixels are sampled nearest (tests/shader_filter_test.c, BananaLinux #114, #315).
if(DRM_FOUND AND BANANADS_KMS)
    add_executable(bananads-shader-filter-test tests/shader_filter_test.c src/shader.c)
    target_link_libraries(bananads-shader-filter-test PRIVATE PkgConfig::DRM ${CMAKE_DL_LIBS})
    add_test(NAME shader-filter COMMAND bananads-shader-filter-test)
endif()

# The in-game menu and its pop-ups in BananaOS's accent colour, a user theme's shade too (tests/menu_accent_test.c).
add_executable(bananads-menu-accent-test tests/menu_accent_test.c src/lang.c)
target_include_directories(bananads-menu-accent-test PRIVATE src)
target_link_libraries(bananads-menu-accent-test PRIVATE pthread m)
add_test(NAME menu-accent COMMAND bananads-menu-accent-test)

# BananaJIT's encoder against LLVM's assembler (runs on any host: it only encodes).
add_executable(bananads-jit-encodings tests/jit_encodings.cpp)
target_include_directories(bananads-jit-encodings PRIVATE jit)
add_test(NAME jit-encodings COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/jit_encodings.sh $<TARGET_FILE:bananads-jit-encodings>)

# The differential harness for CPU back-ends (tools/difftest.cpp, docs/JIT.md).
add_executable(bananads-difftest tools/difftest.cpp src/config.cpp src/emu.cpp src/prof.cpp src/platform.cpp src/mic.cpp src/wifi.cpp)
target_include_directories(bananads-difftest PRIVATE src)
target_link_libraries(bananads-difftest PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
if(BANANADS_2D)
    target_link_libraries(bananads-difftest PRIVATE banana2d)
endif()
if(BANANADS_GENGIS)
    target_sources(bananads-difftest PRIVATE src/gengis_renderer.cpp)
    target_link_libraries(bananads-difftest PRIVATE gengis)
    target_compile_definitions(bananads-difftest PRIVATE BANANADS_GENGIS=1)
endif()
# difftest itself: the same settings twice give SAME, and a flipped VRAM byte or sound sample is found (BananaLinux
# #270). The stress ROM comes from `python3 stressrom/build.py` at the SuperDrastic root; skipped without it.
set(BANANADS_STRESS_ROM "${CMAKE_CURRENT_SOURCE_DIR}/../stressrom/out/dsstress-L5.nds" CACHE FILEPATH
    "the stress ROM difftest's own test runs (stressrom/build.py's out/dsstress-L5.nds)")
add_test(NAME difftest COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/difftest_test.sh $<TARGET_FILE:bananads-difftest> ${BANANADS_STRESS_ROM})
set_tests_properties(difftest PROPERTIES SKIP_RETURN_CODE 77)
# tools/ramhash-cmp.sh compares two headless.ram_hash files hash by hash as text, with this awk and busybox's when
# there is one (the handheld's: its numeric comparison had identical runs part, BananaLinux #270)
add_test(NAME ramhash-cmp COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/ramhash_cmp_test.sh
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/ramhash-cmp.sh)

if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    find_program(BANANADS_QEMU_AARCH64 qemu-aarch64)
    if(CMAKE_SYSROOT)
        set(qemu_prefix_default ${CMAKE_SYSROOT})
    else()
        set(qemu_prefix_default /usr/aarch64-linux-gnu)
    endif()
    set(BANANADS_QEMU_LD_PREFIX ${qemu_prefix_default} CACHE PATH "qemu-aarch64 -L: the aarch64 libraries for the checks")
endif()

if(BANANADS_GENGIS)
    add_executable(bananads-gengis-test tests/gengis_test.c)
    target_link_libraries(bananads-gengis-test PRIVATE gengis m)
    if(CMAKE_CROSSCOMPILING AND BANANADS_QEMU_AARCH64)
        set_property(TARGET bananads-gengis-test PROPERTY CROSSCOMPILING_EMULATOR
            "${BANANADS_QEMU_AARCH64};-L;${BANANADS_QEMU_LD_PREFIX}")
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR BANANADS_QEMU_AARCH64)
        add_test(NAME gengis COMMAND bananads-gengis-test)
    endif()
endif()

# melonDS #2813's checks (BananaLinux #270), on a game's state: the ARM64 JIT's register-jump functions against
# ARMv5/ARMv4::JumpTo (tools/thunkcheck.cpp), and the cycles its compiled blocks charge against the interpreter's
# (tools/jitcycles.cpp). They check that compiler's AArch64 code, so only with it.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64" AND BANANADS_JIT STREQUAL "melonds")
    foreach(check thunkcheck jitcycles)
        add_executable(bananads-${check} tools/${check}.cpp src/config.cpp src/emu.cpp src/prof.cpp src/platform.cpp src/mic.cpp src/wifi.cpp)
        target_include_directories(bananads-${check} PRIVATE src)
        target_link_libraries(bananads-${check} PRIVATE core bananads-net pthread ${CMAKE_DL_LIBS})
        if(BANANADS_2D)
            target_link_libraries(bananads-${check} PRIVATE banana2d)
        endif()
        if(BANANADS_GENGIS)
            target_sources(bananads-${check} PRIVATE src/gengis_renderer.cpp)
            target_link_libraries(bananads-${check} PRIVATE gengis)
            target_compile_definitions(bananads-${check} PRIVATE BANANADS_GENGIS=1)
        endif()
    endforeach()
    # Both on the stress ROM, so that a later JIT patch can't bring #2813 back unnoticed without a handheld: run
    # directly on an aarch64 host, under qemu-aarch64 (with the sysroot's libraries) when cross-compiled; skipped (77)
    # without qemu or the ROM.
    if(CMAKE_CROSSCOMPILING)
        set(check_runner ${BANANADS_QEMU_AARCH64} ${BANANADS_QEMU_LD_PREFIX})
    else()
        set(check_runner native -)
    endif()
    foreach(check thunkcheck jitcycles)
        add_test(NAME ${check} COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/jit_checks_test.sh
            $<TARGET_FILE:bananads-${check}> ${BANANADS_STRESS_ROM} ${check_runner})
        set_tests_properties(${check} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
endif()
