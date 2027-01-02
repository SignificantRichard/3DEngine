#ifndef PHYSICS_H
#define PHYSICS_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include "mesh.h"
#include "vector.h"
#include "mesh_extended.h"
#include "asset_manager.h"
#include "world_prim.h"

#define CLASSIC_GRAVITY 20.81f

typedef struct {
    PhysicsObject bodyPhys;
    int worldPhysIndex;
} PlayerPhysicsRig;

Vector transformPointLocalToWorld(Vector p, const Mesh* mesh);

bool facesCollideBetweenSteps(
    const Mesh* meshA, Face faceA, Vector deltaA,
    const Mesh* meshB, Face faceB, Vector deltaB
);

bool modelsCollideBetweenSteps(
    const Mesh* meshA, Vector deltaA,
    const Mesh* meshB, Vector deltaB
);

PhysicsObject createPhysicsObject(World* world, SDL_GPUDevice* device, MeshHandle meshHandle, enum PhysicsType type, float mass);
int addPhysicsObjectToWorld(World* world, PhysicsObject* obj);
void calculatePhysics(World* world, double dt);
void cleanupPhysicsScratch(void);
MeshHandle spawnPhysicsCube(World* world, SDL_GPUDevice* device, AssetManager* assetManager, Vector spawnPos, float mass);
void destroyPhysicsObject(World* world, SDL_GPUDevice* device, PhysicsObject* object, bool destroyRenderModel);
void syncPhysicsMeshWithWorld(World* world, PhysicsObject* obj);

#endif
