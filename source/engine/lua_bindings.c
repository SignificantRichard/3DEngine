/**
 * Lua is bound here.
 * If any errors happen when editing while not being lua, trace from this file
 * :/
*/

#include "lua_bindings.h"

static SDL_GPUDevice* device = NULL;

void luaRegesterGPU(SDL_GPUDevice* d) {
    device = d;
}

LuaVector* pushLuaVector(lua_State* L, Vector v) {
    LuaVector* lv = (LuaVector*)lua_newuserdatauv(L, sizeof(LuaVector), 0);
    lv->value = v;
    lv->ptr = NULL;
    luaL_getmetatable(L, MT_VECTOR);
    lua_setmetatable(L, -2);
    return lv;
}

LuaVector* pushLuaVectorRef(lua_State* L, Vector* ptr) {
    LuaVector* lv = (LuaVector*)lua_newuserdatauv(L, sizeof(LuaVector), 0);
    lv->value = blankVector();
    lv->ptr = ptr;
    luaL_getmetatable(L, MT_VECTOR);
    lua_setmetatable(L, -2);
    return lv;
}

Vector* lua_vec_target(LuaVector* lv) {
    return lv->ptr ? lv->ptr : &lv->value;
}

Vector* checkLuaVector(lua_State* L, int idx) {
    LuaVector* lv = (LuaVector*)luaL_checkudata(L, idx, MT_VECTOR);
    return lua_vec_target(lv);
}

static int l_vec_new(lua_State* L) {
    float x = (float)luaL_optnumber(L, 1, 0.0);
    float y = (float)luaL_optnumber(L, 2, 0.0);
    float z = (float)luaL_optnumber(L, 3, 0.0);
    pushLuaVector(L, createVector(x, y, z));
    return 1;
}

static int l_vec_index(lua_State* L) {
    Vector* v = checkLuaVector(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "x") == 0) { lua_pushnumber(L, v->x); return 1; }
    if (strcmp(key, "y") == 0) { lua_pushnumber(L, v->y); return 1; }
    if (strcmp(key, "z") == 0) { lua_pushnumber(L, v->z); return 1; }

    // Fallback to metatable methods (e.g., clone, length, normalize)
    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_vec_newindex(lua_State* L) {
    Vector* v = checkLuaVector(L, 1);
    const char* key = luaL_checkstring(L, 2);
    float val = (float)luaL_checknumber(L, 3);

    if (strcmp(key, "x") == 0) { v->x = val; return 0; }
    if (strcmp(key, "y") == 0) { v->y = val; return 0; }
    if (strcmp(key, "z") == 0) { v->z = val; return 0; }

    return luaL_error(L, "unknown or read-only Vector field '%s'", key);
}

static int l_vec_add(lua_State* L) {
    Vector* a = checkLuaVector(L, 1);
    Vector* b = checkLuaVector(L, 2);
    pushLuaVector(L, createVector(a->x + b->x, a->y + b->y, a->z + b->z));
    return 1;
}

static int l_vec_sub(lua_State* L) {
    Vector* a = checkLuaVector(L, 1);
    Vector* b = checkLuaVector(L, 2);
    pushLuaVector(L, createVector(a->x - b->x, a->y - b->y, a->z - b->z));
    return 1;
}

static int l_vec_mul(lua_State* L) {
    if (lua_isnumber(L, 1)) {
        float s = (float)lua_tonumber(L, 1);
        Vector* v = checkLuaVector(L, 2);
        pushLuaVector(L, createVector(v->x * s, v->y * s, v->z * s));
        return 1;
    }
    Vector* v = checkLuaVector(L, 1);
    if (lua_isnumber(L, 2)) {
        float s = (float)lua_tonumber(L, 2);
        pushLuaVector(L, createVector(v->x * s, v->y * s, v->z * s));
        return 1;
    }
    Vector* b = checkLuaVector(L, 2);
    pushLuaVector(L, createVector(v->x * b->x, v->y * b->y, v->z * b->z));
    return 1;
}

static int l_vec_tostring(lua_State* L) {
    Vector* v = checkLuaVector(L, 1);
    lua_pushfstring(L, "Vector(%f, %f, %f)", v->x, v->y, v->z);
    return 1;
}

/* ---------------- Body ---------------- */

LuaBody* pushLuaBody(lua_State* L, Body* body) {
    LuaBody* lb = (LuaBody*)lua_newuserdatauv(L, sizeof(LuaBody), 0);
    lb->ptr = body;
    luaL_getmetatable(L, MT_BODY);
    lua_setmetatable(L, -2);
    return lb;
}

Body* checkLuaBody(lua_State* L, int idx) {
    LuaBody* lb = (LuaBody*)luaL_checkudata(L, idx, MT_BODY);
    if (!lb->ptr) {
        luaL_error(L, "Body reference is NULL");
    }
    return lb->ptr;
}

// Helper to push a Vector userdata that writes back to a target Vector* when mutated in Lua,
// or push a fresh Vector copy. Here we push a copy for reads and assign back on write.
static int l_body_index(lua_State* L) {
    Body* b = checkLuaBody(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0)          { pushLuaVectorRef(L, &b->position); return 1; }
    if (strcmp(key, "rotation") == 0)          { pushLuaVectorRef(L, &b->rotation); return 1; }
    if (strcmp(key, "velocity") == 0)          { pushLuaVectorRef(L, &b->velocity); return 1; }
    if (strcmp(key, "movementDirection") == 0) { pushLuaVectorRef(L, &b->movementDirection); return 1; }
    if (strcmp(key, "rotationDirection") == 0) { pushLuaVectorRef(L, &b->rotationDirection); return 1; }
    if (strcmp(key, "hipHeight") == 0)         { lua_pushnumber(L, b->hipHeight); return 1; }
    if (strcmp(key, "touchingGround") == 0)    { lua_pushboolean(L, b->touchingGround != 0); return 1; }
    if (strcmp(key, "speed") == 0)    { lua_pushnumber(L, b->speed != 0); return 1; }

    return luaL_error(L, "unknown Body field '%s'", key);
}

