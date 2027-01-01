#ifndef ASSET_MANAGER_H
#define ASSET_MANAGER_H

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "image.h"
#include "mesh.h"

typedef struct {
    char* filePath;
    SDL_GPUTexture* texture;
} ImageAsset;

typedef struct {
    ImageAsset* textures;
    SDL_GPUDevice* device;
    int textureCount;
    Mesh* meshes; // if there is a mesh of the same type, clone the mesh to save file io time
    int meshCount; // TODO realloc in bulk to save some time
} AssetManager;

AssetManager createAssetManager(SDL_GPUDevice* device);
void addImageToAssetManager(AssetManager* assetManager, Sprite* sprite, char* filePath);
void removeImageFromAssetManager(AssetManager* assetManager, int index);
int loadImageAsset(AssetManager* assetManager, char* filePath);
int lookForImageAsset(AssetManager* assetManager, char* filePath);
void destroyAssetManager(AssetManager* assetManager);
void addMeshToAssetManager(Mesh mesh, AssetManager* assetManager);
void removeMeshFromAssetManager(const char* kind, AssetManager* assetManager);
Mesh* getCachedMeshRef(const char* kind, AssetManager* assetManager);

#endif
