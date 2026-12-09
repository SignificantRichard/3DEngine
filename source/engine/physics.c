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
                        Vector e1 = vecDiff(wb1, wb0);
                        Vector e2 = vecDiff(wb2, wb0);
                        Vector n = cross(e1, e2);
                        normalizeVector(&n);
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

    // Ignore weak/resting contacts so objects settling on flat ground don't spin
    float impMag = sqrtf(dot(impulse, impulse));
    float deltaV = impMag / obj->mass;
    if (deltaV < minImpactSpeed) {
        return;
    }

    Vector r = vecDiff(contactPoint, obj->position);
    float rSq = dot(r, r);
    // Deadzone around center of mass to avoid numerical/centroid drift spin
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
    Vector contact;
    if (findEstimatedContactPoint(&a->mesh, a->position, staticMesh, staticMesh->position, &contact)) {
        applyOffsetAngularImpulse(a, contact, impulse, +1.0f, 1.5f);
    }
}

static Vector projectOutNormal(Vector delta, Vector n) {
    float vn = dot(delta, n);
    if (vn > 0.0f) {
        Vector remove = vecScale(n, vn);
        return vecDiff(delta, remove);
    }
    return delta;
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

    Mesh testMesh = obj->mesh;
    testMesh.position = nextPos;
    testMesh.rotation = nextRot;

    Vector zero = blankVector();

    for (uint32_t j = 0; j < world->physicsObjectCount; j++) {
        if (j == selfIdx) continue;
        const PhysicsObject* other = &world->physicsObjects[j];
        if (other->type != Classic || !other->hasMesh) continue;

        Mesh otherMesh = other->mesh;
        // Objects before selfIdx already have stepDeltas applied; objects after do not
        if (j < selfIdx) {
            otherMesh.position = other->position;
            otherMesh.rotation = other->rotation;
            if (modelsCollideBetweenSteps(&testMesh, zero, &otherMesh, zero)) {
                return true;
            }
        } else {
            otherMesh.position = other->position;
            otherMesh.rotation = other->rotation;
            if (modelsCollideBetweenSteps(&testMesh, zero, &otherMesh, stepDeltas[j])) {
                return true;
            }
        }
    }

    for (uint32_t mIdx = 0; mIdx < world->worldSize; mIdx++) {
        if (isPhysicsWorldMesh && isPhysicsWorldMesh[mIdx]) continue;
        const Mesh* staticMesh = &world->meshes[mIdx];
        if (staticMesh->collision == 0) continue;

        if (modelsCollideBetweenSteps(&testMesh, zero, staticMesh, zero)) {
            return true;
        }
    }

    return false;
}

void calculatePhysics(World* world, double dt) {
    if (!world || !world->physicsObjects || world->physicsObjectCount == 0 || dt <= 0.0) {
        return;
    }

    float f_dt = (float)dt;
    uint32_t count = world->physicsObjectCount;

    Vector* stepDeltas = (Vector*)calloc(count, sizeof(Vector));
    bool* isPhysicsWorldMesh = NULL;
    if (world->worldSize > 0) {
        isPhysicsWorldMesh = (bool*)calloc(world->worldSize, sizeof(bool));
    }

    if (!stepDeltas || (world->worldSize > 0 && !isPhysicsWorldMesh)) {
        free(stepDeltas);
        free(isPhysicsWorldMesh);
        return;
    }

    // Sync local mesh with rendered mesh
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

    // Collide objects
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

    // Collide with non-physics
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

    // Apply
    float angDamping = powf(0.35f, f_dt);
    for (uint32_t i = 0; i < count; i++) {
        PhysicsObject* obj = &world->physicsObjects[i];
        if (obj->type != Classic) {
            continue;
        }

        Vector nextPos = obj->position;
        vectorAdd(&nextPos, &stepDeltas[i]);

        Vector stepRot = vecScale(obj->rotationalVelocity, f_dt);
        Vector nextRot = obj->rotation;
        vectorAdd(&nextRot, &stepRot);

        if (obj->hasMesh && (dot(stepRot, stepRot) > 0.0f) &&
            rotationCausesCollision(world, i, obj, nextPos, nextRot, stepDeltas, isPhysicsWorldMesh)) {
            obj->rotationalVelocity = blankVector();
            nextRot = obj->rotation;
        } else {
            obj->rotationalVelocity = vecScale(obj->rotationalVelocity, angDamping);
            if (dot(obj->rotationalVelocity, obj->rotationalVelocity) < 0.0001f) {
                obj->rotationalVelocity = blankVector();
            }
        }

        obj->position = nextPos;
        obj->rotation = nextRot;

        obj->netForce = blankVector();
        syncPhysicsMeshWithWorld(world, obj);
    }

    free(stepDeltas);
    free(isPhysicsWorldMesh);
}