static int l_body_newindex(lua_State* L) {
    Body* b = checkLuaBody(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0)          { b->position = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "rotation") == 0)          { b->rotation = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "velocity") == 0)          { b->velocity = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "movementDirection") == 0) { b->movementDirection = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "rotationDirection") == 0) { b->rotationDirection = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "hipHeight") == 0)         { b->hipHeight = (float)luaL_checknumber(L, 3); return 0; }
    if (strcmp(key, "touchingGround") == 0)    { b->touchingGround = lua_toboolean(L, 3) ? 1 : 0; return 0; }
    if (strcmp(key, "speed") == 0)         { b->speed = (float)luaL_checknumber(L, 3); return 0; }

    return luaL_error(L, "unknown or read-only Body field '%s'", key);
}

/* ---------------- Camera ---------------- */

LuaCamera* pushLuaCamera(lua_State* L, Camera* camera) {
    LuaCamera* lc = (LuaCamera*)lua_newuserdatauv(L, sizeof(LuaCamera), 0);
    lc->ptr = camera;
    luaL_getmetatable(L, MT_CAMERA);
    lua_setmetatable(L, -2);
    return lc;
}

Camera* checkLuaCamera(lua_State* L, int idx) {
    LuaCamera* lc = (LuaCamera*)luaL_checkudata(L, idx, MT_CAMERA);
    if (!lc->ptr) {
        luaL_error(L, "Camera reference is NULL");
    }
    return lc->ptr;
}

static int l_camera_index(lua_State* L) {
    Camera* c = checkLuaCamera(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0) { pushLuaVectorRef(L, &c->position); return 1; }
    if (strcmp(key, "rotation") == 0) { pushLuaVectorRef(L, &c->rotation); return 1; }

    return luaL_error(L, "unknown Camera field '%s'", key);
}

static int l_camera_newindex(lua_State* L) {
    Camera* c = checkLuaCamera(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0) { c->position = *checkLuaVector(L, 3); return 0; }
    if (strcmp(key, "rotation") == 0) { c->rotation = *checkLuaVector(L, 3); return 0; }

    return luaL_error(L, "unknown or read-only Camera field '%s'", key);
}

LuaWorld* pushLuaWorld(lua_State* L, World* world) {
    LuaWorld* lw = (LuaWorld*)lua_newuserdatauv(L, sizeof(LuaWorld), 0);
    lw->ptr = world;
    luaL_getmetatable(L, MT_WORLD);
    lua_setmetatable(L, -2);
    return lw;
}

World* checkLuaWorld(lua_State* L, int idx) {
    LuaWorld* lw = (LuaWorld*)luaL_checkudata(L, idx, MT_WORLD);
    if (!lw->ptr) {
        luaL_error(L, "World reference is NULL");
    }
    return lw->ptr;
}

static int l_world_set_mesh_pos(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    Vector* pos = checkLuaVector(L, 3);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    w->meshes[idx].position = *pos;
    return 0;
}

static int l_world_get_mesh_pos(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    pushLuaVector(L, w->meshes[idx].position);
    return 1;
}

static int l_world_get_mesh_alpha(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    lua_pushnumber(L, (lua_Number)w->meshes[idx].alpha);
    return 0;
}

static int l_world_set_mesh_alpha(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    w->meshes[idx].alpha = (float)luaL_checknumber(L, 3);
    printf("setting alpha %f\n", w->meshes[idx].alpha);
    return 0;
}

static int l_world_set_mesh_rot(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    Vector* rot = checkLuaVector(L, 3);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    w->meshes[idx].rotation = *rot;
    return 0;
}

static int l_world_get_mesh_rot(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    pushLuaVector(L, w->meshes[idx].rotation);
    return 0;
}

static int l_world_set_mesh_texture(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    const char* texPath = luaL_checkstring(L, 3);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    w->meshes[idx].texture = (char*)texPath;
    return 0;
}

static int l_world_set_mesh_collision(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    int enabled = lua_toboolean(L, 3) ? 1 : 0;
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    w->meshes[idx].collision = (uint8_t)enabled;
    return 0;
}

static int l_world_get_mesh_collision(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }
    lua_pushboolean(L, w->meshes[idx].collision != 0);
    return 1;
}

static int l_world_index(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "character") == 0) {
        if (!w->character) {
            lua_pushnil(L);
            return 1;
        }
        pushLuaBody(L, w->character);
        return 1;
    }

    if (strcmp(key, "worldSize") == 0) {
        lua_pushinteger(L, w->worldSize);
        return 1;
    }

    if (strcmp(key, "relationships") == 0 || strcmp(key, "root") == 0) {
        pushLuaRelation(L, &w->relationships, false);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_world_newindex(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "character") == 0) {
        if (lua_isnil(L, 3)) {
            w->character = NULL;
            return 0;
        }
        w->character = checkLuaBody(L, 3);
        return 0;
    }

    if (strcmp(key, "worldSize") == 0) {
        w->worldSize = (int)luaL_checkinteger(L, 3);
        return 0;
    }

    return luaL_error(L, "unknown or read-only World field '%s'", key);
}

/* ---------------- AssetManager ---------------- */

LuaAssetManager* pushLuaAssetManager(lua_State* L, AssetManager* am) {
    LuaAssetManager* lam = (LuaAssetManager*)lua_newuserdatauv(L, sizeof(LuaAssetManager), 0);
    lam->ptr = am;
    luaL_getmetatable(L, MT_ASSET_MANAGER);
    lua_setmetatable(L, -2);
    return lam;
}

AssetManager* checkLuaAssetManager(lua_State* L, int idx) {
    LuaAssetManager* lam = (LuaAssetManager*)luaL_checkudata(L, idx, MT_ASSET_MANAGER);
    if (!lam->ptr) {
        luaL_error(L, "AssetManager reference is NULL");
    }
    return lam->ptr;
}

// am:loadTexture("path/to/tex.lif") -> returns integer asset index
static int l_am_load_texture(lua_State* L) {
    AssetManager* am = checkLuaAssetManager(L, 1);
    const char* path = luaL_checkstring(L, 2);
    int idx = loadImageAsset(am, (char*)path);
    lua_pushinteger(L, idx);
    return 1;
}

// am:findTexture("path/to/tex.lif") -> returns integer asset index (or -1 if not found)
static int l_am_find_texture(lua_State* L) {
    AssetManager* am = checkLuaAssetManager(L, 1);
    const char* path = luaL_checkstring(L, 2);
    int idx = lookForImageAsset(am, (char*)path);
    lua_pushinteger(L, idx);
    return 1;
}

