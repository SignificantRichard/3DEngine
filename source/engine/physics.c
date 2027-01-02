#include "physics.h"

#define CLASSIC_RESTITUTION 0.5f
#define CLASSIC_DYNAMIC_FRICTION 0.35f
#define RESTING_ALIGN_RATE 32.0f
#define RESTING_MAX_TILT_RAD 1.35f
#define MAX_COLLECTED_HITS 32

typedef struct {
    float s;
    float m00, m01, m02;
    float m10, m11, m12;
    float m20, m21, m22;
    Vector pos;
} MeshTransformCache;

typedef struct {
    Vector min;
    Vector max;
} Aabb3;

typedef struct {
    int idxA;
    int idxB;
    Vector wa0, wa1, wa2;
    Vector wb0, wb1, wb2;
} FaceHitPair;

typedef struct {
    Vector* stepDeltas;
    uint32_t stepDeltaCap;
    bool* hitStatic;
    uint32_t hitStaticCap;
    float* objRadii;
    uint32_t objRadiiCap;
    float* worldRadii;
    uint32_t worldRadiiCap;
    bool* isPhysicsWorldMesh;
    uint32_t isPhysMeshCap;
    bool* hasSupportNormal;
    uint32_t hasSupportCap;
    Vector* supportNormals;
    uint32_t supportNormalCap;
} PhysicsScratch;

static PhysicsScratch g_physScratch = {0};

void cleanupPhysicsScratch(void) {
    free(g_physScratch.stepDeltas);
    free(g_physScratch.hitStatic);
    free(g_physScratch.objRadii);
    free(g_physScratch.worldRadii);
    free(g_physScratch.isPhysicsWorldMesh);
    free(g_physScratch.hasSupportNormal);
    free(g_physScratch.supportNormals);
    g_physScratch = (PhysicsScratch){0};
}

static void* ensureScratch(void** buf, uint32_t* cap, uint32_t needed, size_t elemSize) {
    if (needed == 0) {
        return *buf;
    }
    if (needed <= *cap && *buf != NULL) {
        return *buf;
    }
    uint32_t newCap = (*cap > 0) ? *cap : 64;
    while (newCap < needed) {
        newCap *= 2;
    }
    void* grown = realloc(*buf, (size_t)newCap * elemSize);
    if (!grown) {
        return NULL;
    }
    *buf = grown;
    *cap = newCap;
    return *buf;
}

static inline float min3f(float a, float b, float c) {
    float m = (a < b) ? a : b;
    return (c < m) ? c : m;
}

static inline float max3f(float a, float b, float c) {
    float m = (a > b) ? a : b;
    return (c > m) ? c : m;
}

static inline bool aabbOverlap(Aabb3 a, Aabb3 b) {
    return (a.max.x >= b.min.x && a.min.x <= b.max.x) &&
           (a.max.y >= b.min.y && a.min.y <= b.max.y) &&
           (a.max.z >= b.min.z && a.min.z <= b.max.z);
}

static Vector vecScale(Vector v, float s) {
    Vector out = v;
    linearMult(&out, s);
    return out;
}

static Vector vecDiff(Vector a, Vector b) {
    Vector out = a;
    vectorSub(&out, &b);
    return out;
}

static MeshTransformCache buildMeshTransformCache(const Mesh* mesh) {
    MeshTransformCache c;
    float s = (mesh && mesh->scale != 0.0f) ? mesh->scale : 1.0f;
    Vector rot = mesh ? mesh->rotation : blankVector();

    float cx = cosf(rot.x), sx = sinf(rot.x);
    float cy = cosf(rot.y), sy = sinf(rot.y);
    float cz = cosf(rot.z), sz = sinf(rot.z);

    float r00 = cy * cz;
    float r01 = sx * sy * cz - cx * sz;
    float r02 = cx * sy * cz + sx * sz;

    float r10 = cy * sz;
    float r11 = sx * sy * sz + cx * cz;
    float r12 = cx * sy * sz - sx * cz;

    float r20 = -sy;
    float r21 = sx * cy;
    float r22 = cx * cy;

    c.s = s;
    c.m00 = r00 * s; c.m01 = r01 * s; c.m02 = r02 * s;
    c.m10 = r10 * s; c.m11 = r11 * s; c.m12 = r12 * s;
    c.m20 = r20 * s; c.m21 = r21 * s; c.m22 = r22 * s;
    c.pos = mesh ? mesh->position : blankVector();
    return c;
}

static inline Vector transformPointCached(Vector p, const MeshTransformCache* c) {
    return createVector(
        c->m00 * p.x + c->m01 * p.y + c->m02 * p.z + c->pos.x,
        c->m10 * p.x + c->m11 * p.y + c->m12 * p.z + c->pos.y,
        c->m20 * p.x + c->m21 * p.y + c->m22 * p.z + c->pos.z
    );
}

static inline Aabb3 computeSweptMeshAabb(const Mesh* mesh, float rad, Vector delta) {
    const float margin = 0.05f;
    float scale = (mesh && mesh->scale != 0.0f) ? mesh->scale : 1.0f;
    float r = (rad * scale) + margin;
    Vector pos = mesh ? mesh->position : blankVector();

    float minX = pos.x - r;
    float maxX = pos.x + r;
    float minY = pos.y - r;
    float maxY = pos.y + r;
    float minZ = pos.z - r;
    float maxZ = pos.z + r;

    if (delta.x < 0.0f) minX += delta.x; else maxX += delta.x;
    if (delta.y < 0.0f) minY += delta.y; else maxY += delta.y;
    if (delta.z < 0.0f) minZ += delta.z; else maxZ += delta.z;

    return (Aabb3){
        .min = createVector(minX, minY, minZ),
        .max = createVector(maxX, maxY, maxZ)
    };
}

