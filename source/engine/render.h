#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stddef.h>
#include <SDL3/SDL.h>
#include "instances.h"
#include "mesh.h"
#include "asset_manager.h"
#include "world.h"
#include "vector.h"

#define SHADOW_MAP_SIZE 2048

typedef struct {
    float m[16];
} Mat4;

typedef struct {
    float lightDir[3];
    float ambient;
    float alpha;
    float _pad[3]; // 32-byte / std140-friendly alignment
} FragmentUniforms;

typedef struct {
    Mat4 mvp;
    Mat4 model;
    Mat4 lightSpaceMatrix;
} VertexUniforms;

typedef struct {
    Mat4 lightMvp;
} ShadowUniforms;

typedef struct {
    SDL_GPUDevice* device;
    SDL_Window* window;
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUGraphicsPipeline* shadowPipeline;
    SDL_GPUGraphicsPipeline* alphaPipeline;
    SDL_GPUTexture* depthTexture;
    SDL_GPUTexture* shadowMap;
    SDL_GPUTextureFormat depthFormat;
    SDL_GPUSampler* sampler;
    SDL_GPUSampler* shadowSampler;
    Uint32 depthWidth;
    Uint32 depthHeight;
} Renderer;

void uploadWorldMeshesToGPU(World* world, SDL_GPUDevice* device);
void releaseWorldGPUBuffers(World* world, SDL_GPUDevice* device);
bool beginWorldRender(Renderer* r, World* world, Camera camera, AssetManager* assetManager,
                      SDL_GPUCommandBuffer** outCmd, SDL_GPUTexture** outSwapchain,
                      Uint32* outW, Uint32* outH);

bool initRenderer(Renderer* r, SDL_Window* window,
                  const char* vertSpvPath, const char* fragSpvPath,
                  const char* shadowVertSpvPath, const char* shadowFragSpvPath);
bool ensureDepthTexture(Renderer* r, Uint32 width, Uint32 height);
void renderWorld(Renderer* r, World* world, Camera camera, AssetManager* assetManager);
void renderMesh(Renderer* r, SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                const Mesh* mesh, const Mat4* viewProj, const Mat4* lightViewProj,
                AssetManager* assetManager, World* world);
void destroyRenderer(Renderer* r);

#endif
