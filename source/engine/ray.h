#ifndef RAY_H
#define RAY_H

#include <float.h>
#include <math.h>
#include "vector.h"
#include "mesh.h"
#include "world.h"
#include "face.h"

typedef struct {
    Vector position;
    Vector normal;
    double distance;
    int hit;
} RaycastResult;

RaycastResult raycast(Vector origin, Vector direction, World* world);

#endif