static Mesh buildLocalBoundsHullMesh(const Mesh* src) {
    Mesh hull = createMesh();
    if (!src || !src->vectors || src->vectorAmount <= 0) {
        return hull;
    }

    float minX = src->vectors[0].x, maxX = minX;
    float minY = src->vectors[0].y, maxY = minY;
    float minZ = src->vectors[0].z, maxZ = minZ;

    for (int i = 1; i < src->vectorAmount; i++) {
        Vector v = src->vectors[i];
        if (v.x < minX) minX = v.x;
        if (v.x > maxX) maxX = v.x;
        if (v.y < minY) minY = v.y;
        if (v.y > maxY) maxY = v.y;
        if (v.z < minZ) minZ = v.z;
        if (v.z > maxZ) maxZ = v.z;
    }

    free(hull.vectors);
    hull.vectors = (Vector*)malloc(sizeof(Vector) * 8);
    if (!hull.vectors) {
        hull.vectors = (Vector*)malloc(sizeof(Vector));
        hull.vectorAmount = 0;
        hull.vectorCapacity = 0;
        return hull;
    }

    hull.vectorAmount = 8;
    hull.vectorCapacity = 8;
    hull.vectors[0] = createVector(minX, minY, minZ);
    hull.vectors[1] = createVector(maxX, minY, minZ);
    hull.vectors[2] = createVector(maxX, maxY, minZ);
    hull.vectors[3] = createVector(minX, maxY, minZ);
    hull.vectors[4] = createVector(minX, minY, maxZ);
    hull.vectors[5] = createVector(maxX, minY, maxZ);
    hull.vectors[6] = createVector(maxX, maxY, maxZ);
    hull.vectors[7] = createVector(minX, maxY, maxZ);

    static const int tris[12][3] = {
        {0, 2, 1}, {0, 3, 2},
        {4, 5, 6}, {4, 6, 7},
        {0, 4, 7}, {0, 7, 3},
        {1, 2, 6}, {1, 6, 5},
        {3, 7, 6}, {3, 6, 2},
        {0, 1, 5}, {0, 5, 4}
    };

    free(hull.faces);
    free(hull.normals);
    hull.faces = (Face*)malloc(sizeof(Face) * 12);
    hull.normals = (Vector*)malloc(sizeof(Vector) * 12);
    if (!hull.faces || !hull.normals) {
        free(hull.faces);
        free(hull.normals);
        hull.faces = (Face*)malloc(sizeof(Face));
        hull.normals = (Vector*)malloc(sizeof(Vector));
        hull.faceAmount = 0;
        hull.faceCapacity = 0;
        hull.normalAmount = 0;
        hull.normalCapacity = 0;
        return hull;
    }

    hull.faceAmount = 12;
    hull.faceCapacity = 12;
    hull.normalAmount = 12;
    hull.normalCapacity = 12;

    for (int t = 0; t < 12; t++) {
        hull.faces[t] = createFace(
            &hull.vectors[tris[t][0]],
            &hull.vectors[tris[t][1]],
            &hull.vectors[tris[t][2]]
        );
        hull.normals[t] = computeFaceNormal(hull.faces[t]);
    }

    hull.scale = (src->scale != 0.0f) ? src->scale : 1.0f;
    hull.collision = 1;
    return hull;
}

static inline const Mesh* getCollisionMesh(const PhysicsObject* obj) {
    if (!obj || !obj->hasMesh) {
        return NULL;
    }
    return obj->hasCollisionHull ? &obj->collisionMesh : &obj->mesh;
}

static void syncCollisionHullTransform(PhysicsObject* obj) {
    if (!obj || !obj->hasCollisionHull) {
        return;
    }
    obj->collisionMesh.position = obj->position;
    obj->collisionMesh.rotation = obj->rotation;
    obj->collisionMesh.scale = (obj->mesh.scale != 0.0f) ? obj->mesh.scale : 1.0f;
}

Vector transformPointLocalToWorld(Vector p, const Mesh* mesh) {
    if (!mesh) {
        return p;
    }
    MeshTransformCache c = buildMeshTransformCache(mesh);
    return transformPointCached(p, &c);
}

static float computeLocalMaxRadius(const Mesh* mesh) {
    if (!mesh || !mesh->faces || mesh->faceAmount <= 0) {
        return 1.0f;
    }

    float maxSq = 0.0001f;
    for (int i = 0; i < mesh->faceAmount; i++) {
        Face f = mesh->faces[i];
        const Vector* verts[3] = { f.a, f.b, f.c };
        for (int v = 0; v < 3; v++) {
            if (!verts[v]) continue;
            float dSq = verts[v]->x * verts[v]->x +
                        verts[v]->y * verts[v]->y +
                        verts[v]->z * verts[v]->z;
            if (dSq > maxSq) {
                maxSq = dSq;
            }
        }
    }
    return sqrtf(maxSq);
}

static bool meshesBroadphaseOverlap(
    const Mesh* meshA, float radA, Vector deltaA,
    const Mesh* meshB, float radB, Vector deltaB
) {
    float scaleA = (meshA->scale != 0.0f) ? meshA->scale : 1.0f;
    float scaleB = (meshB->scale != 0.0f) ? meshB->scale : 1.0f;

    float moveRadiusA = 0.5f * sqrtf(dot(deltaA, deltaA));
    float moveRadiusB = 0.5f * sqrtf(dot(deltaB, deltaB));
    float maxDist = (radA * scaleA) + moveRadiusA + (radB * scaleB) + moveRadiusB;

    float dx = (meshA->position.x + deltaA.x * 0.5f) - (meshB->position.x + deltaB.x * 0.5f);
    float dy = (meshA->position.y + deltaA.y * 0.5f) - (meshB->position.y + deltaB.y * 0.5f);
    float dz = (meshA->position.z + deltaA.z * 0.5f) - (meshB->position.z + deltaB.z * 0.5f);

    if ((dx * dx + dy * dy + dz * dz) > (maxDist * maxDist)) {
        return false;
    }

    Aabb3 boxA = computeSweptMeshAabb(meshA, radA, deltaA);
    Aabb3 boxB = computeSweptMeshAabb(meshB, radB, deltaB);
    return aabbOverlap(boxA, boxB);
}