// am:removeTexture(index)
static int l_am_remove_texture(lua_State* L) {
    AssetManager* am = checkLuaAssetManager(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    removeImageFromAssetManager(am, idx);
    return 0;
}

static int l_am_index(lua_State* L) {
    AssetManager* am = checkLuaAssetManager(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "textureCount") == 0) {
        lua_pushinteger(L, am->textureCount);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_am_newindex(lua_State* L) {
    checkLuaAssetManager(L, 1);
    const char* key = luaL_checkstring(L, 2);
    return luaL_error(L, "unknown or read-only AssetManager field '%s'", key);
}

int l_load_mesh(lua_State* L) {
    size_t len = 0;
    const char* path = luaL_checklstring(L, 1, &len);

    World* w = NULL;
    lua_getglobal(L, "world");
    if (lua_isuserdata(L, -1)) {
        w = checkLuaWorld(L, -1);
    }
    lua_pop(L, 1);

    if (!w) {
        return luaL_error(L, "loadMesh: missing valid World");
    }

    AssetManager* am = checkLuaAssetManager(L, 2);
    lua_pop(L, 2);
    loadAndAddModel(w, device, am, (char*)path);
    w->meshes[w->worldSize - 1].texture = "./source/res/images/default.lif";

    lua_pushinteger(L, w->worldSize);
    return 1;
}

int l_loadTexture(lua_State* L) {
    size_t len = 0;
    const char* path = luaL_checklstring(L, 1, &len);

    return 0;
}

static Vector read_lua_vec3(lua_State *L, int idx, const char *arg_name) {
    Vector v = {0.0f, 0.0f, 0.0f};

    if (luaL_testudata(L, idx, MT_VECTOR) != NULL) {
        return *checkLuaVector(L, idx);
    }

    if (!lua_istable(L, idx)) {
        luaL_argerror(L, idx, arg_name);
    }

    lua_getfield(L, idx, "x");
    if (!lua_isnil(L, -1)) {
        v.x = (float)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, idx, "y");
        v.y = (float)luaL_optnumber(L, -1, 0.0);
        lua_pop(L, 1);

        lua_getfield(L, idx, "z");
        v.z = (float)luaL_optnumber(L, -1, 0.0);
        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 1);
        v.x = (float)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 2);
        v.y = (float)luaL_optnumber(L, -1, 0.0);
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 3);
        v.z = (float)luaL_optnumber(L, -1, 0.0);
        lua_pop(L, 1);
    }

    return v;
}

int l_raycast(lua_State *L) {
    Vector origin = read_lua_vec3(L, 1, "expected table {x, y, z} for origin");
    Vector direction = read_lua_vec3(L, 2, "expected table {x, y, z} for direction");

    World *world = NULL;
    if (luaL_testudata(L, 3, MT_WORLD) != NULL) {
        world = checkLuaWorld(L, 3);
    } else if (lua_islightuserdata(L, 3)) {
        world = (World *)lua_touserdata(L, 3);
    } else {
        lua_getglobal(L, "world");
        if (luaL_testudata(L, -1, MT_WORLD) != NULL) {
            world = checkLuaWorld(L, -1);
        } else if (lua_islightuserdata(L, -1)) {
            world = (World *)lua_touserdata(L, -1);
        }
        lua_pop(L, 1);
    }

    if (!world) {
        return luaL_error(L, "Raycast: missing valid World");
    }

    RaycastResult hit = raycast(origin, direction, world);

    lua_newtable(L);

    lua_pushboolean(L, hit.hit != 0);
    lua_setfield(L, -2, "hit");

    lua_pushnumber(L, (lua_Number)hit.distance);
    lua_setfield(L, -2, "distance");

    pushLuaVector(L, hit.position);
    lua_setfield(L, -2, "position");

    pushLuaVector(L, hit.normal);
    lua_setfield(L, -2, "normal");

    return 1;
}

int l_world_rescale_mesh(lua_State* L) {
    World* w = checkLuaWorld(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    float scale = (float)luaL_checknumber(L, 3);

    if (idx < 0 || idx >= w->worldSize) {
        return luaL_error(L, "mesh index %d out of range (size %d)", idx, w->worldSize);
    }

    rescaleMesh(&w->meshes[idx], scale);
    buildMeshGpuVertices(&w->meshes[idx]);
    return 0;
}

/* ---------------- UI Helpers ---------------- */

static SDL_GPUDevice* resolveGPUDevice(lua_State* L, int idx, SDL_GPUDevice* fallback) {
    if (fallback) return fallback;
    if (idx > 0 && lua_islightuserdata(L, idx)) {
        return (SDL_GPUDevice*)lua_touserdata(L, idx);
    }
    lua_getglobal(L, "gpuDevice");
    if (lua_islightuserdata(L, -1)) {
        SDL_GPUDevice* dev = (SDL_GPUDevice*)lua_touserdata(L, -1);
        lua_pop(L, 1);
        return dev;
    }
    lua_pop(L, 1);
    return NULL;
}

static bool looksLikeFontPath(const char* s) {
    if (!s) return false;
    size_t len = strlen(s);
    if (len < 4) return false;
    const char* ext = s + len - 4;
    return (SDL_strcasecmp(ext, ".ttf") == 0 ||
    SDL_strcasecmp(ext, ".otf") == 0 ||
    SDL_strcasecmp(ext, ".ttc") == 0);
}

static TTF_Font* resolveFont(lua_State* L, int idx) {
    if (lua_islightuserdata(L, idx)) {
        return (TTF_Font*)lua_touserdata(L, idx);
    }
    if (lua_isstring(L, idx) && looksLikeFontPath(lua_tostring(L, idx))) {
        const char* path = lua_tostring(L, idx);
        int size = (int)luaL_optinteger(L, idx + 1, 18);
        return createFont(path, size);
    }
    lua_getglobal(L, "defaultFont");
    if (lua_islightuserdata(L, -1)) {
        TTF_Font* f = (TTF_Font*)lua_touserdata(L, -1);
        lua_pop(L, 1);
        if (f) return f;
    } else {
        lua_pop(L, 1);
    }
    return createFirstAvailableFont(18.0f);
}

static Vector2D readLuaVec2D(lua_State* L, int xIdx, int yIdxIfTwoArgs) {
    if (luaL_testudata(L, xIdx, MT_VECTOR) != NULL) {
        Vector* v = checkLuaVector(L, xIdx);
        return (Vector2D){ .x = (int)v->x, .y = (int)v->y };
    }
    if (lua_istable(L, xIdx)) {
        Vector2D out = { 0, 0 };
        lua_getfield(L, xIdx, "x");
        if (!lua_isnil(L, -1)) {
            out.x = (int)luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, xIdx, "y");
            out.y = (int)luaL_optinteger(L, -1, 0);
            lua_pop(L, 1);
        } else {
            lua_pop(L, 1);
            lua_rawgeti(L, xIdx, 1);
            out.x = (int)luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            lua_rawgeti(L, xIdx, 2);
            out.y = (int)luaL_optinteger(L, -1, 0);
            lua_pop(L, 1);
        }
        return out;
    }
    int x = (int)luaL_checkinteger(L, xIdx);
    int y = (int)luaL_checkinteger(L, yIdxIfTwoArgs);
    return (Vector2D){ .x = x, .y = y };
}

