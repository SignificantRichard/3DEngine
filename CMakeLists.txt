cmake_minimum_required(VERSION 3.24)
project(Engine LANGUAGES C)

option(WINDOWS_CROSS_COMPILE "Cross-compile from Linux for Windows (MinGW-w64)" OFF)
option(WIN_FORCE_REDOWNLOAD "Re-download and re-extract Windows dependencies" OFF)
option(ENABLE_LEAK_DETECTOR "Enable AddressSanitizer/LeakSanitizer for native builds" OFF)
set(WINDOWS_DEPS_DIR "" CACHE PATH "Path to pre-extracted Windows SDL3/SDL3_ttf/Lua packages")

set(WIN_SDL3_URL "https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-devel-3.4.22-mingw.tar.gz" CACHE STRING "Windows SDL3 MinGW archive URL")
set(WIN_SDL3_TTF_URL "https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-devel-3.2.2-mingw.tar.gz" CACHE STRING "Windows SDL3_ttf MinGW archive URL")
set(WIN_LUA_URL "https://www.lua.org/ftp/lua-5.4.9.tar.gz" CACHE STRING "Lua source tarball for Windows MinGW cross-build")

set(SOURCE_FILES
./source/engine/asset_manager.c
./source/engine/controller.c
./source/engine/entry.c
./source/engine/face.c
./source/engine/files.c
./source/engine/image.c
./source/engine/instances.c
./source/engine/lua_bindings.c
./source/engine/main.c
./source/engine/mesh.c
./source/engine/mesh_extended.c
./source/engine/physics.c
./source/engine/ray.c
./source/engine/render.c
./source/engine/ui.c
./source/engine/ui_render.c
./source/engine/network.c
./source/engine/vector.c
./source/engine/world.c
)

add_executable(${PROJECT_NAME} ${SOURCE_FILES})

if(ENABLE_LEAK_DETECTOR)
    if(WINDOWS_CROSS_COMPILE OR WIN32)
        message(WARNING "ENABLE_LEAK_DETECTOR is not supported for Windows/MinGW builds; skipping sanitizer flags.")
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${PROJECT_NAME} PRIVATE
            -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined
        )
        target_link_options(${PROJECT_NAME} PRIVATE
            -fsanitize=address,undefined
        )
    else()
        message(WARNING "ENABLE_LEAK_DETECTOR requires GCC or Clang.")
    endif()
endif()

function(win_fetch_and_extract url stamp_file archive_path extract_dir label)
    set(expected_stamp "${url}\n")
    set(current_stamp "")
    if(EXISTS "${stamp_file}")
        file(READ "${stamp_file}" current_stamp)
    endif()

    if(WIN_FORCE_REDOWNLOAD OR NOT EXISTS "${extract_dir}" OR NOT current_stamp STREQUAL expected_stamp)
        file(REMOVE_RECURSE "${extract_dir}")
        file(DOWNLOAD "${url}" "${archive_path}" SHOW_PROGRESS STATUS dl_status)
        list(GET dl_status 0 dl_code)
        if(NOT dl_code EQUAL 0)
            message(FATAL_ERROR "Failed to download ${label}: ${dl_status}")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${archive_path}" DESTINATION "${extract_dir}")
        file(WRITE "${stamp_file}" "${expected_stamp}")
    endif()
endfunction()

