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
 * @brief Computes the normal of a face
 * 
 * @param f 
 * @return Vector 
 */
Vector computeFaceNormal(Face f);

int facesCollided(Face a, Face b);

#endif