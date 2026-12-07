#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include "world.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

World createWorld() {
    World world;
    world.meshes = (Mesh*)malloc(sizeof(Mesh));
    world.worldSize = 0;
    world.character = NULL;
    return world;
}

int addMeshToWorld(World* world, Mesh* mesh) {

    Mesh* temp = (Mesh*)realloc(world->meshes, sizeof(Mesh) * (world->worldSize + 1));

    if (temp == NULL) {
        printf("Bad realloc\n");
        return -1;
    }

    world->meshes = temp;
    world->meshes[world->worldSize] = *mesh;

    

    return world->worldSize++;
}

void removeMeshFromWorld(World* world, int index) {
    // freeing needs a seperate call
    Mesh holdMesh = world->meshes[world->worldSize - 1];

    {
        Mesh* temp = (Mesh*)realloc(world->meshes, sizeof(Mesh) * (world->worldSize - 1));
        
        if (temp == NULL) {
            printf("Bad realloc\n");
            return;
        }
    
        world->meshes = temp;
    }
}

void destroyWorld(lua_State* L, World* world) {
    for (int i = 0; i < world->worldSize; i++) {
        destroyMesh(&world->meshes[i]);
    }
    if (world->worldSize > 0) {
        free(world->meshes);
    }
    lua_pushnil(L);
    lua_setglobal(L, "world");
}
