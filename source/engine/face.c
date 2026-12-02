#include <math.h>
#include "vector.h"
#include "face.h"

Face createFace(Vector* a, Vector* b, Vector* c) {
    Face f = { .a = a, .b = b, .c = c };
    return f;
}

// typedef struct {
//     Vector* a;
//     Vector* b;
//     Vector* c;
//     bool hasUVs;
// } Face;
// typedef struct {
//     Vector* a;
//     Vector* b;
//     Vector* c;
//     bool hasUVs;
// } Face;

static void projectFaceOntoAxis(Face f, Vector axis, float *outMin, float *outMax) {
    float p0 = dot(*f.a, axis);
    float p1 = dot(*f.b, axis);
    float p2 = dot(*f.c, axis);

    float minVal = p0;
    float maxVal = p0;

    if (p1 < minVal) minVal = p1;
    if (p1 > maxVal) maxVal = p1;
    if (p2 < minVal) minVal = p2;
    if (p2 > maxVal) maxVal = p2;

    *outMin = minVal;
    *outMax = maxVal;
}

static int overlapsOnAxis(Face a, Face b, Vector axis) {
    if (dot(axis, axis) <= 1e-8f) {
        return 1;
    }

    float minA, maxA, minB, maxB;
    projectFaceOntoAxis(a, axis, &minA, &maxA);
    projectFaceOntoAxis(b, axis, &minB, &maxB);

    return (maxA >= minB) && (maxB >= minA);
}

static float maxEdgeLength(Face f) {
    float ab = vectorMag(*f.a, *f.b);
    float bc = vectorMag(*f.b, *f.c);
    float ca = vectorMag(*f.c, *f.a);

    float maxLen = ab;
    if (bc > maxLen) maxLen = bc;
    if (ca > maxLen) maxLen = ca;
    return maxLen;
}

int facesCollided(Face a, Face b) {
    if (!a.a || !a.b || !a.c || !b.a || !b.b || !b.c) {
        return 0;
    }

    /* 1. Fast centroid distance reject */
    Vector centroidA = createVector(
        (a.a->x + a.b->x + a.c->x) / 3.0f,
        (a.a->y + a.b->y + a.c->y) / 3.0f,
        (a.a->z + a.b->z + a.c->z) / 3.0f
    );
    Vector centroidB = createVector(
        (b.a->x + b.b->x + b.c->x) / 3.0f,
        (b.a->y + b.b->y + b.c->y) / 3.0f,
        (b.a->z + b.b->z + b.c->z) / 3.0f
    );

    float radiusSum = maxEdgeLength(a) + maxEdgeLength(b);
    if (vectorMag(centroidA, centroidB) > radiusSum) {
        return 0;
    }

    Vector ea[3];
    ea[0] = *a.b; vectorSub(&ea[0], a.a);
    ea[1] = *a.c; vectorSub(&ea[1], a.b);
    ea[2] = *a.a; vectorSub(&ea[2], a.c);

    Vector eb[3];
    eb[0] = *b.b; vectorSub(&eb[0], b.a);
    eb[1] = *b.c; vectorSub(&eb[1], b.b);
    eb[2] = *b.a; vectorSub(&eb[2], b.c);

    Vector n1 = cross(ea[0], ea[1]);
    if (!overlapsOnAxis(a, b, n1)) return 0;

    Vector n2 = cross(eb[0], eb[1]);
    if (!overlapsOnAxis(a, b, n2)) return 0;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Vector axis = cross(ea[i], eb[j]);
            if (!overlapsOnAxis(a, b, axis)) return 0;
        }
    }

    return 1;
}

Vector computeFaceNormal(Face f) {
    float ux = f.b->x - f.a->x;
    float uy = f.b->y - f.a->y;
    float uz = f.b->z - f.a->z;

    float vx = f.c->x - f.a->x;
    float vy = f.c->y - f.a->y;
    float vz = f.c->z - f.a->z;

    float nx = uy * vz - uz * vy;
    float ny = uz * vx - ux * vz;
    float nz = ux * vy - uy * vx;

    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (len > 1e-6f) {
        nx /= len;
        ny /= len;
        nz /= len;
    }

    return createVector(nx, ny, nz);
}