#include <stdio.h>
#include <SDL3/SDL.h>
#include "vector.h"
#include "instances.h"
#include "world.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h> 

void preframe(lua_State* L, World* world, float delta);
void onFrame(lua_State* L, World* world, float delta);
void pollInput(lua_State* L, Body* body, float delta, SDL_Gamepad* gamepad);
void onLoad(lua_State* L);