static void applyBoxedLabelMove(UIBoxedLabel* bl, Vector2D newPos, SDL_GPUDevice* device) {
    if (!bl) return;
    bl->position = newPos;
    bl->panel.position = newPos;
    bl->label.position = (Vector2D){
        .x = newPos.x + (int)bl->panel.padding,
        .y = newPos.y + (int)bl->panel.padding
    };
    if (device) {
        updateUIBoxedLabel(device, bl);
    }
}

/* ---------------- TextLabel ---------------- */

LuaTextLabel* pushLuaTextLabel(lua_State* L, Label* ptr) {
    LuaTextLabel* lt = (LuaTextLabel*)lua_newuserdatauv(L, sizeof(LuaTextLabel), 0);
    lt->ptr = ptr;
    lt->label = ptr ? *ptr : (Label){0};
    luaL_getmetatable(L, MT_TEXTLABEL);
    lua_setmetatable(L, -2);
    return lt;
}

LuaTextLabel* pushLuaTextLabelOwned(lua_State* L, Label label) {
    LuaTextLabel* lt = (LuaTextLabel*)lua_newuserdatauv(L, sizeof(LuaTextLabel), 0);
    lt->label = label;
    lt->ptr = &lt->label;
    luaL_getmetatable(L, MT_TEXTLABEL);
    lua_setmetatable(L, -2);
    return lt;
}

Label* checkLuaTextLabel(lua_State* L, int idx) {
    LuaTextLabel* lt = (LuaTextLabel*)luaL_checkudata(L, idx, MT_TEXTLABEL);
    return lt->ptr ? lt->ptr : &lt->label;
}

static Label buildLabelFromLua(lua_State* L, int startArg) {
    bool isFontPtr = lua_islightuserdata(L, startArg);
    bool isFontPath = !isFontPtr && lua_isstring(L, startArg) && looksLikeFontPath(lua_tostring(L, startArg));
    TTF_Font* font = resolveFont(L, startArg);

    int nextArg = isFontPtr ? (startArg + 1) :
    (isFontPath ? (startArg + 2) : startArg);

    const char* text = luaL_optstring(L, nextArg, "");
    int x = (int)luaL_optinteger(L, nextArg + 1, 0);
    int y = (int)luaL_optinteger(L, nextArg + 2, 0);
    return createLabel(font, text, x, y);
}

static int l_create_text_label(lua_State* L) {
    Label lbl = buildLabelFromLua(L, 1);
    pushLuaTextLabelOwned(L, lbl);
    return 1;
}

static int l_label_move(lua_State* L) {
    Label* lbl = checkLuaTextLabel(L, 1);
    lbl->position = readLuaVec2D(L, 2, 3);
    return 0;
}

static int l_label_index(lua_State* L) {
    Label* lbl = checkLuaTextLabel(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "x") == 0)    { lua_pushinteger(L, lbl->position.x); return 1; }
    if (strcmp(key, "y") == 0)    { lua_pushinteger(L, lbl->position.y); return 1; }
    if (strcmp(key, "text") == 0) { lua_pushstring(L, lbl->text ? lbl->text : ""); return 1; }
    if (strcmp(key, "position") == 0) {
        pushLuaVector(L, createVector((float)lbl->position.x, (float)lbl->position.y, 0.0f));
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_label_newindex(lua_State* L) {
    Label* lbl = checkLuaTextLabel(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0) { lbl->position = readLuaVec2D(L, 3, 4); return 0; }
    if (strcmp(key, "x") == 0)        { lbl->position.x = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "y") == 0)        { lbl->position.y = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "text") == 0) {
        const char* txt = luaL_checkstring(L, 3);
        setLabelText(lbl, txt);
        SDL_GPUDevice* dev = resolveGPUDevice(L, 0, NULL);
        if (dev) {
            syncLabelTexture(lbl, dev);
        }
        return 0;
    }

    return luaL_error(L, "unknown or read-only TextLabel field '%s'", key);
}

/* ---------------- Box ---------------- */

LuaBox* pushLuaBox(lua_State* L, UIBox* box) {
    LuaBox* lb = (LuaBox*)lua_newuserdatauv(L, sizeof(LuaBox), 0);
    lb->ptr = box;
    lb->box = box ? *box : (UIBox){0};
    luaL_getmetatable(L, MT_BOX);
    lua_setmetatable(L, -2);
    return lb;
}

LuaBox* pushLuaBoxOwned(lua_State* L, UIBox box) {
    LuaBox* lb = (LuaBox*)lua_newuserdatauv(L, sizeof(LuaBox), 0);
    lb->box = box;
    lb->ptr = &lb->box;
    luaL_getmetatable(L, MT_BOX);
    lua_setmetatable(L, -2);
    return lb;
}

UIBox* checkLuaBox(lua_State* L, int idx) {
    LuaBox* lb = (LuaBox*)luaL_checkudata(L, idx, MT_BOX);
    return lb->ptr ? lb->ptr : &lb->box;
}

static int l_create_box(lua_State* L) {
    int x = (int)luaL_optinteger(L, 1, 0);
    int y = (int)luaL_optinteger(L, 2, 0);
    int w = (int)luaL_optinteger(L, 3, 100);
    int h = (int)luaL_optinteger(L, 4, 100);
    pushLuaBoxOwned(L, createUIBox(x, y, w, h));
    return 1;
}

static int l_box_move(lua_State* L) {
    UIBox* box = checkLuaBox(L, 1);
    box->position = readLuaVec2D(L, 2, 3);
    return 0;
}

