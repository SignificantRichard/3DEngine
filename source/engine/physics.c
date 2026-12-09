#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include "mesh.h"
#include "vector.h"
#include "world.h"
#include "physics.h"

#define CLASSIC_RESTITUTION 0.5f
#define CLASSIC_DYNAMIC_FRICTION 0.35f
#define RESTING_ALIGN_RATE 32.0f
#define RESTING_MAX_TILT_RAD 1.35f

Vector transformPointLocalToWorld(Vector p, const Mesh* mesh) {
    float s = (mesh->scale != 0.0f) ? mesh->scale : 1.0f;
    Vector out = createVector(p.x * s, p.y * s, p.z * s);

    /* Apply XYZ rotation matching buildModelMatrix in render.c */
    float cx = cosf(mesh->rotation.x), sx = sinf(mesh->rotation.x);
    float cy = cosf(mesh->rotation.y), sy = sinf(mesh->rotation.y);
    float cz = cosf(mesh->rotation.z), sz = sinf(mesh->rotation.z);

    /* Rx */
    float y1 = out.y * cx - out.z * sx;
    float z1 = out.y * sx + out.z * cx;
    out.y = y1;
    out.z = z1;

    /* Ry */
    float x2 = out.x * cy + out.z * sy;
    float z2 = -out.x * sy + out.z * cy;
    out.x = x2;
    out.z = z2;

    /* Rz */
    float x3 = out.x * cz - out.y * sz;
    float y3 = out.x * sz + out.y * cz;
    out.x = x3;
    out.y = y3;

    out.x += mesh->position.x;
    out.y += mesh->position.y;
    out.z += mesh->position.z;
    return out;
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

static Vector getWorldFaceNormal(const Mesh* mesh, int faceIdx, Vector wa0, Vector wa1, Vector wa2) {
    Face worldFace = createFace(&wa0, &wa1, &wa2);
    Vector n = computeFaceNormal(worldFace);
    if (dot(n, n) > 0.5f) {
        return n;
    }

    if (mesh && mesh->normals && faceIdx >= 0 && faceIdx < mesh->normalAmount) {
        Vector localN = mesh->normals[faceIdx];
        Vector origin = blankVector();
        Vector p0 = transformPointLocalToWorld(origin, mesh);
        Vector p1 = transformPointLocalToWorld(localN, mesh);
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

    Vector a0 = transformPointLocalToWorld(*faceA.a, meshA);
    Vector a1 = transformPointLocalToWorld(*faceA.b, meshA);
    Vector a2 = transformPointLocalToWorld(*faceA.c, meshA);

    Vector b0 = transformPointLocalToWorld(*faceB.a, meshB);
    Vector b1 = transformPointLocalToWorld(*faceB.b, meshB);
    Vector b2 = transformPointLocalToWorld(*faceB.c, meshB);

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

    for (int i = 0; i < meshA->faceAmount; i++) {
        for (int j = 0; j < meshB->faceAmount; j++) {
            if (facesCollideBetweenSteps(meshA, meshA->faces[i], deltaA, meshB, meshB->faces[j], deltaB)) {
                return true;
            }
        }
    }

    return false;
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

    // Refresh geometry pointers/counts in case worldMesh changed, then mirror physics transform
    obj->mesh = *worldMesh;
    obj->mesh.position = obj->position;
    obj->mesh.rotation = obj->rotation;

    worldMesh->position = obj->position;
    worldMesh->rotation = obj->rotation;
}

PhysicsObject createPhysicsObject(World* world, MeshHandle meshHandle, enum PhysicsType type, float mass) {
    PhysicsObject obj;
    obj.mesh = createMesh();
    obj.meshHandle = meshHandle;
    obj.hasMesh = false;
    obj.netForce = blankVector();
    obj.position = blankVector();
    obj.velocity = blankVector();
    obj.rotation = blankVector();
    obj.rotationalVelocity = blankVector();
    obj.mass = mass;
    obj.type = type;

    Mesh* worldMesh = getMeshFromWorld(world, meshHandle);
    if (worldMesh) {
        obj.mesh = *worldMesh;
        obj.hasMesh = true;
        obj.position = worldMesh->position;
        obj.rotation = worldMesh->rotation;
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
    syncPhysicsMeshWithWorld(world, &world->physicsObjects[world->physicsObjectCount]);
    world->physicsObjectCount = newCount;
    return (int)(newCount - 1);
}

static Vector estimateMeshCollisionNormal(
    const Mesh* meshA, Vector posA,
    const Mesh* meshB, Vector posB,
    Vector relVel
) {
    if (meshA && meshB && meshA->faces && meshB->faces) {
        Vector zero = blankVector();
        for (int i = 0; i < meshA->faceAmount; i++) {
            for (int j = 0; j < meshB->faceAmount; j++) {
                if (facesCollideBetweenSteps(meshA, meshA->faces[i], zero,
                                           meshB, meshB->faces[j], zero)) {
                    Face f = meshB->faces[j];
                    if (f.a && f.b && f.c) {
                        Vector wb0 = transformPointLocalToWorld(*f.a, meshB);
                        Vector wb1 = transformPointLocalToWorld(*f.b, meshB);
                        Vector wb2 = transformPointLocalToWorld(*f.c, meshB);
                        Vector n = getWorldFaceNormal(meshB, j, wb0, wb1, wb2);
                        if (dot(n, n) > 0.5f) {
                            // Orient n from A -> B
                            Vector centerDiff = vecDiff(posB, posA);
                            if (dot(n, centerDiff) < 0.0f) {
                                n = vecScale(n, -1.0f);
                            }
                            return n;
                        }
                    }
                }
            }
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

static float estimateBoundingRadius(const Mesh* mesh) {
    if (!mesh || !mesh->faces || mesh->faceAmount <= 0) {
        return 1.0f;
    }

    float s = (mesh->scale != 0.0f) ? mesh->scale : 1.0f;
    float maxDistSq = 0.01f;

    for (int i = 0; i < mesh->faceAmount; i++) {
        Face f = mesh->faces[i];
        const Vector* verts[3] = { f.a, f.b, f.c };
        for (int v = 0; v < 3; v++) {
            if (!verts[v]) continue;
            float lx = verts[v]->x * s;
            float ly = verts[v]->y * s;
            float lz = verts[v]->z * s;
            float dSq = lx * lx + ly * ly + lz * lz;
            if (dSq > maxDistSq) {
                maxDistSq = dSq;
            }
        }
    }

    return sqrtf(maxDistSq);
}

static bool findEstimatedContactPoint(
    const Mesh* meshA, Vector posA,
    const Mesh* meshB, Vector posB,
    Vector* outContact
) {
    if (!meshA || !meshB || !meshA->faces || !meshB->faces || !outContact) {
        return false;
    }

    Vector zero = blankVector();
    Vector sum = blankVector();
    int hits = 0;

    for (int i = 0; i < meshA->faceAmount; i++) {
        for (int j = 0; j < meshB->faceAmount; j++) {
            if (facesCollideBetweenSteps(meshA, meshA->faces[i], zero,
                                       meshB, meshB->faces[j], zero)) {
                Face fB = meshB->faces[j];
                if (fB.a && fB.b && fB.c) {
                    Vector wb0 = transformPointLocalToWorld(*fB.a, meshB);
                    Vector wb1 = transformPointLocalToWorld(*fB.b, meshB);
                    Vector wb2 = transformPointLocalToWorld(*fB.c, meshB);
                    Vector centroid = createVector(
                        (wb0.x + wb1.x + wb2.x) / 3.0f,
                        (wb0.y + wb1.y + wb2.y) / 3.0f,
                        (wb0.z + wb1.z + wb2.z) / 3.0f
                    );
                    vectorAdd(&sum, &centroid);
                    hits++;
                }
            }
        }
    }

    if (hits > 0) {
        *outContact = vecScale(sum, 1.0f / (float)hits);
        return true;
    }

    *outContact = createVector(
        0.5f * (posA.x + posB.x),
        0.5f * (posA.y + posB.y),
        0.5f * (posA.z + posB.z)
    );
    return true;
}

static void applyOffsetAngularImpulse(
    PhysicsObject* obj,
    Vector contactPoint,
    Vector impulse,
    float sign,
    float minImpactSpeed
) {
    if (!obj || obj->mass <= 0.0f) {
        return;
    }

    float impMag = sqrtf(dot(impulse, impulse));
    float deltaV = impMag / obj->mass;
    if (deltaV < minImpactSpeed) {
        return;
    }

    Vector r = vecDiff(contactPoint, obj->position);
    float rSq = dot(r, r);
    if (rSq < 0.01f) {
        return;
    }

    float radius = estimateBoundingRadius(&obj->mesh);
    float inertia = 0.5f * obj->mass * radius * radius;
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
    float magSq = dot(tangent, tangent);
    if (magSq < 1e-6f) {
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
        if (jt > maxFrictionMag) {
            jt = maxFrictionMag;
        }
        Vector frictionImp = vecScale(tangent, jt);
        Vector dvA = vecScale(frictionImp, -1.0f / a->mass);
        Vector dvB = vecScale(frictionImp, 1.0f / b->mass);
        vectorAdd(&a->velocity, &dvA);
        vectorAdd(&b->velocity, &dvB);
    } else {
        jt = vt * a->mass;
        if (jt > maxFrictionMag) {
            jt = maxFrictionMag;
        }
        Vector dv = vecScale(tangent, -jt / a->mass);
        vectorAdd(&a->velocity, &dv);
    }
}

static void resolveDynamicPair(PhysicsObject* a, PhysicsObject* b, float restitution) {
    if (a->mass <= 0.0f || b->mass <= 0.0f) {
        return;
    }

    Vector relVel = vecDiff(a->velocity, b->velocity);
    Vector n = estimateMeshCollisionNormal(&a->mesh, a->position, &b->mesh, b->position, relVel);
    if (dot(n, n) <= 0.5f) {
        return;
    }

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

    float normalMag = fabsf(j);
    applyFrictionImpulse(a, b, n, normalMag, CLASSIC_DYNAMIC_FRICTION);

    Vector contact;
    if (findEstimatedContactPoint(&a->mesh, a->position, &b->mesh, b->position, &contact)) {
        applyOffsetAngularImpulse(a, contact, impulse, +1.0f, 1.0f);
        applyOffsetAngularImpulse(b, contact, impulse, -1.0f, 1.0f);
    }
}

static void resolveDynamicAgainstStaticMesh(PhysicsObject* a, const Mesh* staticMesh, float restitution) {
    if (!a || !staticMesh || a->mass <= 0.0f) {
        return;
    }

    Vector relVel = a->velocity; // Static mesh has zero velocity
    Vector n = estimateMeshCollisionNormal(&a->mesh, a->position, staticMesh, staticMesh->position, relVel);
    if (dot(n, n) <= 0.5f) {
        return;
    }

    float velAlongNormal = dot(relVel, n);
    if (velAlongNormal <= 0.0f) {
        return;
    }

    // Infinite-mass bounce: v' = v - (1 + e) * (v · n) * n
    Vector dv = vecScale(n, -(1.0f + restitution) * velAlongNormal);
    vectorAdd(&a->velocity, &dv);

    Vector impulse = vecScale(dv, a->mass);
    float normalMag = fabsf(dot(impulse, n));
    applyFrictionImpulse(a, NULL, n, normalMag, CLASSIC_DYNAMIC_FRICTION);

    Vector contact;
    if (findEstimatedContactPoint(&a->mesh, a->position, staticMesh, staticMesh->position, &contact)) {
        applyOffsetAngularImpulse(a, contact, impulse, +1.0f, 1.5f);
    }
}

static bool anyStaticCollisionBetweenSteps(
    const World* world,
    const Mesh* mesh,
    Vector delta,
    const bool* isPhysicsWorldMesh
) {
    if (!world || !mesh || !mesh->faces) {
        return false;
    }

    Vector zeroDelta = blankVector();
    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) {
            continue;
        }

        const Mesh* staticMesh = &world->meshes[mIdx];
        if (staticMesh->collision == 0) {
            continue;
        }

        if (modelsCollideBetweenSteps(mesh, delta, staticMesh, zeroDelta)) {
            return true;
        }
    }

    return false;
}

static bool rotationCausesCollision(
    const World* world,
    uint32_t selfIdx,
    const PhysicsObject* obj,
    Vector nextPos,
    Vector nextRot,
    const Vector* stepDeltas,
    const bool* isPhysicsWorldMesh
) {
    if (!obj || !obj->hasMesh) {
        return false;
    }

    Mesh currentPosMesh = obj->mesh;
    currentPosMesh.position = nextPos;
    currentPosMesh.rotation = obj->rotation;

    Mesh testMesh = obj->mesh;
    testMesh.position = nextPos;
    testMesh.rotation = nextRot;

    Vector zero = blankVector();

    for (uint32_t j = 0; j < world->physicsObjectCount; j++) {
        if (j == selfIdx) continue;
        const PhysicsObject* other = &world->physicsObjects[j];
        if (other->type != Classic || !other->hasMesh) continue;

        Mesh otherMesh = other->mesh;
        otherMesh.position = other->position;
        otherMesh.rotation = other->rotation;
        Vector otherDelta = (j < selfIdx) ? zero : stepDeltas[j];

        bool alreadyColliding = modelsCollideBetweenSteps(&currentPosMesh, zero, &otherMesh, otherDelta);
        if (!alreadyColliding && modelsCollideBetweenSteps(&testMesh, zero, &otherMesh, otherDelta)) {
            return true;
        }
    }

    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) continue;
        const Mesh* staticMesh = &world->meshes[mIdx];
        if (staticMesh->collision == 0) continue;

        bool alreadyColliding = modelsCollideBetweenSteps(&currentPosMesh, zero, staticMesh, zero);
        if (!alreadyColliding && modelsCollideBetweenSteps(&testMesh, zero, staticMesh, zero)) {
            return true;
        }
    }

    return false;
}

static bool findSupportFaceNormal(
    const World* world,
    const PhysicsObject* obj,
    Vector delta,
    const bool* isPhysicsWorldMesh,
    Vector* outNormal
) {
    if (!world || !obj || !obj->hasMesh || !obj->mesh.faces || !outNormal) {
        return false;
    }

    Vector zeroDelta = blankVector();
    Vector probeDeltas[3] = {
        delta,
        createVector(0.0f, -0.05f, 0.0f),
        zeroDelta
    };

    for (int p = 0; p < 3; p++) {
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

            for (int i = 0; i < obj->mesh.faceAmount; i++) {
                for (int j = 0; j < staticMesh->faceAmount; j++) {
                    if (facesCollideBetweenSteps(&obj->mesh, obj->mesh.faces[i], probeDeltas[p],
                                               staticMesh, staticMesh->faces[j], zeroDelta)) {
                        Face f = staticMesh->faces[j];
                        if (!f.a || !f.b || !f.c) {
                            continue;
                        }

                        Vector wb0 = transformPointLocalToWorld(*f.a, staticMesh);
                        Vector wb1 = transformPointLocalToWorld(*f.b, staticMesh);
                        Vector wb2 = transformPointLocalToWorld(*f.c, staticMesh);
                        Vector n = getWorldFaceNormal(staticMesh, j, wb0, wb1, wb2);

                        if (dot(n, n) > 0.5f) {
                            Vector toObj = vecDiff(obj->position, wb0);
                            if (dot(n, toObj) < 0.0f) {
                                n = vecScale(n, -1.0f);
                            }
                            vectorAdd(&sumNormal, &n);
                            hitCount++;
                        }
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

    Vector targetDir = vecScale(supportNormal, -1.0f);
    float bestScore = -1e30f;
    bool found = false;

    for (int i = 0; i < mesh->faceAmount; i++) {
        Face f = mesh->faces[i];
        if (!f.a || !f.b || !f.c) {
            continue;
        }

        Vector wa0 = transformPointLocalToWorld(*f.a, mesh);
        Vector wa1 = transformPointLocalToWorld(*f.b, mesh);
        Vector wa2 = transformPointLocalToWorld(*f.c, mesh);

        Vector n = getWorldFaceNormal(mesh, i, wa0, wa1, wa2);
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
    const PhysicsObject* obj,
    Vector nextPos,
    Vector currentRot,
    Vector supportNormal,
    float f_dt,
    const Vector* stepDeltas,
    const bool* isPhysicsWorldMesh
) {
    Vector objNormal;
    if (!findObjectRestingFaceNormal(&obj->mesh, supportNormal, &objNormal)) {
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
    float axisLenSq = dot(axis, axis);
    if (axisLenSq < 1e-8f) {
        return currentRot;
    }
    normalizeVector(&axis);

    float cy = cosf(currentRot.y);
    float sy = sinf(currentRot.y);
    float localAxisX = axis.x * cy - axis.z * sy;
    float localAxisZ = axis.x * sy + axis.z * cy;

    float alpha = fminf(1.0f, RESTING_ALIGN_RATE * f_dt);
    float stepAngle = angle * alpha;

    float scales[3] = { 1.0f, 0.5f, 0.2f };
    for (int k = 0; k < 3; k++) {
        Vector candidateRot = currentRot;
        candidateRot.x += localAxisX * (stepAngle * scales[k]);
        candidateRot.z += localAxisZ * (stepAngle * scales[k]);

        if (!rotationCausesCollision(world, selfIdx, obj, nextPos, candidateRot, stepDeltas, isPhysicsWorldMesh)) {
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

    Vector* stepDeltas = (Vector*)calloc(count, sizeof(Vector));
    bool* hitStatic = (bool*)calloc(count, sizeof(bool));
    bool* isPhysicsWorldMesh = NULL;
    if (world->worldSize > 0) {
        isPhysicsWorldMesh = (bool*)calloc(world->worldSize, sizeof(bool));
    }

    if (!stepDeltas || !hitStatic || (world->worldSize > 0 && !isPhysicsWorldMesh)) {
        free(stepDeltas);
        free(hitStatic);
        free(isPhysicsWorldMesh);
        return;
    }

    // Sync local mesh with rendered mesh and integrate forces/gravity
    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        if (obj->type != Classic) {
            continue;
        }

        syncPhysicsMeshWithWorld(world, obj);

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

    // Collide dynamic objects with each other
    for (uint32_t i = 0; i < count; i++) {
        if (world->physicsObjects[i].type != Classic || !world->physicsObjects[i].hasMesh) {
            continue;
        }

        for (uint32_t j = i + 1; j < count; j++) {
            if (world->physicsObjects[j].type != Classic || !world->physicsObjects[j].hasMesh) {
                continue;
            }

            if (modelsCollideBetweenSteps(&world->physicsObjects[i].mesh, stepDeltas[i],
                                         &world->physicsObjects[j].mesh, stepDeltas[j])) {
                resolveDynamicPair(&world->physicsObjects[i], &world->physicsObjects[j], CLASSIC_RESTITUTION);

                Vector n = estimateMeshCollisionNormal(
                    &world->physicsObjects[i].mesh, world->physicsObjects[i].position,
                    &world->physicsObjects[j].mesh, world->physicsObjects[j].position,
                    vecDiff(world->physicsObjects[i].velocity, world->physicsObjects[j].velocity)
                );
                if (dot(n, n) > 0.5f) {
                    stepDeltas[i] = projectOutNormal(stepDeltas[i], n);
                    stepDeltas[j] = projectOutNormal(stepDeltas[j], vecScale(n, -1.0f));
                }
            }
        }
    }

    // Collide dynamic objects with non-physics static meshes
    Vector zeroDelta = blankVector();
    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        if (obj->type != Classic || !obj->hasMesh) {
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

            if (modelsCollideBetweenSteps(&obj->mesh, stepDeltas[i], staticMesh, zeroDelta)) {
                hitStatic[i] = true;
                resolveDynamicAgainstStaticMesh(obj, staticMesh, CLASSIC_RESTITUTION);

                Vector n = estimateMeshCollisionNormal(
                    &obj->mesh, obj->position,
                    staticMesh, staticMesh->position,
                    obj->velocity
                );
                if (dot(n, n) > 0.5f) {
                    stepDeltas[i] = projectOutNormal(stepDeltas[i], n);
                }
            }
        }
    }

    // Apply translation, damped rotation, and settle tiny residual motion
    float airAngDamping = powf(0.35f, f_dt);
    float staticAngDamping = powf(0.015f, f_dt);

    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        if (obj->type != Classic) {
            continue;
        }

        Vector nextPos = obj->position;
        vectorAdd(&nextPos, &stepDeltas[i]);

        // Catch resting contact even if stepDeltas[i] was projected down to zero or at rest
        if (!hitStatic[i] && obj->hasMesh) {
            hitStatic[i] = anyStaticCollisionBetweenSteps(world, &obj->mesh, stepDeltas[i], isPhysicsWorldMesh) ||
                           anyStaticCollisionBetweenSteps(world, &obj->mesh, createVector(0.0f, -0.05f, 0.0f), isPhysicsWorldMesh);
        }

        Vector stepRot = vecScale(obj->rotationalVelocity, f_dt);
        Vector nextRot = obj->rotation;
        vectorAdd(&nextRot, &stepRot);

        if (obj->hasMesh && (dot(stepRot, stepRot) > 0.0f)) {
            if (rotationCausesCollision(world, i, obj, nextPos, nextRot, stepDeltas, isPhysicsWorldMesh)) {
                Vector halfRot = obj->rotation;
                Vector halfStep = vecScale(stepRot, 0.5f);
                vectorAdd(&halfRot, &halfStep);

                if (!rotationCausesCollision(world, i, obj, nextPos, halfRot, stepDeltas, isPhysicsWorldMesh)) {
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

        // Aggressively align resting face to support surface even when completely at rest
        if (hitStatic[i] && obj->hasMesh) {
            Vector supportNormal;
            if (findSupportFaceNormal(world, obj, stepDeltas[i], isPhysicsWorldMesh, &supportNormal)) {
                nextRot = computeRestingAlignedRotation(
                    world, i, obj, nextPos, nextRot, supportNormal,
                    f_dt, stepDeltas, isPhysicsWorldMesh
                );
            }
        }

        obj->position = nextPos;
        obj->rotation = nextRot;

        obj->netForce = blankVector();
        syncPhysicsMeshWithWorld(world, obj);
    }

    free(stepDeltas);
    free(hitStatic);
    free(isPhysicsWorldMesh);
}