static bool sweptTriAabbOverlap(
    Vector a0, Vector a1, Vector a2, Vector deltaA,
    Vector b0, Vector b1, Vector b2, Vector deltaB
) {
    float aMinX = min3f(a0.x, a1.x, a2.x);
    float aMaxX = max3f(a0.x, a1.x, a2.x);
    if (deltaA.x < 0.0f) aMinX += deltaA.x; else aMaxX += deltaA.x;

    float aMinY = min3f(a0.y, a1.y, a2.y);
    float aMaxY = max3f(a0.y, a1.y, a2.y);
    if (deltaA.y < 0.0f) aMinY += deltaA.y; else aMaxY += deltaA.y;

    float aMinZ = min3f(a0.z, a1.z, a2.z);
    float aMaxZ = max3f(a0.z, a1.z, a2.z);
    if (deltaA.z < 0.0f) aMinZ += deltaA.z; else aMaxZ += deltaA.z;

    float bMinX = min3f(b0.x, b1.x, b2.x);
    float bMaxX = max3f(b0.x, b1.x, b2.x);
    if (deltaB.x < 0.0f) bMinX += deltaB.x; else bMaxX += deltaB.x;

    float bMinY = min3f(b0.y, b1.y, b2.y);
    float bMaxY = max3f(b0.y, b1.y, b2.y);
    if (deltaB.y < 0.0f) bMinY += deltaB.y; else bMaxY += deltaB.y;

    float bMinZ = min3f(b0.z, b1.z, b2.z);
    float bMaxZ = max3f(b0.z, b1.z, b2.z);
    if (deltaB.z < 0.0f) bMinZ += deltaB.z; else bMaxZ += deltaB.z;

    return (aMaxX >= bMinX && aMinX <= bMaxX) &&
           (aMaxY >= bMinY && aMinY <= bMaxY) &&
           (aMaxZ >= bMinZ && aMinZ <= bMaxZ);
}

static int collectCollidingFacePairsCached(
    const Mesh* meshA, float radA, Vector deltaA,
    const Mesh* meshB, float radB, Vector deltaB,
    FaceHitPair* outHits, int maxHits,
    bool stopOnFirst
) {
    if (!meshA || !meshB || !meshA->faces || !meshB->faces ||
        meshA->faceAmount <= 0 || meshB->faceAmount <= 0 ||
        !outHits || maxHits <= 0) {
        return 0;
    }

    if (!meshesBroadphaseOverlap(meshA, radA, deltaA, meshB, radB, deltaB)) {
        return 0;
    }

    MeshTransformCache cacheA = buildMeshTransformCache(meshA);
    MeshTransformCache cacheB = buildMeshTransformCache(meshB);
    int hitCount = 0;

    for (int i = 0; i < meshA->faceAmount; i++) {
        Face fa = meshA->faces[i];
        if (!fa.a || !fa.b || !fa.c) continue;

        Vector a0 = transformPointCached(*fa.a, &cacheA);
        Vector a1 = transformPointCached(*fa.b, &cacheA);
        Vector a2 = transformPointCached(*fa.c, &cacheA);
        Face worldA = createFace(&a0, &a1, &a2);

        for (int j = 0; j < meshB->faceAmount; j++) {
            Face fb = meshB->faces[j];
            if (!fb.a || !fb.b || !fb.c) continue;

            Vector b0 = transformPointCached(*fb.a, &cacheB);
            Vector b1 = transformPointCached(*fb.b, &cacheB);
            Vector b2 = transformPointCached(*fb.c, &cacheB);

            if (!sweptTriAabbOverlap(a0, a1, a2, deltaA, b0, b1, b2, deltaB)) {
                continue;
            }

            Face worldB = createFace(&b0, &b1, &b2);
            if (facesCollidedSwept(worldA, deltaA, worldB, deltaB) != 0) {
                outHits[hitCount++] = (FaceHitPair){
                    .idxA = i, .idxB = j,
                    .wa0 = a0, .wa1 = a1, .wa2 = a2,
                    .wb0 = b0, .wb1 = b1, .wb2 = b2
                };
                if (stopOnFirst || hitCount >= maxHits) {
                    return hitCount;
                }
            }
        }
    }

    return hitCount;
}

static Vector getWorldFaceNormalCached(
    const Mesh* mesh, int faceIdx,
    Vector wa0, Vector wa1, Vector wa2,
    const MeshTransformCache* cache
) {
    Face worldFace = createFace(&wa0, &wa1, &wa2);
    Vector n = computeFaceNormal(worldFace);
    if (dot(n, n) > 0.5f) {
        return n;
    }

    if (mesh && mesh->normals && faceIdx >= 0 && faceIdx < mesh->normalAmount && cache) {
        Vector localN = mesh->normals[faceIdx];
        Vector origin = blankVector();
        Vector p0 = transformPointCached(origin, cache);
        Vector p1 = transformPointCached(localN, cache);
        Vector rotN = vecDiff(p1, p0);
        normalizeVector(&rotN);
        if (dot(rotN, rotN) > 0.5f) {
            return rotN;
        }
    }

    return blankVector();
}

bool facesCollideBetweenSteps(
    const Mesh* meshA, Face faceA, Vector deltaA,
    const Mesh* meshB, Face faceB, Vector deltaB
) {
    if (!meshA || !meshB || !faceA.a || !faceA.b || !faceA.c || !faceB.a || !faceB.b || !faceB.c) {
        return false;
    }

    MeshTransformCache cacheA = buildMeshTransformCache(meshA);
    MeshTransformCache cacheB = buildMeshTransformCache(meshB);

    Vector a0 = transformPointCached(*faceA.a, &cacheA);
    Vector a1 = transformPointCached(*faceA.b, &cacheA);
    Vector a2 = transformPointCached(*faceA.c, &cacheA);

    Vector b0 = transformPointCached(*faceB.a, &cacheB);
    Vector b1 = transformPointCached(*faceB.b, &cacheB);
    Vector b2 = transformPointCached(*faceB.c, &cacheB);

    if (!sweptTriAabbOverlap(a0, a1, a2, deltaA, b0, b1, b2, deltaB)) {
        return false;
    }

    Face worldA = createFace(&a0, &a1, &a2);
    Face worldB = createFace(&b0, &b1, &b2);

    return facesCollidedSwept(worldA, deltaA, worldB, deltaB) != 0;
}

bool modelsCollideBetweenSteps(
    const Mesh* meshA, Vector deltaA,
    const Mesh* meshB, Vector deltaB
) {
    if (!meshA || !meshB || !meshA->faces || !meshB->faces) {
        return false;
    }
    float radA = computeLocalMaxRadius(meshA);
    float radB = computeLocalMaxRadius(meshB);
    FaceHitPair hit;
    return collectCollidingFacePairsCached(meshA, radA, deltaA, meshB, radB, deltaB, &hit, 1, true) > 0;
}

