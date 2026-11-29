#include "lua_bindings.h"
#include <string.h>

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
    lua_pop(L, 1);
}