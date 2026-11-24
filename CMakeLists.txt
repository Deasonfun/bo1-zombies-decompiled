cmake_minimum_required(VERSION 3.16)
project(BO1Zombies)

set(BIN_NAME "BO1Zombies")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_GENERATOR_PLATFORM "WIN32")

set(SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(TL_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/tl")
set(DW_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/DemonWare")

include(cmake_files.cmake)

# phys_gjk.cpp specific flag (experimental)
if(MSVC)
set_source_files_properties(
    "${SRC_DIR}/physics/phys_gjk.cpp"
    PROPERTIES
    COMPILE_OPTIONS "/arch:IA32"
)
else()
# The GJK solver was written for x87 80-bit intermediates (see the comment at the top of the file);
# keep that precision instead of silently switching it to SSE math.
set_source_files_properties(
    "${SRC_DIR}/physics/phys_gjk.cpp"
    PROPERTIES
    COMPILE_OPTIONS "-mfpmath=387;-DBO1_X87_FLOATS"
)
endif()

if(MSVC)
set_source_files_properties(
    "${SRC_DIR}/physics/phys_gjk.cpp"
    PROPERTIES
    COMPILE_OPTIONS "/arch:IA32"
)
endif()

# ----- Preprocessor Defines -----
# Common to both Debug and Release
target_compile_definitions(BO1Zombies PUBLIC
    WIN32
    _CONSOLE
    BO1_MP
    _CRT_SECURE_NO_WARNINGS
    _WINSOCK_NO_DEPRECATED_NO_WARNINGS
)
# Debug-only
target_compile_definitions(BO1Zombies PUBLIC
    $<$<CONFIG:Debug>:_DEBUG>
    $<$<CONFIG:Debug>:TRACY_ENABLE>
    $<$<CONFIG:Debug>:TRACY_ON_DEMAND>
)
# Release-only
target_compile_definitions(BO1Zombies PUBLIC
    $<$<CONFIG:Release>:NDEBUG>
)

# ----- Include directories -----
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/libs")
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/libs/libtomcrypt-1.17/src/headers")
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/libs/libtommath-1.0")
target_include_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/libs/libvpx-1.5.0/include")
# DXSDK_DIR: the June 2010 DirectX SDK root (Include/, Lib/x86/). Defaults to its installer's path;
# pass -DDXSDK_DIR=<dir> to use an extracted copy instead.
set(DXSDK_DIR "C:/Program Files (x86)/Microsoft DirectX SDK (June 2010)" CACHE PATH "June 2010 DirectX SDK root")
target_include_directories(BO1Zombies PUBLIC "${DXSDK_DIR}/Include")

# ----- Library directories -----
target_link_directories(BO1Zombies PUBLIC "${DXSDK_DIR}/Lib/x86")
target_link_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/libs/libvpx-1.5.0")
target_link_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/steam/redistributable_bin")
target_link_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/binklib")
target_link_directories(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/nvapi")

if(MSVC)
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /MT  /O2 /MP /W3 ${MSVC_WARNING_DISABLES} /permissive")
else()
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O2")
endif()
if(MSVC)
    set(CMAKE_CXX_FLAGS_DEBUG   "${CMAKE_CXX_FLAGS_DEBUG} /MTd /Od /MP /W3 ${MSVC_WARNING_DISABLES} /permissive")
else()
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0")
endif()

if (MSVC AND WIN32 AND NOT MSVC_VERSION VERSION_LESS 142)
    target_link_options(BO1Zombies PRIVATE $<$<CONFIG:Debug>:/INCREMENTAL>)
    target_compile_options(BO1Zombies PRIVATE $<$<CONFIG:Debug>:/ZI>)

    set(CMAKE_CXX_FLAGS_DEBUG           "${CMAKE_CXX_FLAGS_DEBUG} /SAFESEH:NO")
    set(CMAKE_EXE_LINKER_FLAGS_DEBUG    "${CMAKE_EXE_LINKER_FLAGS_DEBUG} /SAFESEH:NO")
    set(CMAKE_SHARED_LINKER_FLAGS_DEBUG "${CMAKE_SHARED_LINKER_FLAGS_DEBUG} /SAFESEH:NO")
    set(CMAKE_MODULE_LINKER_FLAGS_DEBUG "${CMAKE_MODULE_LINKER_FLAGS_DEBUG} /SAFESEH:NO")
endif()

# ----- Links -----
if(MSVC)
    target_link_libraries(BO1Zombies PUBLIC
        steam_api.lib
        binkw32.lib
        nvapi.lib
        d3d9.lib
        ws2_32.lib
        dxguid.lib
        dsound.lib
        winmm.lib
        xinput.lib
        xapobase.lib
        dxerr.lib
        libvpx.lib
        # June-2010 DirectX SDK libs (xapobase, dxerr) reference pre-VS2015 CRT
        # symbols (_vsnprintf, etc.) that the modern UCRT no longer exports.
        # legacy_stdio_definitions.lib provides shims so those static libs link.
        legacy_stdio_definitions.lib
    )
    # ----- Debug Links -----
    target_link_libraries(BO1Zombies PUBLIC $<$<CONFIG:Debug>:d3dx9d.lib>)
    # ----- Release Links -----
    target_link_libraries(BO1Zombies PUBLIC $<$<CONFIG:Release>:d3dx9.lib>)
    target_link_options(BO1Zombies PRIVATE /machine:x86)

    # ----- Linker Options -----
    # /DYNAMICBASE:NO - Turning this off causes directx to crash "directx has encountered an unrecoverable error".
    # /LARGEADDRESSAWARE - for convenience (4gb)
    # /DEBUG - PDB for both configs
    target_link_options(BO1Zombies PRIVATE /DYNAMICBASE:NO /LARGEADDRESSAWARE /DEBUG)
else()
    # mingw/GCC cross-build: the SDK's static import libs (steam_api, libvpx, d3dx9, xapobase, dxerr) are
    # MSVC-format and not present here. The DirectX entry points we need come from mingw's own libs; the
    # CXAPOBase / dxerr pieces are header-only shims in compat/. Anything still missing shows up as an
    # undefined reference at link time and gets stubbed or shimmed individually.
    target_link_libraries(BO1Zombies PUBLIC
        d3d9 dxguid dsound winmm xinput ws2_32 wsock32
        user32 gdi32 ole32 oleaut32 advapi32 shell32 shlwapi
        version psapi comctl32 imm32 crypt32 secur32 iphlpapi dbghelp
    )
    # Import libraries generated from the real 32-bit DLLs (see tools/linux/make-import-libs.sh):
    #   libsteam_api.a  <- the retail steam_api.dll
    #   libxaudio2_8.a  <- Wine/Proton's xaudio2_8.dll (XAudio2Create alias for the @12 stdcall name)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/compat/lib/libsteam_api.a")
        target_link_libraries(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/compat/lib/libsteam_api.a")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/compat/lib/libxaudio2_8.a")
        target_link_libraries(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/compat/lib/libxaudio2_8.a")
    endif()
    # mingw ships versioned D3DX9 import libs; the engine needs CompileShader/SaveSurfaceToFile.
    target_link_libraries(BO1Zombies PUBLIC d3dx9)

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/binklib/binkw32.lib")
        target_link_libraries(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/binklib/binkw32.lib")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/nvapi/nvapi.lib")
        target_link_libraries(BO1Zombies PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/nvapi/nvapi.lib")
    endif()
    # --allow-multiple-definition: a handful of decompiled globals (R_CullSceneEnt, `data`) are emitted in
    # more than one TU. TODO: split them into one definition each rather than leaning on the linker.
    target_link_options(BO1Zombies PRIVATE -Wl,--enable-stdcall-fixup -Wl,--allow-multiple-definition -Wl,--large-address-aware -Wl,-Map=BO1Zombies.map -static-libgcc -static-libstdc++)
endif()

set_target_properties(BO1Zombies PROPERTIES WIN32_EXECUTABLE TRUE)

# Set the VS debugger's working directory to the build-output dir for whichever config is active 
set_target_properties(BO1Zombies PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>"
)

# Mods live apart from the base game: mods/<name>/ is copied next to the exe on every build and is only
# loaded with +set fs_game mods/<name> (see mods/sandbox/README.md), or several at once with +set fs_mods "a b c"
# (mods/_stack/maps/_modstack.gsc). Without fs_game / fs_mods nothing in it is read.
add_custom_target(copy_mods ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/mods" "${CMAKE_BINARY_DIR}/$<CONFIG>/mods"
    COMMENT "Copying mods/ to the run folder")

# Base-game data files the install does not carry (data/main/ -> main/ next to the exe), e.g. playlists_sp.info,
# the offline stand-in for the retail online WAD entry (see BG_SetZombieExternalDvars in src/bgame/bg_misc.cpp).
add_custom_target(copy_base_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/main" "${CMAKE_BINARY_DIR}/$<CONFIG>/main"
    COMMENT "Copying data/main/ to the run folder")

# Keep the build machine's folder out of the binary: source paths in asserts are trimmed to the project and the
# PDB is referenced by file name only.
file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" BO1_SOURCE_DIR_NATIVE)
if(MSVC)
    target_compile_options(BO1Zombies PRIVATE "/d1trimfile:${BO1_SOURCE_DIR_NATIVE}")
else()
    # mingw/GCC cross-build (branch linux-mingw): MSVC keyword shim + the headers the
    # decompiled code expects to find case-insensitively (see tools/linux/make-header-shims.sh)
    target_include_directories(BO1Zombies PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/compat"
        "$ENV{BO1_HEADER_SHIMS}")
    target_compile_options(BO1Zombies PRIVATE
        -include bo1_msvc_compat.h -fpermissive -w -std=gnu++17 -mms-bitfields -mmmx -msse -msse2 -g -fno-omit-frame-pointer)
endif()
if(MSVC)
    target_link_options(BO1Zombies PRIVATE "/PDBALTPATH:%_PDB%")
endif()