static int l_box_index(lua_State* L) {
    UIBox* box = checkLuaBox(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "x") == 0)      { lua_pushinteger(L, box->position.x); return 1; }
    if (strcmp(key, "y") == 0)      { lua_pushinteger(L, box->position.y); return 1; }
    if (strcmp(key, "width") == 0 || strcmp(key, "w") == 0)  { lua_pushinteger(L, box->size.x); return 1; }
    if (strcmp(key, "height") == 0 || strcmp(key, "h") == 0) { lua_pushinteger(L, box->size.y); return 1; }
    if (strcmp(key, "position") == 0) {
        pushLuaVector(L, createVector((float)box->position.x, (float)box->position.y, 0.0f));
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_box_newindex(lua_State* L) {
    UIBox* box = checkLuaBox(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0) { box->position = readLuaVec2D(L, 3, 4); return 0; }
    if (strcmp(key, "x") == 0)        { box->position.x = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "y") == 0)        { box->position.y = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "width") == 0 || strcmp(key, "w") == 0)  { box->size.x = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "height") == 0 || strcmp(key, "h") == 0) { box->size.y = (int)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "borderRadius") == 0) { box->borderRadius = (uint8_t)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(key, "padding") == 0)      { box->padding = (int16_t)luaL_checkinteger(L, 3); return 0; }

    return luaL_error(L, "unknown or read-only Box field '%s'", key);
}

/* ---------------- BoxedLabel ---------------- */

LuaBoxedLabel* pushLuaBoxedLabel(lua_State* L, UIBoxedLabel* boxedLabel) {
    LuaBoxedLabel* lbl = (LuaBoxedLabel*)lua_newuserdatauv(L, sizeof(LuaBoxedLabel), 0);
    lbl->ptr = boxedLabel;
    lbl->boxedLabel = boxedLabel ? *boxedLabel : (UIBoxedLabel){0};
    luaL_getmetatable(L, MT_BOXEDLABEL);
    lua_setmetatable(L, -2);
    return lbl;
}

LuaBoxedLabel* pushLuaBoxedLabelOwned(lua_State* L, UIBoxedLabel boxedLabel) {
    LuaBoxedLabel* lbl = (LuaBoxedLabel*)lua_newuserdatauv(L, sizeof(LuaBoxedLabel), 0);
    lbl->boxedLabel = boxedLabel;
    lbl->ptr = &lbl->boxedLabel;
    luaL_getmetatable(L, MT_BOXEDLABEL);
    lua_setmetatable(L, -2);
    return lbl;
}

UIBoxedLabel* checkLuaBoxedLabel(lua_State* L, int idx) {
    LuaBoxedLabel* lbl = (LuaBoxedLabel*)luaL_checkudata(L, idx, MT_BOXEDLABEL);
    return lbl->ptr ? lbl->ptr : &lbl->boxedLabel;
}

static UIBoxedLabel buildBoxedLabelFromLua(lua_State* L, int startArg, SDL_GPUDevice* dev) {
    SDL_GPUDevice* device = resolveGPUDevice(L, 0, dev);
    int arg = startArg;
    if (lua_islightuserdata(L, arg)) {
        device = (SDL_GPUDevice*)lua_touserdata(L, arg);
        arg++;
    }

    bool isFontPtr = lua_islightuserdata(L, arg);
    bool isFontPath = !isFontPtr && lua_isstring(L, arg) && looksLikeFontPath(lua_tostring(L, arg));
    TTF_Font* font = resolveFont(L, arg);
    arg += isFontPtr ? 1 : (isFontPath ? 2 : 0);

    const char* text = luaL_optstring(L, arg, "");
    int x = (int)luaL_optinteger(L, arg + 1, 0);
    int y = (int)luaL_optinteger(L, arg + 2, 0);
    uint16_t padding = (uint16_t)luaL_optinteger(L, arg + 3, 8);
    uint8_t radius = (uint8_t)luaL_optinteger(L, arg + 4, 4);

    return createUIBoxedLabel(device, font, text, x, y, padding, radius);
}

static int l_create_boxed_label(lua_State* L) {
    UIBoxedLabel bl = buildBoxedLabelFromLua(L, 1, NULL);
    pushLuaBoxedLabelOwned(L, bl);
    return 1;
}

static int l_boxed_label_move(lua_State* L) {
    UIBoxedLabel* bl = checkLuaBoxedLabel(L, 1);
    Vector2D pos = readLuaVec2D(L, 2, 3);
    SDL_GPUDevice* dev = resolveGPUDevice(L, 0, NULL);
    applyBoxedLabelMove(bl, pos, dev);
    return 0;
}

static int l_boxed_label_index(lua_State* L) {
    UIBoxedLabel* bl = checkLuaBoxedLabel(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "x") == 0)    { lua_pushinteger(L, bl->position.x); return 1; }
    if (strcmp(key, "y") == 0)    { lua_pushinteger(L, bl->position.y); return 1; }
    if (strcmp(key, "text") == 0) { lua_pushstring(L, bl->label.text ? bl->label.text : ""); return 1; }
    if (strcmp(key, "position") == 0) {
        pushLuaVector(L, createVector((float)bl->position.x, (float)bl->position.y, 0.0f));
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_boxed_label_newindex(lua_State* L) {
    UIBoxedLabel* bl = checkLuaBoxedLabel(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "position") == 0) {
        SDL_GPUDevice* dev = resolveGPUDevice(L, 0, NULL);
        applyBoxedLabelMove(bl, readLuaVec2D(L, 3, 4), dev);
        return 0;
    }
    if (strcmp(key, "x") == 0) {
        Vector2D pos = bl->position;
        pos.x = (int)luaL_checkinteger(L, 3);
        applyBoxedLabelMove(bl, pos, resolveGPUDevice(L, 0, NULL));
        return 0;
    }
    if (strcmp(key, "y") == 0) {
        Vector2D pos = bl->position;
        pos.y = (int)luaL_checkinteger(L, 3);
        applyBoxedLabelMove(bl, pos, resolveGPUDevice(L, 0, NULL));
        return 0;
    }
    if (strcmp(key, "text") == 0) {
        setLabelText(&bl->label, luaL_checkstring(L, 3));
        SDL_GPUDevice* dev = resolveGPUDevice(L, 0, NULL);
        if (dev) updateUIBoxedLabel(dev, bl);
        return 0;
    }

    return luaL_error(L, "unknown or read-only BoxedLabel field '%s'", key);
}

