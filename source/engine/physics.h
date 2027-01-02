#ifndef PHYSICS_H
#define PHYSICS_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include "mesh.h"
#include "vector.h"
#include "world.h"
#include "mesh_extended.h"
#include "asset_manager.h"

#define CLASSIC_GRAVITY 20.81f

enum PhysicsType {
    Classic
};

typedef struct PhysicsObject {
    Mesh mesh;              // Local mirror used for rendering / sync
    Mesh collisionMesh;     // Lightweight low-poly collision proxy
    bool hasCollisionHull;
    MeshHandle meshHandle;  // Handle to the corresponding Mesh in World
    bool hasMesh;
    Vector netForce;
    Vector position;
    Vector velocity;
    Vector rotation;
    Vector rotationalVelocity;
    float mass;
    enum PhysicsType type;
} PhysicsObject;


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

PhysicsObject createPhysicsObject(World* world, MeshHandle meshHandle, enum PhysicsType type, float mass);
int addPhysicsObjectToWorld(World* world, PhysicsObject* obj);
void calculatePhysics(World* world, double dt);
void cleanupPhysicsScratch(void);
MeshHandle spawnPhysicsCube(World* world, SDL_GPUDevice* device, AssetManager* assetManager, Vector spawnPos, float mass);
void destroyPhysicsObject(World* world, SDL_GPUDevice* device, PhysicsObject* object, bool destroyRenderModel);
#endif
