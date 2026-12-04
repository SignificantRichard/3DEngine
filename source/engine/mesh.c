#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include "face.h"
#include "vector.h"
#include "mesh.h"
#include "files.h"
#include "mesh_extended.h"

#define RESIZE_MULT 0.0001f
#define NORMAL_INV_SCALE (1.0f / 32767.0f)

#define MDL_FLAG_NORMALS 0x01
#define MDL_FLAG_UVS     0x02

// static float readFloatLE(const uint8_t* ptr) {
//     uint32_t bits = (uint32_t)ptr[0]
//                   | ((uint32_t)ptr[1] << 8)
//                   | ((uint32_t)ptr[2] << 16)
//                   | ((uint32_t)ptr[3] << 24);
//     float val;
//     memcpy(&val, &bits, sizeof(float));
//     return val;
// }

static void ensureFaceCapacity(Mesh* m, int needed) {
    if (!m || needed <= m->faceCapacity) return;

    int newCap = (m->faceCapacity > 0) ? m->faceCapacity : FACE_INCREASE_BY_ON_FULL;
    while (newCap < needed) {
        newCap += FACE_INCREASE_BY_ON_FULL;
    }

    Face* tempFaces = realloc(m->faces, (size_t)newCap * sizeof(Face));
    if (!tempFaces) {
        printf("Failed to allocate memory resizing face array\n");
        return;
    }
    m->faces = tempFaces;
    m->faceCapacity = newCap;

    Vector* tempNormals = realloc(m->normals, (size_t)newCap * sizeof(Vector));
    if (!tempNormals) {
        printf("Failed to allocate memory resizing normals array\n");
        return;
    }
    m->normals = tempNormals;
    m->normalCapacity = newCap;
}

static void ensureGpuVertexCapacity(Mesh* m, int needed) {
    if (!m || needed <= m->gpuVertexCount) return;

    GpuVertex* verts = (GpuVertex*)realloc(m->gpuVertices, (size_t)needed * sizeof(GpuVertex));
    if (!verts) {
        fprintf(stderr, "Error: Failed to allocate GPU vertex buffer\n");
        return;
    }
    m->gpuVertices = verts;
    m->gpuVertexCount = needed;
}

void resizeFaceArray(Mesh* m, int size) {
    if (!m) return;
    if (size < 0) {
        size = m->faceAmount - size;
    }
    if (size == 0) {
        m->faceAmount = 0;
        m->normalAmount = 0;
        return;
    }

    Face* tempFaces = realloc(m->faces, (size_t)size * sizeof(Face));
    if (tempFaces == NULL) {
        printf("Failed to allocate memory to resizing face array\n");
        return;
    }
    m->faces = tempFaces;
    m->faceAmount = size;
    if (m->faceCapacity < size) {
        m->faceCapacity = size;
    }

    Vector* tempNormals = realloc(m->normals, (size_t)size * sizeof(Vector));
    if (tempNormals == NULL) {
        printf("Failed to allocate memory to resizing normals array\n");
        return;
    }
    m->normals = tempNormals;
    m->normalAmount = size;
    if (m->normalCapacity < size) {
        m->normalCapacity = size;
    }
}

void resizeVectorArray(Mesh* m, int size) {
    if (!m) return;
    if (size < 0) {
        size = m->vectorAmount - size;
    }
    if (size == 0) {
        m->vectorCapacity = 0;
        if (m->vectorAmount > 0) {
            m->vectorAmount = 0;
        }
        return;
    }

    Vector* temp = realloc(m->vectors, (size_t)size * sizeof(Vector));
    if (temp == NULL) {
        printf("Failed to allocate memory to resizing vector array\n");
        return;
    }
    m->vectors = temp;
    m->vectorCapacity = size;
    if (m->vectorAmount > size) {
        m->vectorAmount = size;
    }
}

void resizeVectorArrayBulk(Mesh* m, int blocks) {
    if (blocks < 1) blocks = 1;
    resizeVectorArray(m, blocks * 1024);
}

void resizeVectorArrayIfFull(Mesh* m) {
    if (!m) return;
    if (m->vectorAmount >= m->vectorCapacity) {
        int target = (m->vectorCapacity > 0)
            ? m->vectorCapacity + VERTEX_INCREASE_BY_ON_FULL
            : VERTEX_INCREASE_BY_ON_FULL;
        resizeVectorArray(m, target);
    }
}