static Vector projectOutNormal(Vector delta, Vector n) {
    float vn = dot(delta, n);
    if (vn > 0.0f) {
        Vector remove = vecScale(n, vn);
        return vecDiff(delta, remove);
    }
    return delta;
}

static void syncPhysicsMeshWithWorld(World* world, PhysicsObject* obj) {
    if (!world || !obj || !obj->hasMesh) {
        return;
    }

    Mesh* worldMesh = getMeshFromWorld(world, obj->meshHandle);
    if (!worldMesh) {
        obj->hasMesh = false;
        return;
    }

    obj->mesh = *worldMesh;
    obj->mesh.position = obj->position;
    obj->mesh.rotation = obj->rotation;

    worldMesh->position = obj->position;
    worldMesh->rotation = obj->rotation;

    syncCollisionHullTransform(obj);
}

PhysicsObject createPhysicsObject(World* world, MeshHandle meshHandle, enum PhysicsType type, float mass) {
    PhysicsObject obj;
    obj.mesh = createMesh();
    obj.collisionMesh = createMesh();
    obj.hasCollisionHull = false;
    obj.meshHandle = meshHandle;
    obj.hasMesh = false;
    obj.netForce = blankVector();
    obj.position = blankVector();
    obj.velocity = blankVector();
    obj.rotation = blankVector();
    obj.rotationalVelocity = blankVector();
    obj.mass = mass;
    obj.type = Classic;
    (void)type;

    Mesh* worldMesh = getMeshFromWorld(world, meshHandle);
    if (worldMesh) {
        obj.mesh = *worldMesh;
        obj.hasMesh = true;
        obj.position = worldMesh->position;
        obj.rotation = worldMesh->rotation;
        obj.collisionMesh = buildLocalBoundsHullMesh(worldMesh);
        obj.hasCollisionHull = (obj.collisionMesh.faceAmount > 0 && obj.collisionMesh.faces != NULL);
        syncCollisionHullTransform(&obj);
    }

    return obj;
}

int addPhysicsObjectToWorld(World* world, PhysicsObject* obj) {
    if (!world || !obj) {
        return -1;
    }

    uint32_t newCount = world->physicsObjectCount + 1;
    PhysicsObject* temp = (PhysicsObject*)realloc(
        world->physicsObjects,
        sizeof(PhysicsObject) * newCount
    );
    if (!temp) {
        printf("Bad realloc on physicsObjects\n");
        return -1;
    }

    world->physicsObjects = temp;
    world->physicsObjects[world->physicsObjectCount] = *obj;
    world->physicsObjects[world->physicsObjectCount].type = Classic;
    syncPhysicsMeshWithWorld(world, &world->physicsObjects[world->physicsObjectCount]);
    world->physicsObjectCount = newCount;
    return (int)(newCount - 1);
}

static Vector normalFromHitsOrFallback(
    const Mesh* meshB,
    const FaceHitPair* hits, int hitCount,
    Vector posA, Vector posB, Vector relVel
) {
    if (meshB && hits && hitCount > 0) {
        MeshTransformCache cacheB = buildMeshTransformCache(meshB);
        const FaceHitPair* h = &hits[0];
        Vector n = getWorldFaceNormalCached(meshB, h->idxB, h->wb0, h->wb1, h->wb2, &cacheB);
        if (dot(n, n) > 0.5f) {
            Vector centerDiff = vecDiff(posB, posA);
            if (dot(n, centerDiff) < 0.0f) {
                n = vecScale(n, -1.0f);
            }
            return n;
        }
    }

    Vector n = vecDiff(posB, posA);
    normalizeVector(&n);
    if (dot(n, n) > 0.5f) {
        return n;
    }

    n = vecScale(relVel, -1.0f);
    normalizeVector(&n);
    return n;
}

static Vector contactFromHitsOrMidpoint(
    const FaceHitPair* hits, int hitCount,
    Vector posA, Vector posB
) {
    if (hits && hitCount > 0) {
        Vector sum = blankVector();
        for (int k = 0; k < hitCount; k++) {
            Vector centroid = createVector(
                (hits[k].wb0.x + hits[k].wb1.x + hits[k].wb2.x) / 3.0f,
                (hits[k].wb0.y + hits[k].wb1.y + hits[k].wb2.y) / 3.0f,
                (hits[k].wb0.z + hits[k].wb1.z + hits[k].wb2.z) / 3.0f
            );
            vectorAdd(&sum, &centroid);
        }
        return vecScale(sum, 1.0f / (float)hitCount);
    }

    return createVector(
        0.5f * (posA.x + posB.x),
        0.5f * (posA.y + posB.y),
        0.5f * (posA.z + posB.z)
    );
}

static void applyOffsetAngularImpulse(
    PhysicsObject* obj,
    float radius,
    Vector contactPoint,
    Vector impulse,
    float sign,
    float minImpactSpeed
) {
    if (!obj || obj->mass <= 0.0f) {
        return;
    }

    float minImp = minImpactSpeed * obj->mass;
    if (dot(impulse, impulse) < (minImp * minImp)) {
        return;
    }

    Vector r = vecDiff(contactPoint, obj->position);
    if (dot(r, r) < 0.01f) {
        return;
    }

    float scale = (obj->mesh.scale != 0.0f) ? obj->mesh.scale : 1.0f;
    float effRadius = radius * scale;
    float inertia = 0.5f * obj->mass * effRadius * effRadius;
    if (inertia < 0.001f) {
        inertia = 0.001f;
    }

    Vector effectiveImpulse = vecScale(impulse, sign);
    Vector angImpulse = cross(r, effectiveImpulse);
    Vector dOmega = vecScale(angImpulse, 1.0f / inertia);

    vectorAdd(&obj->rotationalVelocity, &dOmega);
}

static Vector computeTangentDirection(Vector relVel, Vector normal) {
    float vn = dot(relVel, normal);
    Vector normalPart = vecScale(normal, vn);
    Vector tangent = vecDiff(relVel, normalPart);
    if (dot(tangent, tangent) < 1e-6f) {
        return blankVector();
    }
    normalizeVector(&tangent);
    return tangent;
}

