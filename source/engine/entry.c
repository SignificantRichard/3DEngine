// Function that calls lua

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "vector.h"
#include "controller.h"
#include "instances.h"
#include "settings.h"
#include "world.h"
#include "lua_bindings.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h> 

void onLoad(lua_State* L) {
    lua_getglobal(L, "OnCreate");

    if (!lua_isfunction(L, -1)) {
        puts("fail");
        lua_pop(L, 1);
        return;
    }

    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua preframe error: %s\n", lua_tostring(L, -1));
        puts("error in onLoad");
        lua_pop(L, 1); // pop error message
        return;
    }
}

void preframe(lua_State* L, float delta) {
    lua_getglobal(L, "Preframe");

    if (!lua_isfunction(L, -1)) {
        puts("fail");
        lua_pop(L, 1);
        return;
    }

    lua_pushnumber(L, (lua_Number)delta);

    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua preframe error: %s\n", lua_tostring(L, -1));
        puts("error in preframe");
        lua_pop(L, 1); // pop error message
        return;
    }
}

void onFrame(lua_State* L, float delta) {
    lua_getglobal(L, "OnFrame");

    if (!lua_isfunction(L, -1)) {
        puts("fail");
        lua_pop(L, 1);
        return;
    }

    lua_pushnumber(L, (lua_Number)delta);

    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua OnFrame error: %s\n", lua_tostring(L, -1));
        puts("error in OnFrame");
        lua_pop(L, 1); // pop error message
        return;
    }
}

void pollInput(lua_State* L, Body* body, float delta, SDL_Gamepad* gamepad) {
    (void)body;
    const bool* keyStates = SDL_GetKeyboardState(NULL);
    ControllerOutput output = {0};
    getGamepadInputs(&output, gamepad);

    lua_getglobal(L, "OnInput");
    if (!lua_isfunction(L, -1)) {
        printf("OnInput is not a function (type=%s)\n", luaL_typename(L, -1));
        lua_pop(L, 1);
        return;
    }

    lua_newtable(L);
    for (int i = 0; i < SDL_SCANCODE_COUNT; i++) {
        lua_pushboolean(L, keyStates[i]);
        lua_rawseti(L, -2, i + 1);
    }

    lua_pushnumber(L, (lua_Number)delta);

    Vector mouseDelta = blankVector();
    SDL_GetRelativeMouseState(&mouseDelta.x, &mouseDelta.y);
    pushLuaVector(L, mouseDelta);

    uint32_t buttons = output.buttons;
    lua_newtable(L);
    for (int i = 0; i < 16; i++) {
        lua_pushboolean(L, (buttons & 1u) != 0);
        lua_rawseti(L, -2, i + 1);
        buttons >>= 1;
    }

    lua_pushnumber(L, output.lt);
    lua_pushnumber(L, output.rt);

    pushLuaVector(L, output.left);
    pushLuaVector(L, output.right);

    if (lua_pcall(L, 8, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua OnInput error: %s\n", lua_tostring(L, -1));
        puts("error in OnInput");
        lua_pop(L, 1);
        return;
    }
}