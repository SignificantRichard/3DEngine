#ifndef WORLD_H
#define WORLD_H

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "vector.h"
#include "instances.h"
#include "mesh.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

typedef struct {
    Mesh* mesh;
    uint32_t tIndex;     // Current index in world->meshes
    uint32_t generation; // Incremented when slot is reused
    bool alive;
} MeshPointer;

typedef struct {
    uint32_t slotIndex;
    uint32_t generation;
} MeshHandle;

typedef struct PhysicsObject PhysicsObject;

typedef struct {
    Mesh* meshes; // This gets shifted a lot. Pointers will go stale fast.
    uint32_t worldSize;
    MeshPointer* meshPointers;
    uint32_t pointerSize;
    PhysicsObject* physicsObjects;
    uint32_t physicsObjectCount;
    Body* character;
    Vector sunDirection;
    Relation relationships; // parent child.
} World;

World createWorld(void);
int addMeshToWorld(World* world, Mesh* mesh);
MeshHandle addMeshHandleToWorld(World* world, Mesh* mesh);
Mesh* getMeshFromWorld(World* world, MeshHandle handle);
void removeMeshFromWorld(World* world, uint32_t index); // shouldn't use this
void removeMeshHandleFromWorld(World* world, MeshHandle handle); // this calls ^
void destroyWorld(lua_State* L, SDL_GPUDevice* device, World* world);

#endif