/* ---------------- UIHandle ---------------- */

LuaUIHandle* pushLuaUIHandle(lua_State* L, UIHandle handle, UIElementKind kind,
                             UIManager* manager, SDL_GPUDevice* device) {
    LuaUIHandle* lh = (LuaUIHandle*)lua_newuserdatauv(L, sizeof(LuaUIHandle), 0);
    lh->handle = handle;
    lh->kind = kind;
    lh->manager = manager;
    lh->device = device;
    luaL_getmetatable(L, MT_UIHANDLE);
    lua_setmetatable(L, -2);
    return lh;
}

LuaUIHandle* checkLuaUIHandle(lua_State* L, int idx) {
    return (LuaUIHandle*)luaL_checkudata(L, idx, MT_UIHANDLE);
}

static int l_ui_handle_move(lua_State* L) {
    LuaUIHandle* lh = checkLuaUIHandle(L, 1);
    if (!lh->manager || !uiHandleIsValid(lh->handle)) {
        return luaL_error(L, "invalid or detached UIHandle");
    }
    Vector2D pos = readLuaVec2D(L, 2, 3);

    switch (lh->kind) {
        case UI_ELEM_LABEL: {
            Label* lbl = getLabel(lh->manager, lh->handle);
            if (!lbl) return luaL_error(L, "expired Label handle");
            lbl->position = pos;
            break;
        }
        case UI_ELEM_BOX: {
            UIBox* box = getBox(lh->manager, lh->handle);
            if (!box) return luaL_error(L, "expired Box handle");
            box->position = pos;
            break;
        }
        case UI_ELEM_BOXED_LABEL: {
            UIBoxedLabel* bl = getBoxedLabel(lh->manager, lh->handle);
            if (!bl) return luaL_error(L, "expired BoxedLabel handle");
            applyBoxedLabelMove(bl, pos, resolveGPUDevice(L, 0, lh->device));
            break;
        }
        default:
            return luaL_error(L, "unknown UI element handle kind");
    }
    return 0;
}

static int l_ui_handle_index(lua_State* L) {
    LuaUIHandle* lh = checkLuaUIHandle(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "valid") == 0) {
        bool ok = lh->manager && uiHandleIsValid(lh->handle);
        if (ok) {
            if (lh->kind == UI_ELEM_LABEL) ok = getLabel(lh->manager, lh->handle) != NULL;
            else if (lh->kind == UI_ELEM_BOX) ok = getBox(lh->manager, lh->handle) != NULL;
            else if (lh->kind == UI_ELEM_BOXED_LABEL) ok = getBoxedLabel(lh->manager, lh->handle) != NULL;
        }
        lua_pushboolean(L, ok);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

/* ---------------- UIManager ---------------- */

LuaUIManager* pushLuaUIManager(lua_State* L, UIManager* manager, SDL_GPUDevice* device) {
    LuaUIManager* lum = (LuaUIManager*)lua_newuserdatauv(L, sizeof(LuaUIManager), 0);
    lum->ptr = manager;
    lum->device = device;
    luaL_getmetatable(L, MT_UIMANAGER);
    lua_setmetatable(L, -2);
    return lum;
}

UIManager* checkLuaUIManager(lua_State* L, int idx) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, idx, MT_UIMANAGER);
    if (!lum->ptr) {
        luaL_error(L, "UIManager reference is NULL");
    }
    return lum->ptr;
}

static int l_create_uimanager(lua_State* L) {
    UIManager* mgr = (UIManager*)malloc(sizeof(UIManager));
    if (!mgr) {
        return luaL_error(L, "failed to allocate UIManager");
    }
    *mgr = createUIManager();
    SDL_GPUDevice* dev = resolveGPUDevice(L, 1, NULL);
    pushLuaUIManager(L, mgr, dev);
    return 1;
}

static int l_uimanager_create_label(lua_State* L) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, 1, MT_UIMANAGER);
    if (!lum->ptr) return luaL_error(L, "UIManager reference is NULL");

    Label lbl = buildLabelFromLua(L, 2);
    UIHandle h = addLabel(lum->ptr, lbl);

    SDL_GPUDevice* dev = resolveGPUDevice(L, 0, lum->device);
    Label* stored = getLabel(lum->ptr, h);
    if (stored && dev) {
        syncLabelTexture(stored, dev);
    }

    pushLuaUIHandle(L, h, UI_ELEM_LABEL, lum->ptr, dev);
    return 1;
}

static int l_uimanager_create_box(lua_State* L) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, 1, MT_UIMANAGER);
    if (!lum->ptr) return luaL_error(L, "UIManager reference is NULL");
    int x = (int)luaL_optinteger(L, 2, 0);
    int y = (int)luaL_optinteger(L, 3, 0);
    int w = (int)luaL_optinteger(L, 4, 100);
    int h = (int)luaL_optinteger(L, 5, 100);
    UIHandle handle = addBox(lum->ptr, createUIBox(x, y, w, h));
    pushLuaUIHandle(L, handle, UI_ELEM_BOX, lum->ptr, lum->device);
    return 1;
}

static int l_uimanager_create_boxed_label(lua_State* L) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, 1, MT_UIMANAGER);
    if (!lum->ptr) return luaL_error(L, "UIManager reference is NULL");
    UIBoxedLabel bl = buildBoxedLabelFromLua(L, 2, lum->device);
    UIHandle handle = addBoxedLabel(lum->ptr, bl);
    pushLuaUIHandle(L, handle, UI_ELEM_BOXED_LABEL, lum->ptr, lum->device);
    return 1;
}

static int l_uimanager_move(lua_State* L) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, 1, MT_UIMANAGER);
    if (!lum->ptr) return luaL_error(L, "UIManager reference is NULL");
    LuaUIHandle* lh = checkLuaUIHandle(L, 2);
    Vector2D pos = readLuaVec2D(L, 3, 4);

    switch (lh->kind) {
        case UI_ELEM_LABEL: {
            Label* lbl = getLabel(lum->ptr, lh->handle);
            if (!lbl) return luaL_error(L, "expired Label handle");
            lbl->position = pos;
            break;
        }
        case UI_ELEM_BOX: {
            UIBox* box = getBox(lum->ptr, lh->handle);
            if (!box) return luaL_error(L, "expired Box handle");
            box->position = pos;
            break;
        }
        case UI_ELEM_BOXED_LABEL: {
            UIBoxedLabel* bl = getBoxedLabel(lum->ptr, lh->handle);
            if (!bl) return luaL_error(L, "expired BoxedLabel handle");
            applyBoxedLabelMove(bl, pos, resolveGPUDevice(L, 0, lum->device ? lum->device : lh->device));
            break;
        }
        default:
            return luaL_error(L, "unknown UI element handle kind");
    }
    return 0;
}

