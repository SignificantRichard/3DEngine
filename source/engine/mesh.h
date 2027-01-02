#ifndef MESH_H
#define MESH_H

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include "face.h"
#include "vector.h"
#include "files.h"

#define FACE_INCREASE_BY_ON_FULL 1024
#define VERTEX_INCREASE_BY_ON_FULL 3072

typedef struct {
    Vector pos;
    Vector normal;
    UV uv;
} GpuVertex;

typedef struct {
    char* kind; // file name of mesh for identification
    char* texture; // texture names.
    Face* faces; // array of pointers to vector array
    int faceAmount;
    int faceCapacity;
    Vector* normals; // array of face normals (parallel to faces)
    int normalAmount;
    int normalCapacity;
    Vector* vectors; // vector array
    int vectorAmount;
    int vectorCapacity;
    Vector position;
    Vector rotation;
    float scale;
    uint8_t collision;
    GpuVertex* gpuVertices;
    int gpuVertexCount;
    SDL_GPUBuffer* gpuVertexBuffer;
    float alpha;
} Mesh;

/**
 * @brief Create a Mesh object
 * 
 * @return Mesh 
 */
Mesh createMesh();
/**
 * @brief Populate a mesh with the data from a file
 * 
 * @param filename 
 * @return Mesh 
 */
Mesh loadMeshFromBin(SDL_GPUDevice* device, char* filename);
/**
 * @brief Adds a face to the mesh
 * 
 * @param m 
 * @param f 
 */
void addFaceToMesh(Mesh* m, Face* f);
/**
 * @brief Calculates normal of a mesh
 * 
 * @param m 
 */
void calculateMeshNormals(Mesh* m);
/**
 * @brief Sets the scale of a mesh
 * 
 * @param mesh 
 * @param scale 
 */
void rescaleMesh(Mesh* mesh, float scale);
/**
 * @brief Prepares data for GPU
 * 
 * @param mesh 
 */
void buildMeshGpuVertices(Mesh* mesh);
/**
 * @brief Pushes data to GPU
 * 
 * @param mesh 
 * @param device 
 * @param copyPass 
 * @return true 
 * @return false 
 */
bool uploadMeshToGPU(Mesh* mesh, SDL_GPUDevice* device, SDL_GPUCopyPass* copyPass);
/**
 * @brief Frees mesh data
 * 
 * @param mesh 
 */
void destroyMesh(SDL_GPUDevice* device, Mesh* mesh);

#endif