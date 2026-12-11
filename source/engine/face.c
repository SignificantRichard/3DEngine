#include <math.h>
#include "vector.h"
#include "face.h"

static inline float vecDistSq(Vector p, Vector q) {
    float dx = p.x - q.x;
    float dy = p.y - q.y;
    float dz = p.z - q.z;
    return dx * dx + dy * dy + dz * dz;
}

static inline float maxEdgeLengthSq(Face f) {
    float abSq = vecDistSq(*f.a, *f.b);
    float bcSq = vecDistSq(*f.b, *f.c);
    float caSq = vecDistSq(*f.c, *f.a);

    float maxSq = abSq;
    if (bcSq > maxSq) maxSq = bcSq;
    if (caSq > maxSq) maxSq = caSq;
    return maxSq;
}

static inline Vector faceCentroid(Face f) {
    return createVector(
        (f.a->x + f.b->x + f.c->x) / 3.0f,
        (f.a->y + f.b->y + f.c->y) / 3.0f,
        (f.a->z + f.b->z + f.c->z) / 3.0f
    );
}

static void projectFaceOntoAxis(Face f, Vector axis, float* outMin, float* outMax) {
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

static void projectSweptFaceOntoAxis(Face f, Vector delta, Vector axis, float* outMin, float* outMax) {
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

Face createFace(Vector* a, Vector* b, Vector* c) {
    Face f = { .a = a, .b = b, .c = c, .hasUVs = false };
    return f;
}

float triMaxEdgeLength(Vector p0, Vector p1, Vector p2) {
    float e0Sq = vecDistSq(p0, p1);
    float e1Sq = vecDistSq(p1, p2);
    float e2Sq = vecDistSq(p2, p0);

    float maxSq = e0Sq;
    if (e1Sq > maxSq) maxSq = e1Sq;
    if (e2Sq > maxSq) maxSq = e2Sq;
    return sqrtf(maxSq);
}

int facesMayCollide(Face a, Face b) {
    if (!a.a || !a.b || !a.c || !b.a || !b.b || !b.c) {
        return 0;
    }

    Vector ca = faceCentroid(a);
    Vector cb = faceCentroid(b);

    // Conservative bound using max edge length of each triangle
    float maxEdgeA = sqrtf(maxEdgeLengthSq(a));
    float maxEdgeB = sqrtf(maxEdgeLengthSq(b));
    float radiusSum = maxEdgeA + maxEdgeB;

    return vecDistSq(ca, cb) <= (radiusSum * radiusSum);
}

int facesCollided(Face a, Face b) {
    if (!facesMayCollide(a, b)) {
        return 0;
    }

    Vector ea[3] = {
        createVector(a.b->x - a.a->x, a.b->y - a.a->y, a.b->z - a.a->z),
        createVector(a.c->x - a.b->x, a.c->y - a.b->y, a.c->z - a.b->z),
        createVector(a.a->x - a.c->x, a.a->y - a.c->y, a.a->z - a.c->z)
    };

    Vector eb[3] = {
        createVector(b.b->x - b.a->x, b.b->y - b.a->y, b.b->z - b.a->z),
        createVector(b.c->x - b.b->x, b.c->y - b.b->y, b.c->z - b.b->z),
        createVector(b.a->x - b.c->x, b.a->y - b.c->y, b.a->z - b.c->z)
    };

    if (!overlapsOnAxis(a, b, cross(ea[0], ea[1]))) return 0;
    if (!overlapsOnAxis(a, b, cross(eb[0], eb[1]))) return 0;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            if (!overlapsOnAxis(a, b, cross(ea[i], eb[j]))) {
                return 0;
            }
        }
    }

    return 1;
}

int facesCollidedSwept(Face a, Vector deltaA, Face b, Vector deltaB) {
    if (!a.a || !a.b || !a.c || !b.a || !b.b || !b.c) {
        return 0;
    }

    Vector ca = faceCentroid(a);
    Vector cb = faceCentroid(b);

    Vector midA = createVector(ca.x + deltaA.x * 0.5f, ca.y + deltaA.y * 0.5f, ca.z + deltaA.z * 0.5f);
    Vector midB = createVector(cb.x + deltaB.x * 0.5f, cb.y + deltaB.y * 0.5f, cb.z + deltaB.z * 0.5f);

    float edgeA = sqrtf(maxEdgeLengthSq(a));
    float edgeB = sqrtf(maxEdgeLengthSq(b));
    float moveRadiusA = 0.5f * sqrtf(dot(deltaA, deltaA));
    float moveRadiusB = 0.5f * sqrtf(dot(deltaB, deltaB));

    float maxDist = edgeA + moveRadiusA + edgeB + moveRadiusB;
    if (vecDistSq(midA, midB) > (maxDist * maxDist)) {
        return 0;
    }

    Vector ea[3] = {
        createVector(a.b->x - a.a->x, a.b->y - a.a->y, a.b->z - a.a->z),
        createVector(a.c->x - a.b->x, a.c->y - a.b->y, a.c->z - a.b->z),
        createVector(a.a->x - a.c->x, a.a->y - a.c->y, a.a->z - a.c->z)
    };

    Vector eb[3] = {
        createVector(b.b->x - b.a->x, b.b->y - b.a->y, b.b->z - b.a->z),
        createVector(b.c->x - b.b->x, b.c->y - b.b->y, b.c->z - b.b->z),
        createVector(b.a->x - b.c->x, b.a->y - b.c->y, b.a->z - b.c->z)
    };

    if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[0], ea[1]))) return 0;
    if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(eb[0], eb[1]))) return 0;

    Vector relMove = createVector(deltaB.x - deltaA.x, deltaB.y - deltaA.y, deltaB.z - deltaA.z);

    for (int i = 0; i < 3; i++) {
        if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[i], relMove))) return 0;
        if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(eb[i], relMove))) return 0;

        for (int j = 0; j < 3; j++) {
            if (!overlapsSweptOnAxis(a, deltaA, b, deltaB, cross(ea[i], eb[j]))) {
                return 0;
            }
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

    float lenSq = nx * nx + ny * ny + nz * nz;
    if (lenSq > 1e-12f) {
        float invLen = 1.0f / sqrtf(lenSq);
        nx *= invLen;
        ny *= invLen;
        nz *= invLen;
    }

    return createVector(nx, ny, nz);
}