Mesh createMesh() {
    Mesh m;
    m.gpuVertices = NULL;
    m.gpuVertexCount = 0;
    m.gpuVertexBuffer = NULL;
    m.faces = (Face*)malloc(sizeof(Face));
    m.normals = (Vector*)malloc(sizeof(Vector));
    m.vectors = (Vector*)malloc(sizeof(Vector));
    m.vectorAmount = 0;
    m.vectorCapacity = 0;
    m.faceAmount = 0;
    m.faceCapacity = 0;
    m.normalAmount = 0;
    m.normalCapacity = 0;
    m.texture = "./source/res/images/default.lif";
    m.position = blankVector();
    m.rotation = blankVector();
    m.scale = 1.0f;
    m.collision = 0;
    m.kind = "__NOKIND";
    return m;
}

/**
 * @brief Rescales by scale rel to current
 * 
 * @param mesh 
 * @param scale 
 */
void rescaleMesh(Mesh* mesh, float scale) {
    if (!mesh || scale == 0.0f) return;

    for (int i = 0; i < mesh->vectorAmount; i++) {
        linearMult(&mesh->vectors[i], scale);
    }
}

static UV computeTriplanarUVForPoint(Vector p, Vector n, float scale) {
    float ax = fabsf(n.x);
    float ay = fabsf(n.y);
    float az = fabsf(n.z);

    if (ax >= ay && ax >= az) {
        return (UV){ p.z * scale, p.y * scale };
    } else if (ay >= ax && ay >= az) {
        return (UV){ p.x * scale, p.z * scale };
    } else {
        return (UV){ p.x * scale, p.y * scale };
    }
}

void buildMeshGpuVertices(Mesh* mesh) {
    if (!mesh || mesh->faceAmount <= 0) {
        free(mesh->gpuVertices);
        mesh->gpuVertices = NULL;
        mesh->gpuVertexCount = 0;
        return;
    }

    int vertCount = mesh->faceAmount * 3;
    ensureGpuVertexCapacity(mesh, vertCount);
    if (!mesh->gpuVertices || mesh->gpuVertexCount < vertCount) {
        return;
    }

    const float fallbackUVScale = 1.0f;

    for (int i = 0; i < mesh->faceAmount; i++) {
        const Face* f = &mesh->faces[i];
        Vector n = (mesh->normals != NULL && i < mesh->normalAmount)
            ? mesh->normals[i]
            : computeFaceNormal(*f);

        UV uv0 = computeTriplanarUVForPoint(*f->a, n, fallbackUVScale);
        UV uv1 = computeTriplanarUVForPoint(*f->b, n, fallbackUVScale);
        UV uv2 = computeTriplanarUVForPoint(*f->c, n, fallbackUVScale);

        int base = i * 3;
        mesh->gpuVertices[base + 0] = (GpuVertex){ .pos = *f->a, .normal = n, .uv = uv0 };
        mesh->gpuVertices[base + 1] = (GpuVertex){ .pos = *f->b, .normal = n, .uv = uv1 };
        mesh->gpuVertices[base + 2] = (GpuVertex){ .pos = *f->c, .normal = n, .uv = uv2 };
    }

    mesh->gpuVertexCount = vertCount;
}

bool uploadMeshToGPU(Mesh* mesh, SDL_GPUDevice* device, SDL_GPUCopyPass* copyPass) {
    if (!mesh || !device || !copyPass || !mesh->gpuVertices || mesh->gpuVertexCount <= 0) {
        return false;
    }

    Uint32 byteSize = (Uint32)((size_t)mesh->gpuVertexCount * sizeof(GpuVertex));

    if (mesh->gpuVertexBuffer) {
        SDL_ReleaseGPUBuffer(device, mesh->gpuVertexBuffer);
        mesh->gpuVertexBuffer = NULL;
    }

    SDL_GPUBufferCreateInfo bufInfo = {0};
    bufInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bufInfo.size = byteSize;

    mesh->gpuVertexBuffer = SDL_CreateGPUBuffer(device, &bufInfo);
    if (!mesh->gpuVertexBuffer) {
        fprintf(stderr, "Failed to create GPU vertex buffer: %s\n", SDL_GetError());
        return false;
    }

    SDL_GPUTransferBufferCreateInfo xferInfo = {0};
    xferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    xferInfo.size = byteSize;

    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &xferInfo);
    if (!transfer) {
        fprintf(stderr, "Failed to create GPU transfer buffer: %s\n", SDL_GetError());
        SDL_ReleaseGPUBuffer(device, mesh->gpuVertexBuffer);
        mesh->gpuVertexBuffer = NULL;
        return false;
    }

    void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (!mapped) {
        fprintf(stderr, "Failed to map GPU transfer buffer: %s\n", SDL_GetError());
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUBuffer(device, mesh->gpuVertexBuffer);
        mesh->gpuVertexBuffer = NULL;
        return false;
    }

    memcpy(mapped, mesh->gpuVertices, byteSize);
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUTransferBufferLocation src = {
        .transfer_buffer = transfer,
        .offset = 0
    };
    SDL_GPUBufferRegion dst = {
        .buffer = mesh->gpuVertexBuffer,
        .offset = 0,
        .size = byteSize
    };
    SDL_UploadToGPUBuffer(copyPass, &src, &dst, false);

    // Release transfer buffer after the command buffer using copyPass is submitted
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return true;
}