static int l_uimanager_remove(lua_State* L) {
    LuaUIManager* lum = (LuaUIManager*)luaL_checkudata(L, 1, MT_UIMANAGER);
    if (!lum->ptr) return luaL_error(L, "UIManager reference is NULL");
    LuaUIHandle* lh = checkLuaUIHandle(L, 2);
    SDL_GPUDevice* dev = resolveGPUDevice(L, 3, lum->device ? lum->device : lh->device);

    bool removed = false;
    if (lh->kind == UI_ELEM_LABEL) removed = removeLabel(lum->ptr, dev, lh->handle);
    else if (lh->kind == UI_ELEM_BOX) removed = removeBox(lum->ptr, dev, lh->handle);
    else if (lh->kind == UI_ELEM_BOXED_LABEL) removed = removeBoxedLabel(lum->ptr, dev, lh->handle);

    lh->handle = uiInvalidHandle();
    lua_pushboolean(L, removed);
    return 1;
}

static int l_uimanager_index(lua_State* L) {
    UIManager* mgr = checkLuaUIManager(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "labelCount") == 0)      { lua_pushinteger(L, mgr->labelSize); return 1; }
    if (strcmp(key, "boxCount") == 0)        { lua_pushinteger(L, mgr->boxesSize); return 1; }
    if (strcmp(key, "boxedLabelCount") == 0) { lua_pushinteger(L, mgr->boxedLabelSize); return 1; }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

/* ---------------- Relation ---------------- */

LuaRelation* pushLuaRelation(lua_State* L, Relation* rel, bool owned) {
    LuaRelation* lr = (LuaRelation*)lua_newuserdatauv(L, sizeof(LuaRelation), 0);
    lr->ptr = rel;
    lr->owned = owned;
    luaL_getmetatable(L, MT_RELATION);
    lua_setmetatable(L, -2);
    return lr;
}

Relation* checkLuaRelation(lua_State* L, int idx) {
    LuaRelation* lr = (LuaRelation*)luaL_checkudata(L, idx, MT_RELATION);
    if (!lr->ptr) {
        luaL_error(L, "Relation reference is NULL");
    }
    return lr->ptr;
}

static int l_create_relation(lua_State* L) {
    int type = (int)luaL_optinteger(L, 1, Model);
    Relation* r = createRelationHeap((GameEngineType)type, NULL);
    if (!r) return luaL_error(L, "failed to allocate Relation");
    pushLuaRelation(L, r, true);
    return 1;
}

static int l_relation_add_child(lua_State* L) {
    Relation* parent = checkLuaRelation(L, 1);
    Relation* child = checkLuaRelation(L, 2);
    if (!addChildRelation(parent, child)) {
        return luaL_error(L, "failed to add child relation");
    }
    lua_pushboolean(L, true);
    return 1;
}

static int l_relation_remove_child(lua_State* L) {
    Relation* parent = checkLuaRelation(L, 1);
    Relation* child = checkLuaRelation(L, 2);
    lua_pushboolean(L, removeChildRelation(parent, child));
    return 1;
}

static int l_relation_set_parent(lua_State* L) {
    Relation* child = checkLuaRelation(L, 1);
    Relation* newParent = lua_isnil(L, 2) ? NULL : checkLuaRelation(L, 2);
    if (!setRelationParent(child, newParent)) {
        return luaL_error(L, "failed to set parent relation");
    }
    return 0;
}

static int l_relation_detach(lua_State* L) {
    Relation* child = checkLuaRelation(L, 1);
    abandonParent(child);
    return 0;
}

static int l_relation_get_child(lua_State* L) {
    Relation* r = checkLuaRelation(L, 1);
    int idx = (int)luaL_checkinteger(L, 2); // 1-based Lua index
    if (idx < 1 || idx > r->childCount || !r->children[idx - 1]) {
        lua_pushnil(L);
        return 1;
    }
    pushLuaRelation(L, r->children[idx - 1], false);
    return 1;
}

static int l_relation_get_children(lua_State* L) {
    Relation* r = checkLuaRelation(L, 1);
    lua_createtable(L, r->childCount, 0);
    uint16_t out = 0;
    for (uint16_t i = 0; i < r->childCount; i++) {
        if (!r->children[i]) continue;
        pushLuaRelation(L, r->children[i], false);
        lua_rawseti(L, -2, ++out);
    }
    return 1;
}

static int l_relation_index(lua_State* L) {
    Relation* r = checkLuaRelation(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "parent") == 0) {
        if (!r->parent) { lua_pushnil(L); return 1; }
        pushLuaRelation(L, r->parent, false);
        return 1;
    }
    if (strcmp(key, "childCount") == 0) {
        lua_pushinteger(L, r->childCount);
        return 1;
    }
    if (strcmp(key, "uuid") == 0) {
        lua_pushstring(L, r->uuid ? r->uuid : "");
        return 1;
    }
    if (strcmp(key, "type") == 0 || strcmp(key, "selfTyping") == 0) {
        lua_pushinteger(L, r->selfTyping);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_getfield(L, -1, key);
    return 1;
}

static int l_relation_newindex(lua_State* L) {
    Relation* r = checkLuaRelation(L, 1);
    const char* key = luaL_checkstring(L, 2);

    if (strcmp(key, "parent") == 0) {
        Relation* newParent = lua_isnil(L, 3) ? NULL : checkLuaRelation(L, 3);
        if (!setRelationParent(r, newParent)) {
            return luaL_error(L, "failed to set parent relation");
        }
        return 0;
    }
    if (strcmp(key, "type") == 0 || strcmp(key, "selfTyping") == 0) {
        r->selfTyping = (GameEngineType)luaL_checkinteger(L, 3);
        return 0;
    }

    return luaL_error(L, "unknown or read-only Relation field '%s'", key);
}

static int l_relation_gc(lua_State* L) {
    LuaRelation* lr = (LuaRelation*)luaL_checkudata(L, 1, MT_RELATION);
    if (lr->owned && lr->ptr) {
        killChildren(lr->ptr);
        free(lr->ptr->uuid);
        free(lr->ptr);
        lr->ptr = NULL;
    }
    return 0;
}