static void applyFrictionImpulse(
    PhysicsObject* a,
    PhysicsObject* b,
    Vector normal,
    float normalImpulseMag,
    float mu
) {
    if (!a || a->mass <= 0.0f || normalImpulseMag <= 0.0f || mu <= 0.0f) {
        return;
    }

    Vector relVel = b ? vecDiff(a->velocity, b->velocity) : a->velocity;
    Vector tangent = computeTangentDirection(relVel, normal);
    if (dot(tangent, tangent) <= 0.5f) {
        return;
    }

    float vt = dot(relVel, tangent);
    if (vt <= 0.0f) {
        return;
    }

    float maxFrictionMag = mu * normalImpulseMag;
    float jt = 0.0f;

    if (b && b->mass > 0.0f) {
        float invMassSum = (1.0f / a->mass) + (1.0f / b->mass);
        jt = vt / invMassSum;
        if (jt > maxFrictionMag) jt = maxFrictionMag;
        Vector frictionImp = vecScale(tangent, jt);
        Vector dvA = vecScale(frictionImp, -1.0f / a->mass);
        Vector dvB = vecScale(frictionImp, 1.0f / b->mass);
        vectorAdd(&a->velocity, &dvA);
        vectorAdd(&b->velocity, &dvB);
    } else {
        jt = vt * a->mass;
        if (jt > maxFrictionMag) jt = maxFrictionMag;
        Vector dv = vecScale(tangent, -jt / a->mass);
        vectorAdd(&a->velocity, &dv);
    }
}

static void resolveClassicPair(
    PhysicsObject* a, float radA,
    PhysicsObject* b, float radB,
    const FaceHitPair* hits, int hitCount,
    float restitution,
    Vector* outNormal
) {
    *outNormal = blankVector();
    if (a->mass <= 0.0f || b->mass <= 0.0f) {
        return;
    }

    const Mesh* colB = getCollisionMesh(b);
    Vector relVel = vecDiff(a->velocity, b->velocity);
    Vector n = normalFromHitsOrFallback(colB, hits, hitCount, a->position, b->position, relVel);
    if (dot(n, n) <= 0.5f) {
        return;
    }
    *outNormal = n;

    float velAlongNormal = dot(relVel, n);
    if (velAlongNormal <= 0.0f) {
        return;
    }

    float invMassA = 1.0f / a->mass;
    float invMassB = 1.0f / b->mass;
    float j = -(1.0f + restitution) * velAlongNormal / (invMassA + invMassB);

    Vector impulse = vecScale(n, j);
    Vector dvA = vecScale(impulse, invMassA);
    Vector dvB = vecScale(impulse, invMassB);

    vectorAdd(&a->velocity, &dvA);
    vectorSub(&b->velocity, &dvB);

    applyFrictionImpulse(a, b, n, fabsf(j), CLASSIC_DYNAMIC_FRICTION);

    Vector contact = contactFromHitsOrMidpoint(hits, hitCount, a->position, b->position);
    applyOffsetAngularImpulse(a, radA, contact, impulse, +1.0f, 1.0f);
    applyOffsetAngularImpulse(b, radB, contact, impulse, -1.0f, 1.0f);
}

static void resolveClassicAgainstStaticMesh(
    PhysicsObject* a, float radA,
    const Mesh* staticMesh,
    const FaceHitPair* hits, int hitCount,
    float restitution,
    Vector* outNormal
) {
    *outNormal = blankVector();
    if (!a || !staticMesh || a->mass <= 0.0f) {
        return;
    }

    Vector n = normalFromHitsOrFallback(staticMesh, hits, hitCount, a->position, staticMesh->position, a->velocity);
    if (dot(n, n) <= 0.5f) {
        return;
    }
    *outNormal = n;

    float velAlongNormal = dot(a->velocity, n);
    if (velAlongNormal <= 0.0f) {
        return;
    }

    Vector dv = vecScale(n, -(1.0f + restitution) * velAlongNormal);
    vectorAdd(&a->velocity, &dv);

    Vector impulse = vecScale(dv, a->mass);
    applyFrictionImpulse(a, NULL, n, fabsf(dot(impulse, n)), CLASSIC_DYNAMIC_FRICTION);

    Vector contact = contactFromHitsOrMidpoint(hits, hitCount, a->position, staticMesh->position);
    applyOffsetAngularImpulse(a, radA, contact, impulse, +1.0f, 1.5f);
}

static bool anyStaticCollisionBetweenSteps(
    const World* world,
    const Mesh* mesh, float meshRad,
    Vector delta,
    const float* worldRadii,
    const bool* isPhysicsWorldMesh
) {
    if (!world || !mesh || !mesh->faces) {
        return false;
    }

    Vector zeroDelta = blankVector();
    FaceHitPair hit;

    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) {
            continue;
        }

        const Mesh* staticMesh = &world->meshes[mIdx];
        if (staticMesh->collision == 0) {
            continue;
        }

        float statRad = worldRadii ? worldRadii[mIdx] : computeLocalMaxRadius(staticMesh);
        if (collectCollidingFacePairsCached(mesh, meshRad, delta, staticMesh, statRad, zeroDelta, &hit, 1, true) > 0) {
            return true;
        }
    }

    return false;
}

