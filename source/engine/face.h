#ifndef FACE_H
#define FACE_H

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
 * @brief Computes the unit normal of a face.
 */
Vector computeFaceNormal(Face f);

/**
 * @brief Fast broadphase check using bounding-sphere squared distance.
 * Returns 1 if faces may collide, 0 if definitely apart.
 */
int facesMayCollide(Face a, Face b);

/**
 * @brief Narrowphase static triangle-triangle collision check (SAT).
 */
int facesCollided(Face a, Face b);

/**
 * @brief Swept triangle-triangle collision check over frame displacement deltas.
 */
int facesCollidedSwept(Face a, Vector deltaA, Face b, Vector deltaB);

/**
 * @brief Returns the longest edge length among three points.
 */
float triMaxEdgeLength(Vector p0, Vector p1, Vector p2);

#endif