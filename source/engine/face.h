#ifndef FACE_H
#define FACE_H

#include <math.h>
#include <stdbool.h>
#include "vector.h"

typedef struct {
    float u;
    float v;
} UV;

typedef struct {
    Vector* a;
    Vector* b;
    Vector* c;
    bool hasUVs;
} Face;

Face createFace(Vector* a, Vector* b, Vector* c);

/**
 * @brief Computes the normal of a face
 * 
 * @param f 
 * @return Vector 
 */
Vector computeFaceNormal(Face f);

int facesCollided(Face a, Face b);
int facesCollidedSwept(Face a, Vector deltaA, Face b, Vector deltaB);
float triMaxEdgeLength(Vector p0, Vector p1, Vector p2);

#endif