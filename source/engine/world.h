#ifndef WORLD_H
#define WORLD_H

#include "mesh.h"
#include "instances.h"
#include <stdint.h>

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

typedef struct {
    Mesh* meshes;
    int worldSize;
    uint32_t* drawOrder;
    Body* character;
} World;

World createWorld();
int addMeshToWorld(World* world, Mesh* mesh);
void removeMeshFromWorld(World* world, int index);
void destroyWorld(lua_State* L, World* world);

#endif