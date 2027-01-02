#include "mesh_extended.h"

World createWorld(void);
int addMeshToWorld(World* world, Mesh* mesh);
MeshHandle addMeshHandleToWorld(World* world, Mesh* mesh);
Mesh* getMeshFromWorld(World* world, MeshHandle handle);
void removeMeshFromWorld(World* world, uint32_t index); // shouldn't use this
void removeMeshHandleFromWorld(World* world, MeshHandle handle); // this calls ^
void destroyWorld(lua_State* L, SDL_GPUDevice* device, World* world);

int loadAndAddModel(World* world, SDL_GPUDevice* device, AssetManager* assetManager, char* filename) {
    Mesh mesh = loadMeshFast(device, filename, assetManager);
    return addMeshToWorld(world, &mesh);
}

/**
 * @brief Creates a clone with shared vectors
 * 
 * @param world 
 * @param mesh 
 * @return int 
 */
int addClonedModelShallow(World* world, Mesh mesh) {
    return addMeshToWorld(world, &mesh); // no need to free memory. would cause issues
}

/**
 * @brief Creates a completely new mesh
 * 
 * @param src 
 * @return Mesh 
 */
Mesh cloneMeshDeep(const Mesh* src) {
    Mesh copy = {0};
    
    if (src == NULL) {
        copy.faceAmount = 0;
        copy.vectorAmount = 0;
        return copy;
    }
    
    copy = *src;
    copy.vectors = NULL;
    copy.faces = NULL;
    copy.texture = NULL;


    if (src->vectorAmount > 0 && src->vectors != NULL) {
        copy.vectors = malloc(sizeof(Vector) * (size_t)src->vectorAmount);
        if (copy.vectors == NULL) {
            copy.vectorAmount = 0;
            copy.faceAmount = 0;
            return copy;
        }
        memcpy(copy.vectors, src->vectors, sizeof(Vector) * (size_t)src->vectorAmount);
    }

    if (src->faceAmount > 0 && src->faces != NULL) {
        copy.faces = malloc(sizeof(Face) * (size_t)src->faceAmount);
        if (copy.faces == NULL) {
            free(copy.vectors);
            copy.vectors = NULL;
            copy.vectorAmount = 0;
            copy.faceAmount = 0;
            return copy;
        }
        memcpy(copy.faces, src->faces, sizeof(Face) * (size_t)src->faceAmount);

        for (int i = 0; i < src->faceAmount; i++) {
            Vector* oldPts[3] = { src->faces[i].a, src->faces[i].b, src->faces[i].c };
            Vector** newPts[3] = { &copy.faces[i].a, &copy.faces[i].b, &copy.faces[i].c };

            for (int j = 0; j < 3; j++) {
                if (oldPts[j] != NULL && src->vectors != NULL) {
                    ptrdiff_t offset = oldPts[j] - src->vectors;
                    if (offset >= 0 && offset < src->vectorAmount) {
                        *newPts[j] = &copy.vectors[offset];
                    }
                }
            }
        }
    }

    return copy;
}

int addClonedModelDeep(World* world, const Mesh* mesh) {
    if (world == NULL || mesh == NULL) {
        return -1;
    }

    Mesh deepCopy = cloneMeshDeep(mesh);
    int index = addMeshToWorld(world, &deepCopy);

    if (index < 0) {
        free(deepCopy.vectors);
        free(deepCopy.faces);
        free(deepCopy.texture);
    }

    return index;
}

Mesh newMeshProtocol(SDL_GPUDevice* device, char* fileName) {
    return loadMeshFromBin(device, fileName);
}

Mesh loadMeshFast(SDL_GPUDevice* device, char* fileName, AssetManager* assetManager) { // finds a mesh of the same type and clones it to save io time
    // check if its in the asset manager
    Mesh* meshRef = getCachedMeshRef(fileName, assetManager);

    if (meshRef == NULL) return newMeshProtocol(device, fileName); // none found, use fallback
    
    Mesh mesh = cloneMeshDeep(meshRef);

    return mesh;
}