void calculateMeshNormals(Mesh* m) {
    if (!m) return;
    if (m->normalCapacity < m->faceAmount) {
        Vector* tempNormals = realloc(m->normals, (size_t)m->faceAmount * sizeof(Vector));
        if (!tempNormals) {
            printf("Failed to allocate memory resizing normals array\n");
            return;
        }
        m->normals = tempNormals;
        m->normalCapacity = m->faceAmount;
    }
    for (int i = 0; i < m->faceAmount; i++) {
        m->normals[i] = computeFaceNormal(m->faces[i]);
    }
    m->normalAmount = m->faceAmount;
}

void addFaceToMesh(Mesh* m, Face* f) {
    if (!m || !f || !f->a || !f->b || !f->c) return;

    Face newFace;
    newFace.hasUVs = f->hasUVs;

    int idxA = -1;
    int idxB = -1;
    int idxC = -1;
    int foundMask = 0;

    for (int i = 0; i < m->vectorAmount; i++) {
        Vector v = m->vectors[i];

        if (!(foundMask & 0b100) && vectorEquals(*f->a, v)) {
            foundMask |= 0b100;
            idxA = i;
        } else if (!(foundMask & 0b010) && vectorEquals(*f->b, v)) {
            foundMask |= 0b010;
            idxB = i;
        } else if (!(foundMask & 0b001) && vectorEquals(*f->c, v)) {
            foundMask |= 0b001;
            idxC = i;
        }

        if (foundMask == 0b111) {
            break;
        }
    }

    if (idxA == -1) {
        Vector v = createVector(f->a->x, f->a->y, f->a->z);
        resizeVectorArrayIfFull(m);
        idxA = m->vectorAmount++;
        m->vectors[idxA] = v;
    }

    if (idxB == -1) {
        Vector v = createVector(f->b->x, f->b->y, f->b->z);
        resizeVectorArrayIfFull(m);
        idxB = m->vectorAmount++;
        m->vectors[idxB] = v;
    }

    if (idxC == -1) {
        Vector v = createVector(f->c->x, f->c->y, f->c->z);
        resizeVectorArrayIfFull(m);
        idxC = m->vectorAmount++;
        m->vectors[idxC] = v;
    }

    // Re-point after any reallocs so pointers remain valid
    newFace.a = &m->vectors[idxA];
    newFace.b = &m->vectors[idxB];
    newFace.c = &m->vectors[idxC];

    int newFaceIdx = m->faceAmount;
    ensureFaceCapacity(m, newFaceIdx + 1);
    m->faceAmount = newFaceIdx + 1;
    m->normalAmount = newFaceIdx + 1;
    m->faces[newFaceIdx] = newFace;
    m->normals[newFaceIdx] = computeFaceNormal(newFace);
}