if(WINDOWS_CROSS_COMPILE OR WIN32)
    set(WIN_ARCH_DIR "x86_64-w64-mingw32")

    if(WINDOWS_DEPS_DIR STREQUAL "")
        set(WINDOWS_DEPS_DIR "${CMAKE_BINARY_DIR}/_win_deps")
    endif()
    file(MAKE_DIRECTORY "${WINDOWS_DEPS_DIR}")

    win_fetch_and_extract(
        "${WIN_SDL3_URL}"
        "${WINDOWS_DEPS_DIR}/sdl3.url"
        "${WINDOWS_DEPS_DIR}/sdl3.tar.gz"
        "${WINDOWS_DEPS_DIR}/sdl3_extracted"
        "Windows SDL3"
    )

    win_fetch_and_extract(
        "${WIN_SDL3_TTF_URL}"
        "${WINDOWS_DEPS_DIR}/sdl3_ttf.url"
        "${WINDOWS_DEPS_DIR}/sdl3_ttf.tar.gz"
        "${WINDOWS_DEPS_DIR}/ttf_extracted"
        "Windows SDL3_ttf"
    )

    # Always ensure Lua is available for Windows builds unless explicitly overridden
    if(NOT (DEFINED LUA_INCLUDE_DIR AND DEFINED LUA_LIBRARIES))
        set(WIN_LUA_DIR "${WINDOWS_DEPS_DIR}/lua_extracted")
        set(LUA_STAMP "${WINDOWS_DEPS_DIR}/lua.url")
        set(LUA_EXPECTED_STAMP "${WIN_LUA_URL}\n")
        set(LUA_CURRENT_STAMP "")
        if(EXISTS "${LUA_STAMP}")
            file(READ "${LUA_STAMP}" LUA_CURRENT_STAMP)
        endif()

        if(WIN_FORCE_REDOWNLOAD OR NOT EXISTS "${WIN_LUA_DIR}/lib/liblua.a" OR NOT LUA_CURRENT_STAMP STREQUAL LUA_EXPECTED_STAMP)
            if(NOT WIN_LUA_URL STREQUAL "")
                file(REMOVE_RECURSE "${WIN_LUA_DIR}" "${WINDOWS_DEPS_DIR}/lua_src_tmp")
                set(LUA_ARCHIVE "${WINDOWS_DEPS_DIR}/lua_src.tar.gz")
                file(DOWNLOAD "${WIN_LUA_URL}" "${LUA_ARCHIVE}" SHOW_PROGRESS STATUS LUA_DL_STATUS)
                list(GET LUA_DL_STATUS 0 LUA_DL_CODE)
                if(NOT LUA_DL_CODE EQUAL 0)
                    message(FATAL_ERROR "Failed to download Windows Lua: ${LUA_DL_STATUS}")
                endif()

                set(LUA_SRC_TMP "${WINDOWS_DEPS_DIR}/lua_src_tmp")
                file(MAKE_DIRECTORY "${LUA_SRC_TMP}")
                file(ARCHIVE_EXTRACT INPUT "${LUA_ARCHIVE}" DESTINATION "${LUA_SRC_TMP}")

                file(GLOB LUA_SRC_DIRS "${LUA_SRC_TMP}/lua-*")
                list(GET LUA_SRC_DIRS 0 LUA_SRC_DIR)

                set(LUA_CC "${WIN_ARCH_DIR}-gcc")
                if(CMAKE_C_COMPILER)
                    set(LUA_CC "${CMAKE_C_COMPILER}")
                endif()

                execute_process(
                    COMMAND make mingw
                        "CC=${LUA_CC}"
                        "AR=${WIN_ARCH_DIR}-ar r"
                        "RANLIB=${WIN_ARCH_DIR}-ranlib"
                    WORKING_DIRECTORY "${LUA_SRC_DIR}"
                    RESULT_VARIABLE LUA_MAKE_RES
                )
                if(NOT LUA_MAKE_RES EQUAL 0)
                    message(FATAL_ERROR "Failed to cross-build Windows Lua")
                endif()

                file(MAKE_DIRECTORY "${WIN_LUA_DIR}/include" "${WIN_LUA_DIR}/lib" "${WIN_LUA_DIR}/bin")
                file(COPY
                    "${LUA_SRC_DIR}/src/lua.h"
                    "${LUA_SRC_DIR}/src/luaconf.h"
                    "${LUA_SRC_DIR}/src/lualib.h"
                    "${LUA_SRC_DIR}/src/lauxlib.h"
                    DESTINATION "${WIN_LUA_DIR}/include"
                )
                file(COPY "${LUA_SRC_DIR}/src/liblua.a"
                    DESTINATION "${WIN_LUA_DIR}/lib"
                )
                file(GLOB LUA_BUILT_DLLS "${LUA_SRC_DIR}/src/*.dll")
                if(LUA_BUILT_DLLS)
                    file(COPY ${LUA_BUILT_DLLS} DESTINATION "${WIN_LUA_DIR}/bin")
                endif()
                file(WRITE "${LUA_STAMP}" "${LUA_EXPECTED_STAMP}")
            endif()
        endif()

        set(LUA_INCLUDE_DIR "${WIN_LUA_DIR}/include")
        file(GLOB LUA_LIBRARIES "${WIN_LUA_DIR}/lib/*.a" "${WIN_LUA_DIR}/lib/*.dll.a")
    endif()

        # Minimal <uuid/uuid.h> shim backed by Windows RPC UUID APIs (no uuid_t/UUID collision)
    set(WIN_UUID_INC_DIR "${WINDOWS_DEPS_DIR}/uuid_shim/include")
    set(WIN_UUID_SHIM_HEADER "${WIN_UUID_INC_DIR}/uuid/uuid.h")
    set(WIN_UUID_SHIM_VERSION "1")
    set(WIN_UUID_STAMP "${WINDOWS_DEPS_DIR}/uuid_shim.ver")
    set(WIN_UUID_CURRENT_VER "")
    if(EXISTS "${WIN_UUID_STAMP}")
        file(READ "${WIN_UUID_STAMP}" WIN_UUID_CURRENT_VER)
    endif()

    if(WIN_FORCE_REDOWNLOAD OR NOT EXISTS "${WIN_UUID_SHIM_HEADER}" OR NOT WIN_UUID_CURRENT_VER STREQUAL "${WIN_UUID_SHIM_VERSION}")
        file(REMOVE_RECURSE "${WIN_UUID_INC_DIR}")
        file(MAKE_DIRECTORY "${WIN_UUID_INC_DIR}/uuid")
        file(WRITE "${WIN_UUID_SHIM_HEADER}" [=[
#ifndef ENGINE_WIN_UUID_SHIM_H
#define ENGINE_WIN_UUID_SHIM_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef UUID_STR_LEN
#define UUID_STR_LEN 37
#endif

#ifndef RPC_S_OK
#define RPC_S_OK 0L
#endif

typedef struct {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t  Data4[8];
} engine_win_uuid_t;

typedef unsigned char uuid_t[16];

__declspec(dllimport) long __stdcall UuidCreate(engine_win_uuid_t *Uuid);
__declspec(dllimport) long __stdcall UuidCreateSequential(engine_win_uuid_t *Uuid);

static inline void uuid_generate(uuid_t out) {
    engine_win_uuid_t u;
    if (UuidCreate(&u) != RPC_S_OK) {
        UuidCreateSequential(&u);
    }
    memcpy(out, &u, sizeof(uuid_t));
}

static inline void uuid_generate_random(uuid_t out) {
    uuid_generate(out);
}

static inline void uuid_unparse_lower(const uuid_t uu, char *out) {
    const engine_win_uuid_t *u = (const engine_win_uuid_t *)uu;
    snprintf(
        out,
        UUID_STR_LEN,
        "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        (unsigned int)u->Data1,
        (unsigned int)u->Data2,
        (unsigned int)u->Data3,
        (unsigned int)u->Data4[0], (unsigned int)u->Data4[1],
        (unsigned int)u->Data4[2], (unsigned int)u->Data4[3],
        (unsigned int)u->Data4[4], (unsigned int)u->Data4[5],
        (unsigned int)u->Data4[6], (unsigned int)u->Data4[7]
    );
}

static inline void uuid_unparse(const uuid_t uu, char *out) {
    uuid_unparse_lower(uu, out);
}

#endif
]=])
        file(WRITE "${WIN_UUID_STAMP}" "${WIN_UUID_SHIM_VERSION}")
    endif()

    file(GLOB SDL3_ROOT "${WINDOWS_DEPS_DIR}/sdl3_extracted/SDL3-*")
    file(GLOB TTF_ROOT "${WINDOWS_DEPS_DIR}/ttf_extracted/SDL3_ttf-*")
    list(GET SDL3_ROOT 0 SDL3_ROOT)
    list(GET TTF_ROOT 0 TTF_ROOT)

    target_include_directories(${PROJECT_NAME} PRIVATE
        "${SDL3_ROOT}/${WIN_ARCH_DIR}/include"
        "${TTF_ROOT}/${WIN_ARCH_DIR}/include"
        "${LUA_INCLUDE_DIR}"
        "${WIN_UUID_INC_DIR}"
    )

    target_link_directories(${PROJECT_NAME} PRIVATE
        "${SDL3_ROOT}/${WIN_ARCH_DIR}/lib"
        "${TTF_ROOT}/${WIN_ARCH_DIR}/lib"
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
        SDL3
        SDL3_ttf
        ${LUA_LIBRARIES}
        rpcrt4
        ws2_32
    )

    file(GLOB SDL3_DLLS "${SDL3_ROOT}/${WIN_ARCH_DIR}/bin/*.dll")
    file(GLOB TTF_DLLS "${TTF_ROOT}/${WIN_ARCH_DIR}/bin/*.dll")
    file(GLOB LUA_DLLS "${WINDOWS_DEPS_DIR}/lua_extracted/bin/*.dll")
    set(WIN_RUNTIME_DLLS ${SDL3_DLLS} ${TTF_DLLS} ${LUA_DLLS})
    if(WIN_RUNTIME_DLLS)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${WIN_RUNTIME_DLLS}
                $<TARGET_FILE_DIR:${PROJECT_NAME}>
        )
    endif()
else() # Linux build
    find_package(SDL3 REQUIRED)
    find_package(SDL3_ttf REQUIRED)
    find_package(Lua REQUIRED)

    find_path(UUID_INCLUDE_DIR NAMES uuid/uuid.h)
    find_library(UUID_LIBRARY NAMES uuid)
    if(NOT UUID_INCLUDE_DIR OR NOT UUID_LIBRARY)
        message(FATAL_ERROR "libuuid not found (install util-linux / libuuid development headers)")
    endif()

    target_include_directories(${PROJECT_NAME} PRIVATE
        "${UUID_INCLUDE_DIR}"
        ${LUA_INCLUDE_DIR}
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
        SDL3::SDL3
        SDL3_ttf::SDL3_ttf
        ${UUID_LIBRARY}
        ${LUA_LIBRARIES}
    )

    if(UNIX)
        target_link_libraries(${PROJECT_NAME} PRIVATE m)
    endif()
endif()