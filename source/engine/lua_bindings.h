/**
 * Most Lua bindings go here. Some globals are bound in main.c
 */

#ifndef LUA_BINDINGS_H
#define LUA_BINDINGS_H

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "vector.h"
#include "world.h"
#include "instances.h"
#include "asset_manager.h"
#include "ui.h"
#include "mesh.h"
#include "mesh_extended.h"
#include "ray.h"
#include <lauxlib.h>
#include <lua.h>
#include <string.h>

#define MT_VECTOR       "Engine.Vector"
#define MT_BODY         "Engine.Body"
#define MT_WORLD        "Engine.World"
#define MT_CAMERA       "Engine.Camera"
#define MT_ASSET_MANAGER "AssetManager"
#define MT_TEXTLABEL    "Engine.TextLabel"
#define MT_BOX          "Engine.Box"
#define MT_BOXEDLABEL   "Engine.BoxedLabel"
#define MT_UIMANAGER    "Engine.UIManager"
#define MT_UIHANDLE     "Engine.UIHandle"
#define MT_RELATION     "Engine.Relation"

typedef struct {
    Relation* ptr;
    bool owned; // true if allocated via createRelationHeap for Lua
} LuaRelation;

LuaRelation* pushLuaRelation(lua_State* L, Relation* rel, bool owned);
Relation*    checkLuaRelation(lua_State* L, int idx);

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

typedef struct {
    Label label;
    Label* ptr;
} LuaTextLabel;

typedef struct {
    UIBox box;
    UIBox* ptr;
} LuaBox;

typedef struct {
    UIBoxedLabel boxedLabel;
    UIBoxedLabel* ptr;
} LuaBoxedLabel;

typedef struct {
    UIManager* ptr;
    SDL_GPUDevice* device;
} LuaUIManager;

typedef enum {
    UI_ELEM_NONE = 0,
    UI_ELEM_LABEL,
    UI_ELEM_BOX,
    UI_ELEM_BOXED_LABEL
} UIElementKind;

typedef struct {
    UIHandle handle;
    UIElementKind kind;
    UIManager* manager;
    SDL_GPUDevice* device;
} LuaUIHandle;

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

LuaTextLabel* pushLuaTextLabel(lua_State* L, Label* label);
LuaTextLabel* pushLuaTextLabelOwned(lua_State* L, Label label);
Label*        checkLuaTextLabel(lua_State* L, int idx);

LuaBox* pushLuaBox(lua_State* L, UIBox* box);
LuaBox* pushLuaBoxOwned(lua_State* L, UIBox box);
UIBox*  checkLuaBox(lua_State* L, int idx);

LuaBoxedLabel* pushLuaBoxedLabel(lua_State* L, UIBoxedLabel* boxedLabel);
LuaBoxedLabel* pushLuaBoxedLabelOwned(lua_State* L, UIBoxedLabel boxedLabel);
UIBoxedLabel*  checkLuaBoxedLabel(lua_State* L, int idx);

LuaUIManager* pushLuaUIManager(lua_State* L, UIManager* manager, SDL_GPUDevice* device);
UIManager*    checkLuaUIManager(lua_State* L, int idx);

LuaUIHandle* pushLuaUIHandle(lua_State* L, UIHandle handle, UIElementKind kind,
                             UIManager* manager, SDL_GPUDevice* device);
LuaUIHandle* checkLuaUIHandle(lua_State* L, int idx);

int l_load_mesh(lua_State* L);
int l_loadTexture(lua_State* L);
int l_raycast(lua_State *L);
int l_world_rescale_mesh(lua_State* L);

#endif