static bool rotationCausesCollision(
    const World* world,
    uint32_t selfIdx,
    const PhysicsObject* obj, float objRad,
    Vector nextPos,
    Vector nextRot,
    const Vector* stepDeltas,
    const float* objRadii,
    const float* worldRadii,
    const bool* isPhysicsWorldMesh
) {
    const Mesh* selfCol = getCollisionMesh(obj);
    if (!selfCol || !selfCol->faces) {
        return false;
    }

    Mesh currentPosMesh = *selfCol;
    currentPosMesh.position = nextPos;
    currentPosMesh.rotation = obj->rotation;

    Mesh testMesh = *selfCol;
    testMesh.position = nextPos;
    testMesh.rotation = nextRot;

    Vector zero = blankVector();
    FaceHitPair hit;

    for (uint32_t j = 0; j < world->physicsObjectCount; j++) {
        if (j == selfIdx) continue;
        const PhysicsObject* other = &world->physicsObjects[j];
        const Mesh* otherCol = getCollisionMesh(other);
        if (!otherCol || !otherCol->faces) continue;

        Mesh otherMesh = *otherCol;
        otherMesh.position = other->position;
        otherMesh.rotation = other->rotation;
        Vector otherDelta = (j < selfIdx) ? zero : stepDeltas[j];
        float otherRad = objRadii ? objRadii[j] : computeLocalMaxRadius(&otherMesh);

        bool alreadyColliding = collectCollidingFacePairsCached(
            &currentPosMesh, objRad, zero, &otherMesh, otherRad, otherDelta, &hit, 1, true
        ) > 0;
        if (!alreadyColliding && collectCollidingFacePairsCached(
                &testMesh, objRad, zero, &otherMesh, otherRad, otherDelta, &hit, 1, true
            ) > 0) {
            return true;
        }
    }

    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) continue;
        const Mesh* staticMesh = &world->meshes[mIdx];
        if (staticMesh->collision == 0) continue;

        float statRad = worldRadii ? worldRadii[mIdx] : computeLocalMaxRadius(staticMesh);
        bool alreadyColliding = collectCollidingFacePairsCached(
            &currentPosMesh, objRad, zero, staticMesh, statRad, zero, &hit, 1, true
        ) > 0;
        if (!alreadyColliding && collectCollidingFacePairsCached(
                &testMesh, objRad, zero, staticMesh, statRad, zero, &hit, 1, true
            ) > 0) {
            return true;
        }
    }

    return false;
}

static bool findSupportFaceNormal(
    const World* world,
    const PhysicsObject* obj, float objRad,
    Vector delta,
    const float* worldRadii,
    const bool* isPhysicsWorldMesh,
    Vector* outNormal
) {
    const Mesh* colMesh = getCollisionMesh(obj);
    if (!world || !colMesh || !colMesh->faces || !outNormal) {
        return false;
    }

    Vector zeroDelta = blankVector();
    Vector probeDeltas[2] = {
        delta,
        createVector(0.0f, -0.05f, 0.0f)
    };
    FaceHitPair hits[MAX_COLLECTED_HITS];

    for (int p = 0; p < 2; p++) {
        Vector sumNormal = blankVector();
        int hitCount = 0;

        for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
            if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) {
                continue;
            }

            const Mesh* staticMesh = &world->meshes[mIdx];
            if (staticMesh->collision == 0 || !staticMesh->faces) {
                continue;
            }

            float statRad = worldRadii ? worldRadii[mIdx] : computeLocalMaxRadius(staticMesh);
            int pairCount = collectCollidingFacePairsCached(
                colMesh, objRad, probeDeltas[p],
                staticMesh, statRad, zeroDelta,
                hits, MAX_COLLECTED_HITS, false
            );

            if (pairCount > 0) {
                MeshTransformCache cacheB = buildMeshTransformCache(staticMesh);
                for (int k = 0; k < pairCount; k++) {
                    Vector n = getWorldFaceNormalCached(
                        staticMesh, hits[k].idxB,
                        hits[k].wb0, hits[k].wb1, hits[k].wb2,
                        &cacheB
                    );
                    if (dot(n, n) > 0.5f) {
                        Vector toObj = vecDiff(obj->position, hits[k].wb0);
                        if (dot(n, toObj) < 0.0f) {
                            n = vecScale(n, -1.0f);
                        }
                        vectorAdd(&sumNormal, &n);
                        hitCount++;
                    }
                }
            }
        }

        if (hitCount > 0) {
            normalizeVector(&sumNormal);
            if (dot(sumNormal, sumNormal) > 0.5f) {
                *outNormal = sumNormal;
                return true;
            }
        }
    }

    return false;
}

static bool findObjectRestingFaceNormal(
    const Mesh* mesh,
    Vector supportNormal,
    Vector* outFaceNormal
) {
    if (!mesh || !mesh->faces || mesh->faceAmount <= 0 || !outFaceNormal) {
        return false;
    }

    MeshTransformCache cache = buildMeshTransformCache(mesh);
    Vector targetDir = vecScale(supportNormal, -1.0f);
    float bestScore = -1e30f;
    bool found = false;

    for (int i = 0; i < mesh->faceAmount; i++) {
        Face f = mesh->faces[i];
        if (!f.a || !f.b || !f.c) {
            continue;
        }

        Vector wa0 = transformPointCached(*f.a, &cache);
        Vector wa1 = transformPointCached(*f.b, &cache);
        Vector wa2 = transformPointCached(*f.c, &cache);

        Vector n = getWorldFaceNormalCached(mesh, i, wa0, wa1, wa2, &cache);
        if (dot(n, n) <= 0.5f) {
            continue;
        }

        Vector centroid = createVector(
            (wa0.x + wa1.x + wa2.x) / 3.0f,
            (wa0.y + wa1.y + wa2.y) / 3.0f,
            (wa0.z + wa1.z + wa2.z) / 3.0f
        );

        Vector fromCenter = vecDiff(centroid, mesh->position);
        if (dot(n, fromCenter) < 0.0f) {
            n = vecScale(n, -1.0f);
        }

        float alignment = dot(n, targetDir);
        if (alignment <= -0.25f) {
            continue;
        }

        float heightAlongSupport = dot(fromCenter, supportNormal);
        float score = alignment * 2.5f - heightAlongSupport * 0.4f;

        if (!found || score > bestScore) {
            bestScore = score;
            *outFaceNormal = n;
            found = true;
        }
    }

    return found;
}

