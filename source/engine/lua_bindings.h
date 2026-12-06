#ifndef LUA_BINDINGS_H
#define LUA_BINDINGS_H

#include <lua.h>
#include <lauxlib.h>
#include "vector.h"
#include "world.h"
#include "instances.h"
#include "mesh.h"
#include "ray.h"
#include "asset_manager.h"

#define MT_VECTOR "Engine.Vector"
#define MT_BODY   "Engine.Body"
#define MT_WORLD  "Engine.World"
#define MT_CAMERA "Engine.Camera"
#define MT_ASSET_MANAGER "AssetManager"

typedef struct {
    AssetManager* ptr;
} LuaAssetManager;

LuaAssetManager* pushLuaAssetManager(lua_State* L, AssetManager* am);
AssetManager* checkLuaAssetManager(lua_State* L, int idx);

typedef struct {
    Vector value;
    Vector* ptr; // non-NULL when referencing an existing Vector in C
} LuaVector;

typedef struct {
    Body* ptr; // non-owning pointer to mutable C Body (e.g. player)
} LuaBody;

typedef struct {
    World* ptr; // non-owning pointer to mutable C World
} LuaWorld;

typedef struct {
    Camera* ptr; // non-owning pointer to mutable C Camera
} LuaCamera;

void registerLuaTypes(lua_State* L);

Vector* lua_vec_target(LuaVector* lv);
LuaVector* pushLuaVector(lua_State* L, Vector v);
LuaVector* pushLuaVectorRef(lua_State* L, Vector* ptr);
LuaBody*   pushLuaBody(lua_State* L, Body* body);
LuaWorld*  pushLuaWorld(lua_State* L, World* world);

Vector* checkLuaVector(lua_State* L, int idx);
Body*   checkLuaBody(lua_State* L, int idx);
World*  checkLuaWorld(lua_State* L, int idx);

LuaCamera* pushLuaCamera(lua_State* L, Camera* camera);
Camera*    checkLuaCamera(lua_State* L, int idx);

int l_load_mesh(lua_State* L);
int l_loadTexture(lua_State* L);
int l_raycast(lua_State *L);
int l_world_rescale_mesh(lua_State* L);

#endif