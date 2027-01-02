#ifndef MESH_EXTENDED_H
#define MESH_EXTENDED_H

#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "mesh.h"
#include "asset_manager.h"
#include "world_prim.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

/**
 * @brief Loads mesh and adds it to the world
 * 
 * @param world 
 * @param assetManager 
 * @param filename 
 * @return int 
 */
int loadAndAddModel(World* world, SDL_GPUDevice* device, AssetManager* assetManager, char* filename);

/**
 * @brief Clones mesh, but with faces and vertexes shared with the original mesh. Be careful with use as destroying will free the original memory.
 * 
 * @param world 
 * @param mesh 
 * @return int 
 */
int addClonedModelShallow(World* world, Mesh mesh);
/**
 * @brief Clones mesh, all data is unique
 * 
 * @param world 
 * @param mesh 
 * @return int 
 */
int addClonedModelDeep(World* world, const Mesh* mesh);
/**
 * @brief Clones a mesh to a unique object
 * 
 * @param src 
 * @return Mesh 
 */
Mesh cloneMeshDeep(const Mesh* src);

/**
 * @brief Loads mesh from the asset cache
 * 
 * @param fileName 
 * @param assetManager 
 * @return Mesh 
 */
Mesh loadMeshFast(SDL_GPUDevice* device, char* fileName, AssetManager* assetManager);

#endif