static Vector computeRestingAlignedRotation(
    const World* world,
    uint32_t selfIdx,
    const PhysicsObject* obj, float objRad,
    Vector nextPos,
    Vector currentRot,
    Vector supportNormal,
    float f_dt,
    const Vector* stepDeltas,
    const float* objRadii,
    const float* worldRadii,
    const bool* isPhysicsWorldMesh
) {
    const Mesh* alignMesh = getCollisionMesh(obj);
    Vector objNormal;
    if (!findObjectRestingFaceNormal(alignMesh, supportNormal, &objNormal)) {
        return currentRot;
    }

    Vector targetNormal = vecScale(supportNormal, -1.0f);
    float cosTheta = dot(objNormal, targetNormal);
    if (cosTheta > 1.0f) cosTheta = 1.0f;
    if (cosTheta < -1.0f) cosTheta = -1.0f;

    float angle = acosf(cosTheta);
    if (angle < 1e-4f || angle > RESTING_MAX_TILT_RAD) {
        return currentRot;
    }

    Vector axis = cross(objNormal, targetNormal);
    if (dot(axis, axis) < 1e-8f) {
        return currentRot;
    }
    normalizeVector(&axis);

    float cy = cosf(currentRot.y);
    float sy = sinf(currentRot.y);
    float localAxisX = axis.x * cy - axis.z * sy;
    float localAxisZ = axis.x * sy + axis.z * cy;

    float alpha = fminf(1.0f, RESTING_ALIGN_RATE * f_dt);
    float stepAngle = angle * alpha;

    float scales[2] = { 1.0f, 0.35f };
    for (int k = 0; k < 2; k++) {
        Vector candidateRot = currentRot;
        candidateRot.x += localAxisX * (stepAngle * scales[k]);
        candidateRot.z += localAxisZ * (stepAngle * scales[k]);

        if (!rotationCausesCollision(
                world, selfIdx, obj, objRad, nextPos, candidateRot,
                stepDeltas, objRadii, worldRadii, isPhysicsWorldMesh)) {
            return candidateRot;
        }
    }

    return currentRot;
}

void calculatePhysics(World* world, double dt) {
    if (!world || !world->physicsObjects || world->physicsObjectCount == 0 || dt <= 0.0) {
        return;
    }

    float f_dt = (float)dt;
    uint32_t count = world->physicsObjectCount;

    Vector* stepDeltas = (Vector*)ensureScratch((void**)&g_physScratch.stepDeltas, &g_physScratch.stepDeltaCap, count, sizeof(Vector));
    bool* hitStatic = (bool*)ensureScratch((void**)&g_physScratch.hitStatic, &g_physScratch.hitStaticCap, count, sizeof(bool));
    float* objRadii = (float*)ensureScratch((void**)&g_physScratch.objRadii, &g_physScratch.objRadiiCap, count, sizeof(float));
    bool* hasSupportNormal = (bool*)ensureScratch((void**)&g_physScratch.hasSupportNormal, &g_physScratch.hasSupportCap, count, sizeof(bool));
    Vector* supportNormals = (Vector*)ensureScratch((void**)&g_physScratch.supportNormals, &g_physScratch.supportNormalCap, count, sizeof(Vector));

    float* worldRadii = NULL;
    bool* isPhysicsWorldMesh = NULL;

    if (world->worldSize > 0) {
        isPhysicsWorldMesh = (bool*)ensureScratch((void**)&g_physScratch.isPhysicsWorldMesh, &g_physScratch.isPhysMeshCap, world->worldSize, sizeof(bool));
        worldRadii = (float*)ensureScratch((void**)&g_physScratch.worldRadii, &g_physScratch.worldRadiiCap, world->worldSize, sizeof(float));
    }

    if (!stepDeltas || !hitStatic || !objRadii || !hasSupportNormal || !supportNormals ||
        (world->worldSize > 0 && (!isPhysicsWorldMesh || !worldRadii))) {
        return;
    }

    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        isPhysicsWorldMesh[mIdx] = false;
        worldRadii[mIdx] = computeLocalMaxRadius(&world->meshes[mIdx]);
    }

    for (uint32_t i = 0; i < count; i++) {
        hitStatic[i] = false;
        hasSupportNormal[i] = false;
        supportNormals[i] = blankVector();

        PhysicsObject* obj = &world->physicsObjects[i];
        obj->type = Classic;

        syncPhysicsMeshWithWorld(world, obj);
        const Mesh* colMesh = getCollisionMesh(obj);
        objRadii[i] = colMesh ? computeLocalMaxRadius(colMesh) : 1.0f;

        if (obj->hasMesh && obj->meshHandle.slotIndex < world->pointerSize) {
            MeshPointer* slot = &world->meshPointers[obj->meshHandle.slotIndex];
            if (slot->alive && slot->generation == obj->meshHandle.generation &&
                slot->tIndex < world->worldSize) {
                isPhysicsWorldMesh[slot->tIndex] = true;
            }
        }

        if (obj->mass > 0.0f) {
            Vector accel = vecScale(obj->netForce, f_dt / obj->mass);
            vectorAdd(&obj->velocity, &accel);
            obj->velocity.y -= CLASSIC_GRAVITY * f_dt;
        }

        stepDeltas[i] = vecScale(obj->velocity, f_dt);
    }

    FaceHitPair hits[MAX_COLLECTED_HITS];

    // Classic-vs-Classic collisions using collision hulls
    for (uint32_t i = 0; i < count; i++) {
        const Mesh* colA = getCollisionMesh(&world->physicsObjects[i]);
        if (!colA) {
            continue;
        }

        for (uint32_t j = i + 1; j < count; j++) {
            const Mesh* colB = getCollisionMesh(&world->physicsObjects[j]);
            if (!colB) {
                continue;
            }

            int hitCount = collectCollidingFacePairsCached(
                colA, objRadii[i], stepDeltas[i],
                colB, objRadii[j], stepDeltas[j],
                hits, MAX_COLLECTED_HITS, false
            );

            if (hitCount > 0) {
                Vector n = blankVector();
                resolveClassicPair(
                    &world->physicsObjects[i], objRadii[i],
                    &world->physicsObjects[j], objRadii[j],
                    hits, hitCount, CLASSIC_RESTITUTION, &n
                );

                if (dot(n, n) > 0.5f) {
                    stepDeltas[i] = projectOutNormal(stepDeltas[i], n);
                    stepDeltas[j] = projectOutNormal(stepDeltas[j], vecScale(n, -1.0f));
                }
            }
        }
    }

    // Classic-vs-static world mesh collisions using collision hulls
    Vector zeroDelta = blankVector();
    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        const Mesh* colMesh = getCollisionMesh(obj);
        if (!colMesh) {
            continue;
        }

        for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
            if (isPhysicsWorldMesh[mIdx]) {
                continue;
            }

            Mesh* staticMesh = &world->meshes[mIdx];
            if (staticMesh->collision == 0) {
                continue;
            }

            int hitCount = collectCollidingFacePairsCached(
                colMesh, objRadii[i], stepDeltas[i],
                staticMesh, worldRadii[mIdx], zeroDelta,
                hits, MAX_COLLECTED_HITS, false
            );

            if (hitCount > 0) {
                hitStatic[i] = true;
                Vector n = blankVector();
                resolveClassicAgainstStaticMesh(
                    obj, objRadii[i], staticMesh,
                    hits, hitCount, CLASSIC_RESTITUTION, &n
                );

                if (dot(n, n) > 0.5f) {
                    supportNormals[i] = n;
                    hasSupportNormal[i] = true;
                    stepDeltas[i] = projectOutNormal(stepDeltas[i], n);
                }
            }
        }
    }

    // Integrate position/rotation, damp angular motion, and align resting contact
    float airAngDamping = powf(0.35f, f_dt);
    float staticAngDamping = powf(0.015f, f_dt);

    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        const Mesh* colMesh = getCollisionMesh(obj);

        bool hasLinearMotion = dot(stepDeltas[i], stepDeltas[i]) > 1e-10f || dot(obj->velocity, obj->velocity) > 1e-6f;
        bool hasAngularMotion = dot(obj->rotationalVelocity, obj->rotationalVelocity) > 0.0f;

        Vector nextPos = obj->position;
        vectorAdd(&nextPos, &stepDeltas[i]);

        if (!hitStatic[i] && colMesh && hasLinearMotion) {
            hitStatic[i] = anyStaticCollisionBetweenSteps(world, colMesh, objRadii[i], stepDeltas[i], worldRadii, isPhysicsWorldMesh) ||
                           anyStaticCollisionBetweenSteps(world, colMesh, objRadii[i], createVector(0.0f, -0.05f, 0.0f), worldRadii, isPhysicsWorldMesh);
        }

        Vector stepRot = vecScale(obj->rotationalVelocity, f_dt);
        Vector nextRot = obj->rotation;
        vectorAdd(&nextRot, &stepRot);

        if (colMesh && hasAngularMotion) {
            if (rotationCausesCollision(
                    world, i, obj, objRadii[i], nextPos, nextRot,
                    stepDeltas, objRadii, worldRadii, isPhysicsWorldMesh)) {
                Vector halfRot = obj->rotation;
                Vector halfStep = vecScale(stepRot, 0.5f);
                vectorAdd(&halfRot, &halfStep);

                if (!rotationCausesCollision(
                        world, i, obj, objRadii[i], nextPos, halfRot,
                        stepDeltas, objRadii, worldRadii, isPhysicsWorldMesh)) {
                    nextRot = halfRot;
                    obj->rotationalVelocity = vecScale(obj->rotationalVelocity, 0.5f);
                } else {
                    nextRot = obj->rotation;
                    obj->rotationalVelocity = vecScale(obj->rotationalVelocity, 0.25f);
                }
            }
        }

        float damping = hitStatic[i] ? staticAngDamping : airAngDamping;
        obj->rotationalVelocity = vecScale(obj->rotationalVelocity, damping);
        if (dot(obj->rotationalVelocity, obj->rotationalVelocity) < 0.0025f) {
            obj->rotationalVelocity = blankVector();
        }

        if (hitStatic[i] && dot(obj->velocity, obj->velocity) < 0.01f &&
            dot(obj->rotationalVelocity, obj->rotationalVelocity) == 0.0f) {
            obj->velocity = blankVector();
        }

        if (hitStatic[i] && colMesh && (hasAngularMotion || dot(obj->velocity, obj->velocity) > 0.0025f)) {
            Vector supportNormal = supportNormals[i];
            bool gotSupport = hasSupportNormal[i] && dot(supportNormal, supportNormal) > 0.5f;
            if (!gotSupport) {
                gotSupport = findSupportFaceNormal(world, obj, objRadii[i], stepDeltas[i], worldRadii, isPhysicsWorldMesh, &supportNormal);
            }
            if (gotSupport) {
                nextRot = computeRestingAlignedRotation(
                    world, i, obj, objRadii[i], nextPos, nextRot, supportNormal,
                    f_dt, stepDeltas, objRadii, worldRadii, isPhysicsWorldMesh
                );
            }
        }

        obj->position = nextPos;
        obj->rotation = nextRot;

        obj->netForce = blankVector();
        syncPhysicsMeshWithWorld(world, obj);
    }
}

