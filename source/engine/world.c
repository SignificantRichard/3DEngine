#include "world.h"

static void syncMeshPointers(World* world) {
    for (uint32_t i = 0; i < world->pointerSize; i++) {
        if (world->meshPointers[i].alive) {
            uint32_t idx = world->meshPointers[i].tIndex;
            world->meshPointers[i].mesh = &world->meshes[idx];
        } else {
            world->meshPointers[i].mesh = NULL;
        }
    }
}

static uint32_t findSlotForDenseIndex(const World* world, uint32_t denseIndex) {
    for (uint32_t i = 0; i < world->pointerSize; i++) {
        if (world->meshPointers[i].alive && world->meshPointers[i].tIndex == denseIndex) {
            return i;
        }
    }
    return UINT32_MAX;
}

World createWorld(void) {
    World world = {0};
    // add the world as the root object
    Relation r = createRelation();
    r.selfTyping = WorldObj;
    world.relationships = r;
    return world;
}

static int32_t findFreeMeshPointerSlot(const World* world) {
    for (uint32_t i = 0; i < world->pointerSize; i++) {
        if (!world->meshPointers[i].alive) {
            return (int32_t)i;
        }
    }
    return -1;
}

MeshHandle addMeshHandleToWorld(World* world, Mesh* mesh) {
    MeshHandle invalid = { UINT32_MAX, 0 };
    if (!world || !mesh) {
        return invalid;
    }

    uint32_t newDenseIndex = world->worldSize;
    Mesh* tempMeshes = (Mesh*)realloc(world->meshes, sizeof(Mesh) * (newDenseIndex + 1));
    if (tempMeshes == NULL) {
        printf("Bad realloc on meshes\n");
        return invalid;
    }
    world->meshes = tempMeshes;
    world->meshes[newDenseIndex] = *mesh;
    world->worldSize = newDenseIndex + 1;

    int32_t freeSlot = findFreeMeshPointerSlot(world);
    uint32_t slotIndex;

    if (freeSlot >= 0) {
        slotIndex = (uint32_t)freeSlot;
        world->meshPointers[slotIndex].alive = true;
        world->meshPointers[slotIndex].tIndex = newDenseIndex;
        world->meshPointers[slotIndex].generation++;
    } else {
        uint32_t newPointerSize = world->pointerSize + 1;
        MeshPointer* tempPtrs = (MeshPointer*)realloc(
            world->meshPointers,
            sizeof(MeshPointer) * newPointerSize
        );
        if (tempPtrs == NULL) {
            puts("Bad realloc on meshPointers");
            // Roll back dense array growth on failure
            world->worldSize = newDenseIndex;
            return invalid;
        }
        world->meshPointers = tempPtrs;
        slotIndex = world->pointerSize;
        world->pointerSize = newPointerSize;

        world->meshPointers[slotIndex].alive = true;
        world->meshPointers[slotIndex].tIndex = newDenseIndex;
        world->meshPointers[slotIndex].generation = 0;
    }

    // Reallocation of world->meshes may have moved the buffer base address
    syncMeshPointers(world);

    MeshHandle handle;
    handle.slotIndex = slotIndex;
    handle.generation = world->meshPointers[slotIndex].generation;
    return handle;
}

int addMeshToWorld(World* world, Mesh* mesh) {
    MeshHandle h = addMeshHandleToWorld(world, mesh);
    if (h.slotIndex == UINT32_MAX) {
        return -1;
    }
    return (int)h.slotIndex;
}

Mesh* getMeshFromWorld(World* world, MeshHandle handle) {
    if (!world || handle.slotIndex >= world->pointerSize) {
        return NULL;
    }
    MeshPointer* slot = &world->meshPointers[handle.slotIndex];
    if (!slot->alive || slot->generation != handle.generation || slot->tIndex >= world->worldSize) {
        return NULL;
    }
    return &world->meshes[slot->tIndex];
}

void removeMeshFromWorld(World* world, uint32_t index) {
    if (!world || index >= world->pointerSize) {
        return;
    }

    MeshPointer* slot = &world->meshPointers[index];
    if (!slot->alive) {
        return; // Already removed
    }

    uint32_t removedDenseIdx = slot->tIndex;
    uint32_t lastDenseIdx = world->worldSize - 1;

    slot->alive = false;
    slot->mesh = NULL;

    if (removedDenseIdx != lastDenseIdx) {
        // Move the last active mesh into the vacated dense slot
        world->meshes[removedDenseIdx] = world->meshes[lastDenseIdx];

        // Find the slot that owned lastDenseIdx and update its tIndex
        uint32_t movedSlotIdx = findSlotForDenseIndex(world, lastDenseIdx);
        if (movedSlotIdx != UINT32_MAX) {
            world->meshPointers[movedSlotIdx].tIndex = removedDenseIdx;
        }
    }

    world->worldSize--;

    if (world->worldSize == 0) {
        free(world->meshes);
        world->meshes = NULL;
    } else {
        Mesh* shrunk = (Mesh*)realloc(world->meshes, sizeof(Mesh) * world->worldSize);
        if (shrunk != NULL) {
            world->meshes = shrunk;
        }
    }

    syncMeshPointers(world);
}

void removeMeshHandleFromWorld(World* world, MeshHandle handle) {
    if (!world || handle.slotIndex >= world->pointerSize) {
        return;
    }
    MeshPointer* slot = &world->meshPointers[handle.slotIndex];
    if (!slot->alive || slot->generation != handle.generation) {
        return; // Stale handle
    }
    removeMeshFromWorld(world, handle.slotIndex);
}

void destroyPhysicsObject(World* world, SDL_GPUDevice* device, PhysicsObject* object, bool destroyRenderModel);

void destroyWorld(lua_State* L, SDL_GPUDevice* device, World* world) {
    if (!world) {
        return;
    }
    for (uint32_t i = 0; i < world->worldSize; i++) {
        destroyMesh(device, &world->meshes[i]);
    }

    for (uint32_t i = 0; i < world->physicsObjectCount; i++) {
        destroyPhysicsObject(world, device, &world->physicsObjects[i], false);
    }
    
    free(world->physicsObjects);
    world->physicsObjects = NULL;
    world->physicsObjectCount = 0;

    free(world->meshes);
    world->meshes = NULL;
    world->worldSize = 0;

    free(world->meshPointers);
    world->meshPointers = NULL;
    world->pointerSize = 0;

    world->character = NULL;

    killChildren(&world->relationships);
    free(world->relationships.uuid);
    world->relationships.uuid = NULL;

    if (L) {
        lua_pushnil(L);
        lua_setglobal(L, "world");
    }
}

int addPhysicsObjectToWorld(World* world, PhysicsObject* obj) {
    if (!world || !obj) {
        return -1;
    }

    uint32_t newCount = world->physicsObjectCount + 1;
    PhysicsObject* temp = (PhysicsObject*)realloc(
        world->physicsObjects,
        sizeof(PhysicsObject) * newCount
    );
    if (!temp) {
        printf("Bad realloc on physicsObjects\n");
        return -1;
    }

    world->physicsObjects = temp;
    world->physicsObjects[world->physicsObjectCount] = *obj;
    world->physicsObjects[world->physicsObjectCount].type = Classic;
    syncPhysicsMeshWithWorld(world, &world->physicsObjects[world->physicsObjectCount]);
    world->physicsObjectCount = newCount;
    return (int)(newCount - 1);
}