void registerLuaTypes(lua_State* L) {
    // Vector metatable
    luaL_newmetatable(L, MT_VECTOR);
    lua_pushcfunction(L, l_vec_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_vec_newindex); lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_vec_add);      lua_setfield(L, -2, "__add");
    lua_pushcfunction(L, l_vec_sub);      lua_setfield(L, -2, "__sub");
    lua_pushcfunction(L, l_vec_mul);      lua_setfield(L, -2, "__mul");
    lua_pushcfunction(L, l_vec_tostring); lua_setfield(L, -2, "__tostring");
    lua_pop(L, 1);

    // Global Vector constructor
    lua_pushcfunction(L, l_vec_new);
    lua_setglobal(L, "Vector");

    // Global engine functions
    lua_pushcfunction(L, l_load_mesh);
    lua_setglobal(L, "LoadMesh");
    lua_pushcfunction(L, l_raycast);
    lua_setglobal(L, "Raycast");

    // Body metatable
    luaL_newmetatable(L, MT_BODY);
    lua_pushcfunction(L, l_body_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_body_newindex); lua_setfield(L, -2, "__newindex");
    lua_pop(L, 1);

    // World metatable
    luaL_newmetatable(L, MT_WORLD);
    lua_pushcfunction(L, l_world_index);        lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_world_newindex);     lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_world_get_mesh_pos); lua_setfield(L, -2, "getMeshPosition");
    lua_pushcfunction(L, l_world_set_mesh_pos); lua_setfield(L, -2, "setMeshPosition");
    lua_pushcfunction(L, l_world_get_mesh_rot); lua_setfield(L, -2, "getMeshRotation");
    lua_pushcfunction(L, l_world_set_mesh_rot); lua_setfield(L, -2, "setMeshRotation");
    lua_pushcfunction(L, l_world_get_mesh_collision); lua_setfield(L, -2, "getMeshCollision");
    lua_pushcfunction(L, l_world_set_mesh_collision); lua_setfield(L, -2, "setMeshCollision");
    lua_pushcfunction(L, l_world_set_mesh_texture); lua_setfield(L, -2, "setMeshTexture");
    lua_pushcfunction(L, l_world_set_mesh_alpha); lua_setfield(L, -2, "setMeshAlpha");
    lua_pushcfunction(L, l_world_get_mesh_alpha); lua_setfield(L, -2, "getMeshAlpha");
    lua_pushcfunction(L, l_world_rescale_mesh); lua_setfield(L, -2, "rescaleMesh");
    lua_pop(L, 1);

    // Camera metatable
    luaL_newmetatable(L, MT_CAMERA);
    lua_pushcfunction(L, l_camera_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_camera_newindex); lua_setfield(L, -2, "__newindex");
    lua_pop(L, 1);

    luaL_newmetatable(L, MT_ASSET_MANAGER);
    lua_pop(L, 1);
    // Global UI constructors
    lua_pushcfunction(L, l_create_text_label);  lua_setglobal(L, "CreateLabel");
    lua_pushcfunction(L, l_create_text_label);  lua_setglobal(L, "TextLabel");
    lua_pushcfunction(L, l_create_box);         lua_setglobal(L, "CreateBox");
    lua_pushcfunction(L, l_create_box);         lua_setglobal(L, "Box");
    lua_pushcfunction(L, l_create_boxed_label); lua_setglobal(L, "CreateBoxedLabel");
    lua_pushcfunction(L, l_create_boxed_label); lua_setglobal(L, "BoxedLabel");
    lua_pushcfunction(L, l_create_uimanager);   lua_setglobal(L, "CreateUIManager");
    lua_pushcfunction(L, l_create_uimanager);   lua_setglobal(L, "UIManager");

    // TextLabel metatable
    luaL_newmetatable(L, MT_TEXTLABEL);
    lua_pushcfunction(L, l_label_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_label_newindex); lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_label_move);     lua_setfield(L, -2, "move");
    lua_pop(L, 1);

    // Box metatable
    luaL_newmetatable(L, MT_BOX);
    lua_pushcfunction(L, l_box_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_box_newindex); lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_box_move);     lua_setfield(L, -2, "move");
    lua_pop(L, 1);

    // BoxedLabel metatable
    luaL_newmetatable(L, MT_BOXEDLABEL);
    lua_pushcfunction(L, l_boxed_label_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_boxed_label_newindex); lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_boxed_label_move);     lua_setfield(L, -2, "move");
    lua_pop(L, 1);

    // UIHandle metatable
    luaL_newmetatable(L, MT_UIHANDLE);
    lua_pushcfunction(L, l_ui_handle_index); lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_ui_handle_move);  lua_setfield(L, -2, "move");
    lua_pop(L, 1);

    // UIManager metatable
    luaL_newmetatable(L, MT_UIMANAGER);
    lua_pushcfunction(L, l_uimanager_index);            lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_uimanager_create_label);     lua_setfield(L, -2, "createLabel");
    lua_pushcfunction(L, l_uimanager_create_box);       lua_setfield(L, -2, "createBox");
    lua_pushcfunction(L, l_uimanager_create_boxed_label); lua_setfield(L, -2, "createBoxedLabel");
    lua_pushcfunction(L, l_uimanager_move);             lua_setfield(L, -2, "move");
    lua_pushcfunction(L, l_uimanager_remove);           lua_setfield(L, -2, "remove");
    lua_pop(L, 1);
    lua_pushcfunction(L, l_create_relation);
    lua_setglobal(L, "Relation");

    luaL_newmetatable(L, MT_RELATION);
    lua_pushcfunction(L, l_relation_index);        lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_relation_newindex);     lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, l_relation_gc);           lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, l_relation_add_child);    lua_setfield(L, -2, "addChild");
    lua_pushcfunction(L, l_relation_remove_child); lua_setfield(L, -2, "removeChild");
    lua_pushcfunction(L, l_relation_set_parent);   lua_setfield(L, -2, "setParent");
    lua_pushcfunction(L, l_relation_detach);       lua_setfield(L, -2, "detach");
    lua_pushcfunction(L, l_relation_get_child);    lua_setfield(L, -2, "getChild");
    lua_pushcfunction(L, l_relation_get_children); lua_setfield(L, -2, "getChildren");
    lua_pop(L, 1);

}