Mesh loadMeshFromBin(char* filename) { // always loads mesh from the binary file
    Mesh mesh = createMesh();
    
    mesh.kind = filename;
    
    BinaryFileContents fileData = readBinFromFile(filename);
    if (fileData.content == NULL || fileData.size < 8) {
        fprintf(stderr, "Error: Failed to read or file too small: %s\n", filename);
        destroyMesh(&mesh);
        return loadMeshFromBin("./source/res/models/cube.mdl"); // fallback
    }

    uint8_t* ptr = fileData.content;

    uint16_t vertexAmount = ptr[0] | (ptr[1] << 8);
    uint16_t faceAmount = ptr[2] | (ptr[3] << 8);
    uint8_t flags = ptr[4];
    ptr += 8;

    size_t baseSize = 8 + (size_t)vertexAmount * 6 + (size_t)faceAmount * 6;
    size_t normalsBytes = (size_t)faceAmount * 6;

    if (fileData.size < baseSize) {
        fprintf(stderr, "Error: Truncated mesh file: %s\n", filename);
        free(fileData.content);
        return mesh;
    }

    if (vertexAmount > 0) {
        resizeVectorArray(&mesh, (int)vertexAmount);
        if (mesh.vectorCapacity < (int)vertexAmount) {
            free(fileData.content);
            return mesh;
        }
        mesh.vectorAmount = (int)vertexAmount;

        for (int i = 0; i < (int)vertexAmount; i++) {
            int16_t x = (int16_t)(ptr[0] | (ptr[1] << 8));
            int16_t y = (int16_t)(ptr[2] | (ptr[3] << 8));
            int16_t z = (int16_t)(ptr[4] | (ptr[5] << 8));
            ptr += 6;

            mesh.vectors[i] = createVector((float)x * RESIZE_MULT, (float)y * RESIZE_MULT, (float)z * RESIZE_MULT);
        }
    }

    if (faceAmount > 0) {
        resizeFaceArray(&mesh, (int)faceAmount);
        for (int i = 0; i < (int)faceAmount; i++) {
            uint16_t idxA = ptr[0] | (ptr[1] << 8);
            uint16_t idxB = ptr[2] | (ptr[3] << 8);
            uint16_t idxC = ptr[4] | (ptr[5] << 8);
            ptr += 6;

            if (idxA >= vertexAmount || idxB >= vertexAmount || idxC >= vertexAmount) {
                fprintf(stderr, "Error: Out-of-bounds face index in %s\n", filename);
                free(fileData.content);
                resizeFaceArray(&mesh, i);
                return mesh;
            }

            Face f;
            f.a = &mesh.vectors[idxA];
            f.b = &mesh.vectors[idxB];
            f.c = &mesh.vectors[idxC];
            f.hasUVs = false;
            
            mesh.faces[i] = f;
        }
    }

    bool hasNormals = (flags & MDL_FLAG_NORMALS) || (flags == 0 && fileData.size >= baseSize + normalsBytes);
    size_t currentOffset = baseSize;

    if (hasNormals && fileData.size >= currentOffset + normalsBytes) {
        if (mesh.normalCapacity < (int)faceAmount && faceAmount > 0) {
            Vector* tempNormals = realloc(mesh.normals, (size_t)faceAmount * sizeof(Vector));
            if (tempNormals) {
                mesh.normals = tempNormals;
                mesh.normalCapacity = (int)faceAmount;
            }
        }
        for (int i = 0; i < (int)faceAmount; i++) {
            int16_t nx = (int16_t)(ptr[0] | (ptr[1] << 8));
            int16_t ny = (int16_t)(ptr[2] | (ptr[3] << 8));
            int16_t nz = (int16_t)(ptr[4] | (ptr[5] << 8));
            ptr += 6;

            mesh.normals[i] = createVector(
                (float)nx * NORMAL_INV_SCALE,
                (float)ny * NORMAL_INV_SCALE,
                (float)nz * NORMAL_INV_SCALE
            );
        }
        mesh.normalAmount = (int)faceAmount;
        currentOffset += normalsBytes;
    } else {
        calculateMeshNormals(&mesh);
    }

    free(fileData.content);

    buildMeshGpuVertices(&mesh);

    return mesh;
}

void destroyMesh(Mesh* mesh) {
    // WILL DESTROY ALL SHALLOW CLONED MESHES
    free(mesh->vectors);
    free(mesh->faces);
    free(mesh->normals);
    free(mesh->gpuVertices);
    mesh->vectors = NULL;
    mesh->faces = NULL;
    mesh->normals = NULL;
    mesh->gpuVertices = NULL;
    mesh->vectorAmount = 0;
    mesh->vectorCapacity = 0;
    mesh->faceAmount = 0;
    mesh->faceCapacity = 0;
    mesh->normalAmount = 0;
    mesh->normalCapacity = 0;
    mesh->gpuVertexCount = 0;
}