#ifndef INSTANCES_H
#define INSTANCES_H

#include "vector.h"
#include "mesh.h"
#include "stdint.h"
#include "stdbool.h"

enum GameEngineType {
    WorldObj, // if self is world, no parent
    Model,
    PhysModel,
    MoveBody,
};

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

struct Relation;
typedef struct Relation Relation;

struct Relation {
    Relation* parent;
    Relation** children;
    uint16_t childCount;
    uint16_t childCapacity;
    void* object;
    enum GameEngineType selfTyping;
    char* uuid;
};

char* genUUID(void);
Relation createRelation(void);
Relation* createRelationHeap(enum GameEngineType type, void* object);
bool ensureChildCapacity(Relation* parent, uint16_t minCapacity);
bool resizeChildren(Relation* parent, int by);
bool addChildRelation(Relation* parent, Relation* child);
bool removeChildRelation(Relation* parent, Relation* child);
bool setRelationParent(Relation* child, Relation* newParent);
void killChildren(Relation* parent);
void abandonParent(Relation* child);

#endif