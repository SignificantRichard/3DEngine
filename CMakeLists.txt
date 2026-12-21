cmake_minimum_required(VERSION 3.24)
project(Engine LANGUAGES C)

option(WINDOWS_CROSS_COMPILE "Cross-compile from Linux for Windows (MinGW-w64)" OFF)
set(WINDOWS_DEPS_DIR "" CACHE PATH "Path to pre-extracted Windows SDL3/SDL3_ttf/Lua packages")

set(WIN_SDL3_URL "https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-devel-3.4.22-mingw.tar.gz" CACHE STRING "Windows SDL3 MinGW archive URL")
set(WIN_SDL3_TTF_URL "https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-devel-3.2.2-mingw.tar.gz" CACHE STRING "Windows SDL3_ttf MinGW archive URL")
set(WIN_LUA_URL "https://www.lua.org/ftp/lua-5.4.8.tar.gz" CACHE STRING "Lua source tarball for Windows MinGW cross-build")

set(SOURCE_FILES
    ./source/engine/controller.c
    ./source/engine/asset_manager.c
    ./source/engine/files.c
    ./source/engine/image.c
    ./source/engine/vector.c
    ./source/engine/face.c
    ./source/engine/mesh.c
    ./source/engine/mesh_extended.c
    ./source/engine/world.c
    ./source/engine/ray.c
    ./source/engine/instances.c
    ./source/engine/render.c
    ./source/engine/ui.c
    ./source/engine/ui_render.c
    ./source/engine/main.c
    ./source/engine/entry.c
    ./source/engine/lua_bindings.c
    ./source/engine/physics.c
)

add_executable(${PROJECT_NAME} ${SOURCE_FILES})

if(WINDOWS_CROSS_COMPILE OR WIN32)
    set(WIN_ARCH_DIR "x86_64-w64-mingw32")

    if(WINDOWS_DEPS_DIR STREQUAL "")
        set(WINDOWS_DEPS_DIR "${CMAKE_BINARY_DIR}/_win_deps")
    endif()
    file(MAKE_DIRECTORY "${WINDOWS_DEPS_DIR}")

    set(SDL3_ARCHIVE "${WINDOWS_DEPS_DIR}/sdl3.tar.gz")
    set(TTF_ARCHIVE "${WINDOWS_DEPS_DIR}/sdl3_ttf.tar.gz")

    if(NOT EXISTS "${WINDOWS_DEPS_DIR}/sdl3_extracted")
        file(DOWNLOAD "${WIN_SDL3_URL}" "${SDL3_ARCHIVE}" SHOW_PROGRESS STATUS SDL_DL_STATUS)
        list(GET SDL_DL_STATUS 0 SDL_DL_CODE)
        if(NOT SDL_DL_CODE EQUAL 0)
            message(FATAL_ERROR "Failed to download Windows SDL3: ${SDL_DL_STATUS}")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${SDL3_ARCHIVE}" DESTINATION "${WINDOWS_DEPS_DIR}/sdl3_extracted")
    endif()

    if(NOT EXISTS "${WINDOWS_DEPS_DIR}/ttf_extracted")
        file(DOWNLOAD "${WIN_SDL3_TTF_URL}" "${TTF_ARCHIVE}" SHOW_PROGRESS STATUS TTF_DL_STATUS)
        list(GET TTF_DL_STATUS 0 TTF_DL_CODE)
        if(NOT TTF_DL_CODE EQUAL 0)
            message(FATAL_ERROR "Failed to download Windows SDL3_ttf: ${TTF_DL_STATUS}")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${TTF_ARCHIVE}" DESTINATION "${WINDOWS_DEPS_DIR}/ttf_extracted")
    endif()

    # Always ensure Lua is available for Windows builds unless explicitly overridden
    if(NOT (DEFINED LUA_INCLUDE_DIR AND DEFINED LUA_LIBRARIES))
        set(WIN_LUA_DIR "${WINDOWS_DEPS_DIR}/lua_extracted")
        if(NOT EXISTS "${WIN_LUA_DIR}/lib/liblua.a" AND NOT WIN_LUA_URL STREQUAL "")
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
        endif()

        set(LUA_INCLUDE_DIR "${WIN_LUA_DIR}/include")
        file(GLOB LUA_LIBRARIES "${WIN_LUA_DIR}/lib/*.a" "${WIN_LUA_DIR}/lib/*.dll.a")
    endif()

    file(GLOB SDL3_ROOT "${WINDOWS_DEPS_DIR}/sdl3_extracted/SDL3-*")
    file(GLOB TTF_ROOT "${WINDOWS_DEPS_DIR}/ttf_extracted/SDL3_ttf-*")
    list(GET SDL3_ROOT 0 SDL3_ROOT)
    list(GET TTF_ROOT 0 TTF_ROOT)

    target_include_directories(${PROJECT_NAME} PRIVATE
        "${SDL3_ROOT}/${WIN_ARCH_DIR}/include"
        "${TTF_ROOT}/${WIN_ARCH_DIR}/include"
        "${LUA_INCLUDE_DIR}"
    )

    target_link_directories(${PROJECT_NAME} PRIVATE
        "${SDL3_ROOT}/${WIN_ARCH_DIR}/lib"
        "${TTF_ROOT}/${WIN_ARCH_DIR}/lib"
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
        SDL3
        SDL3_ttf
        ${LUA_LIBRARIES}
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
else() # Linux comp
    find_package(SDL3 REQUIRED)
    find_package(SDL3_ttf REQUIRED)
    find_package(Lua REQUIRED)

    target_link_libraries(${PROJECT_NAME} PRIVATE
        SDL3::SDL3
        SDL3_ttf::SDL3_ttf
    )

    target_include_directories(${PROJECT_NAME} PRIVATE ${LUA_INCLUDE_DIR})
    target_link_libraries(${PROJECT_NAME} PRIVATE ${LUA_LIBRARIES})

    if(UNIX)
        target_link_libraries(${PROJECT_NAME} PRIVATE m)
    endif()
endif()
