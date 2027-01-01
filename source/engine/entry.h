#ifndef ENTRY_H
#define ENTRY_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "vector.h"
#include "controller.h"
#include "instances.h"
#include "lua_bindings.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

/**
 * @brief Action before frame
 * 
 * @param L 
 * @param world 
 * @param delta 
 */
void preframe(lua_State* L, World* world, float delta);
/**
 * @brief Action during frame step
 * 
 * @param L 
 * @param world 
 * @param delta 
 */
void onFrame(lua_State* L, World* world, float delta);
/**
 * @brief Input polling
 * 
 * @param L 
 * @param body 
 * @param delta 
 * @param gamepad 
 */
void pollInput(lua_State* L, Body* body, float delta, SDL_Gamepad* gamepad);
/**
 * @brief On creation of game world
 * 
 * @param L 
 */
void onLoad(lua_State* L);

#endif