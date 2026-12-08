#ifndef INSTANCES_H
#define INSTANCES_H

#include "vector.h"
#include "mesh.h"

typedef struct PhysicsObject PhysicsObject;

typedef struct {
    Vector position;
    Vector rotation;
    Vector movementDirection;
    Vector rotationDirection;
    Vector velocity;
    float speed;
    float hipHeight;
    float eyeHeight;
    uint8_t touchingGround;
    Mesh* model;
    PhysicsObject* physics; // or embed/link as needed
} Body;

typedef struct {
    Vector position;
    Vector rotation;
} Camera;

#endif