MeshHandle spawnPhysicsCube(World* world, SDL_GPUDevice* device, AssetManager* assetManager, Vector spawnPos, float mass) {
    MeshHandle invalid = { UINT32_MAX, 0 };
    if (!world || !assetManager) {
        return invalid;
    }

    int cubeMeshIdx = loadAndAddModel(world, device, assetManager, "./source/res/models/cube.mdl");
    if (cubeMeshIdx < 0 || (uint32_t)cubeMeshIdx >= world->pointerSize) {
        return invalid;
    }

    MeshHandle cubeHandle = {
        .slotIndex = (uint32_t)cubeMeshIdx,
        .generation = world->meshPointers[cubeMeshIdx].generation
    };

    Mesh* cubeWorldMesh = getMeshFromWorld(world, cubeHandle);
    if (cubeWorldMesh) {
        rescaleMesh(cubeWorldMesh, 10.0f);
        buildMeshGpuVertices(cubeWorldMesh);
        cubeWorldMesh->position = spawnPos;
        cubeWorldMesh->collision = 1;
    }

    PhysicsObject cubePhys = createPhysicsObject(world, cubeHandle, Classic, mass);
    cubePhys.position = spawnPos;
    cubePhys.rotation = createVector(45.f, 0.f, 0.f);
    cubePhys.mass = 0.1f;
    if (addPhysicsObjectToWorld(world, &cubePhys) < 0) {
        return invalid;
    }

    return cubeHandle;
}

void destroyPhysicsObject(World* world, SDL_GPUDevice* device, PhysicsObject* object, bool destroyRenderModel) {
    destroyMesh(device, &object->collisionMesh);
    if (destroyRenderModel) {
        removeMeshHandleFromWorld(world, object->meshHandle);
        destroyMesh(device, &object->mesh);
    }
}