#ifndef WORLD_PRIM_H
#define WORLD_PRIM_H

#include <stdint.h>
#include <stdbool.h>
#include "instances.h"
#include "vector.h"

enum PhysicsType {
    Classic
};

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

#endif