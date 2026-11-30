#ifndef MESH_EXTENDED_H
#define MESH_EXTENDED_H

#include "world.h"
#include "mesh.h"
#include "asset_manager.h"

int loadAndAddModel(World* world, AssetManager* assetManager, const char* filename);
int addClonedModelShallow(World* world, Mesh mesh);
int addClonedModelDeep(World* world, const Mesh* mesh);
Mesh cloneMeshDeep(const Mesh* src);
Mesh loadMeshFast(const char* fileName, AssetManager* assetManager);

#endif