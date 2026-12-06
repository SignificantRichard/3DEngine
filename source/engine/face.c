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

int facesMayCollide(Face a, Face b) {
    if (!a.a || !a.b || !a.c || !b.a || !b.b || !b.c) {
        return 0;
    }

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

    return 1;
}

int facesCollided(Face a, Face b) {
    if (!facesMayCollide(a, b)) {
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

float triMaxEdgeLength(Vector p0, Vector p1, Vector p2) {
    float e0 = vectorMag(p0, p1);
    float e1 = vectorMag(p1, p2);
    float e2 = vectorMag(p2, p0);

    float maxLen = e0;
    if (e1 > maxLen) maxLen = e1;
    if (e2 > maxLen) maxLen = e2;
    return maxLen;
}

static void projectSweptFaceOntoAxis(Face f, Vector delta, Vector axis, float *outMin, float *outMax) {
    Vector v0 = *f.a;
    Vector v1 = *f.b;
    Vector v2 = *f.c;

    Vector s0 = createVector(v0.x + delta.x, v0.y + delta.y, v0.z + delta.z);
    Vector s1 = createVector(v1.x + delta.x, v1.y + delta.y, v1.z + delta.z);
    Vector s2 = createVector(v2.x + delta.x, v2.y + delta.y, v2.z + delta.z);

    float p[6] = {
        dot(v0, axis), dot(v1, axis), dot(v2, axis),
        dot(s0, axis), dot(s1, axis), dot(s2, axis)
    };

    float minVal = p[0];
    float maxVal = p[0];
    for (int i = 1; i < 6; i++) {
        if (p[i] < minVal) minVal = p[i];
        if (p[i] > maxVal) maxVal = p[i];
    }

    *outMin = minVal;
    *outMax = maxVal;
}

static int overlapsSweptOnAxis(Face a, Vector deltaA, Face b, Vector deltaB, Vector axis) {
    if (dot(axis, axis) <= 1e-8f) {
        return 1;
    }

    float minA, maxA, minB, maxB;
    projectSweptFaceOntoAxis(a, deltaA, axis, &minA, &maxA);
    projectSweptFaceOntoAxis(b, deltaB, axis, &minB, &maxB);

    return (maxA >= minB) && (maxB >= minA);
}

int facesCollidedSwept(Face a, Vector deltaA, Face b, Vector deltaB) {
    if (!a.a || !a.b || !a.c || !b.a || !b.b || !b.c) {
        return 0;
    }

    // Broad-phase check accounting for movement distance
    Vector centroidA = createVector(
        (a.a->x + a.b->x + a.c->x) / 3.0f + deltaA.x * 0.5f,
        (a.a->y + a.b->y + a.c->y) / 3.0f + deltaA.y * 0.5f,
        (a.a->z + a.b->z + a.c->z) / 3.0f + deltaA.z * 0.5f
    );
    Vector centroidB = createVector(
        (b.a->x + b.b->x + b.c->x) / 3.0f + deltaB.x * 0.5f,
        (b.a->y + b.b->y + b.c->y) / 3.0f + deltaB.y * 0.5f,
        (b.a->z + b.b->z + b.c->z) / 3.0f + deltaB.z * 0.5f
    );

    float moveRadiusA = 0.5f * sqrtf(dot(deltaA, deltaA));
    float moveRadiusB = 0.5f * sqrtf(dot(deltaB, deltaB));
    float maxDist = maxEdgeLength(a) + moveRadiusA + maxEdgeLength(b) + moveRadiusB;
    if (vectorMag(centroidA, centroidB) > maxDist) {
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

    // Face normals
    if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[0], ea[1]))) return 0;
    if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(eb[0], eb[1]))) return 0;

    // Edge-edge axes and relative-motion axes
    Vector relMove = createVector(deltaB.x - deltaA.x, deltaB.y - deltaA.y, deltaB.z - deltaA.z);

    for (int i = 0; i < 3; i++) {
        if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[i], relMove))) return 0;
        if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(eb[i], relMove))) return 0;

        for (int j = 0; j < 3; j++) {
            if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[i], eb[j]))) return 0;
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