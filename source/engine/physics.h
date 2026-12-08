#ifndef PHYSICS_H
#define PHYSICS_H

#include <stdlib.h>
#include <stdbool.h>
#include "mesh.h"
#include "vector.h"
#include "world.h"

#define CLASSIC_GRAVITY 20.81f

enum PhysicsType {
    Classic, // Just a regular object
    Gravity, // Gravity field. Don't need a mesh for this.
    Repulse, // Backward gravity. Or just use gravity with a negative number IDC.
    Treadmill, // Just calculates force on other objects. No force applied to self.
};

typedef struct PhysicsObject {
    Mesh mesh;              // Local mirror used for collision & transform state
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

Vector transformPointLocalToWorld(Vector p, const Mesh* mesh);

bool facesCollideBetweenSteps(
    const Mesh* meshA, Face faceA, Vector deltaA,
    const Mesh* meshB, Face faceB, Vector deltaB
);

bool modelsCollideBetweenSteps(
    const Mesh* meshA, Vector deltaA,
    const Mesh* meshB, Vector deltaB
);

#endif