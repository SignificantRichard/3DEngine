#ifndef UI_RENDER_H
#define UI_RENDER_H

#include <stdbool.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "ui.h"
#include "render.h"

typedef struct {
    float x;
    float y;
    float u;
    float v;
} UiVertex;

typedef struct {
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUSampler* sampler;
    SDL_GPUBuffer* quadBuffer;
    SDL_GPUTransferBuffer* transferBuffer;
    float screenWidth;
    float screenHeight;
} UiRenderer;

bool initUiRenderer(UiRenderer* ui, Renderer* gpuRenderer,
                    const char* vertSpvPath, const char* fragSpvPath,
                    float screenWidth, float screenHeight);

void setUiViewportSize(UiRenderer* ui, float screenWidth, float screenHeight);

void renderLabel(UiRenderer* ui, Renderer* gpuRenderer,
                    SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain,
                    Label* label);

void destroyUiRenderer(UiRenderer* ui, Renderer* gpuRenderer);

void renderUIBox(UiRenderer* ui, Renderer* gpuRenderer,
                 SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain,
                 UIBox* box);

#endif
