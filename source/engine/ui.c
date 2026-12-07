#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"

#define UI_SECTOR_SIZE 32u

UIManager createUIManager(void) {
    UIManager manager = {0};
    return manager;
}

static bool growPool(void** densePtr, UISlot** slotsPtr, uint16_t** slotToDensePtr,
                     size_t elemSize, uint16_t* capacity, uint16_t currentSize) {
    if (!densePtr || !slotsPtr || !slotToDensePtr || !capacity) {
        return false;
    }

    uint32_t nextCap32 = ((uint32_t)currentSize + UI_SECTOR_SIZE) / UI_SECTOR_SIZE * UI_SECTOR_SIZE;
    if (nextCap32 <= *capacity) {
        nextCap32 = (uint32_t)*capacity + UI_SECTOR_SIZE;
    }
    if (nextCap32 >= UINT16_MAX) {
        nextCap32 = UINT16_MAX - 1u;
    }
    if (nextCap32 <= *capacity) {
        return false;
    }

    uint16_t newCap = (uint16_t)nextCap32;

    void* newDense = realloc(*densePtr, elemSize * (size_t)newCap);
    if (!newDense) return false;
    *densePtr = newDense;

    UISlot* newSlots = (UISlot*)realloc(*slotsPtr, sizeof(UISlot) * (size_t)newCap);
    if (!newSlots) return false;
    *slotsPtr = newSlots;

    uint16_t* newSlotToDense = (uint16_t*)realloc(*slotToDensePtr, sizeof(uint16_t) * (size_t)newCap);
    if (!newSlotToDense) return false;
    *slotToDensePtr = newSlotToDense;

    for (uint16_t i = *capacity; i < newCap; ++i) {
        (*slotsPtr)[i].denseIndex = UI_INVALID_INDEX;
        (*slotsPtr)[i].generation = 1;
        (*slotsPtr)[i].alive = false;
        (*slotToDensePtr)[i] = UI_INVALID_INDEX;
    }

    *capacity = newCap;
    return true;
    }

    static uint16_t allocateSlot(UISlot* slots, uint16_t capacity, uint16_t denseIndex) {
        for (uint16_t i = 0; i < capacity; ++i) {
            if (!slots[i].alive) {
                slots[i].alive = true;
                slots[i].denseIndex = denseIndex;
                if (slots[i].generation == 0) {
                    slots[i].generation = 1;
                }
                return i;
            }
        }
        return UI_INVALID_INDEX;
    }

    static void* resolveHandle(void* denseBase, size_t elemSize, uint16_t denseCount,
                            const UISlot* slots, uint16_t capacity, UIHandle handle) {
        if (!denseBase || !slots || !uiHandleIsValid(handle) || handle.index >= capacity) {
            return NULL;
        }
        const UISlot* slot = &slots[handle.index];
        if (!slot->alive || slot->generation != handle.generation || slot->denseIndex >= denseCount) {
            return NULL;
        }
        return (uint8_t*)denseBase + ((size_t)slot->denseIndex * elemSize);
}

static bool removeSwapDense(void* denseBase, size_t elemSize, uint16_t* denseCount,
                            UISlot* slots, uint16_t* slotToDense, uint16_t capacity,
                            UIHandle handle, void* outRemovedElem) {
    if (!denseBase || !denseCount || !slots || !slotToDense ||
        !uiHandleIsValid(handle) || handle.index >= capacity) {
        return false;
        }

        UISlot* slot = &slots[handle.index];
    if (!slot->alive || slot->generation != handle.generation || slot->denseIndex >= *denseCount) {
        return false;
    }

    uint16_t removedDense = slot->denseIndex;
    uint16_t lastDense = (uint16_t)(*denseCount - 1u);

    if (outRemovedElem) {
        memcpy(outRemovedElem, (uint8_t*)denseBase + ((size_t)removedDense * elemSize), elemSize);
    }

    if (removedDense != lastDense) {
        uint8_t* dst = (uint8_t*)denseBase + ((size_t)removedDense * elemSize);
        uint8_t* src = (uint8_t*)denseBase + ((size_t)lastDense * elemSize);
        memcpy(dst, src, elemSize);

        uint16_t movedSlotIdx = slotToDense[lastDense];
        if (movedSlotIdx < capacity) {
            slots[movedSlotIdx].denseIndex = removedDense;
            slotToDense[removedDense] = movedSlotIdx;
        }
    }

    slotToDense[lastDense] = UI_INVALID_INDEX;
    slot->alive = false;
    slot->denseIndex = UI_INVALID_INDEX;
    slot->generation++;
    if (slot->generation == 0) {
        slot->generation = 1;
    }

    (*denseCount)--;
    return true;
}

// Labels
UIHandle addLabel(UIManager* manager, Label label) {
    if (!manager) return uiInvalidHandle();

    if (manager->labelSize >= manager->labelCapacity) {
        if (!growPool((void**)&manager->labels, &manager->labelSlots, &manager->labelSlotToDense,
            sizeof(Label), &manager->labelCapacity, manager->labelSize)) {
            puts("Failed to resize labels");
        return uiInvalidHandle();
            }
    }

    uint16_t denseIdx = manager->labelSize;
    uint16_t slotIdx = allocateSlot(manager->labelSlots, manager->labelCapacity, denseIdx);
    if (slotIdx == UI_INVALID_INDEX) {
        return uiInvalidHandle();
    }

    manager->labels[denseIdx] = label;
    manager->labelSlotToDense[denseIdx] = slotIdx;
    manager->labelSize++;

    return (UIHandle){
        .index = slotIdx,
        .generation = manager->labelSlots[slotIdx].generation
    };
}

Label* getLabel(UIManager* manager, UIHandle handle) {
    if (!manager) return NULL;
    return (Label*)resolveHandle(manager->labels, sizeof(Label), manager->labelSize,
                                    manager->labelSlots, manager->labelCapacity, handle);
}

bool removeLabel(UIManager* manager, SDL_GPUDevice* device, UIHandle handle) {
    if (!manager) return false;
    Label removed = {0};
    if (!removeSwapDense(manager->labels, sizeof(Label), &manager->labelSize,
        manager->labelSlots, manager->labelSlotToDense,
        manager->labelCapacity, handle, &removed)) {
        return false;
        }
        destroyLabel(&removed, device);
    return true;
}

// Boxes
UIHandle addBox(UIManager* manager, UIBox box) {
    if (!manager) return uiInvalidHandle();

    if (manager->boxesSize >= manager->boxesCapacity) {
        if (!growPool((void**)&manager->boxes, &manager->boxSlots, &manager->boxSlotToDense,
            sizeof(UIBox), &manager->boxesCapacity, manager->boxesSize)) {
            puts("Failed to resize boxes");
        return uiInvalidHandle();
            }
    }

    uint16_t denseIdx = manager->boxesSize;
    uint16_t slotIdx = allocateSlot(manager->boxSlots, manager->boxesCapacity, denseIdx);
    if (slotIdx == UI_INVALID_INDEX) {
        return uiInvalidHandle();
    }

    manager->boxes[denseIdx] = box;
    manager->boxSlotToDense[denseIdx] = slotIdx;
    manager->boxesSize++;

    return (UIHandle){
        .index = slotIdx,
        .generation = manager->boxSlots[slotIdx].generation
    };
}

UIBox* getBox(UIManager* manager, UIHandle handle) {
    if (!manager) return NULL;
    return (UIBox*)resolveHandle(manager->boxes, sizeof(UIBox), manager->boxesSize,
                                    manager->boxSlots, manager->boxesCapacity, handle);
}

bool removeBox(UIManager* manager, SDL_GPUDevice* device, UIHandle handle) {
    if (!manager) return false;
    UIBox removed = {0};
    if (!removeSwapDense(manager->boxes, sizeof(UIBox), &manager->boxesSize,
        manager->boxSlots, manager->boxSlotToDense,
        manager->boxesCapacity, handle, &removed)) {
        return false;
        }
        destroyUIBox(&removed, device);
    return true;
}

// Boxed Labels
UIHandle addBoxedLabel(UIManager* manager, UIBoxedLabel boxedLabel) {
    if (!manager) return uiInvalidHandle();

    if (manager->boxedLabelSize >= manager->boxedLabelCapacity) {
        if (!growPool((void**)&manager->boxedLabels, &manager->boxedLabelSlots,
            &manager->boxedLabelSlotToDense, sizeof(UIBoxedLabel),
                        &manager->boxedLabelCapacity, manager->boxedLabelSize)) {
            puts("Failed to resize boxed labels");
        return uiInvalidHandle();
                        }
    }

    uint16_t denseIdx = manager->boxedLabelSize;
    uint16_t slotIdx = allocateSlot(manager->boxedLabelSlots, manager->boxedLabelCapacity, denseIdx);
    if (slotIdx == UI_INVALID_INDEX) {
        return uiInvalidHandle();
    }

    manager->boxedLabels[denseIdx] = boxedLabel;
    manager->boxedLabelSlotToDense[denseIdx] = slotIdx;
    manager->boxedLabelSize++;

    return (UIHandle){
        .index = slotIdx,
        .generation = manager->boxedLabelSlots[slotIdx].generation
    };
}

UIBoxedLabel* getBoxedLabel(UIManager* manager, UIHandle handle) {
    if (!manager) return NULL;
    return (UIBoxedLabel*)resolveHandle(manager->boxedLabels, sizeof(UIBoxedLabel),
                                        manager->boxedLabelSize, manager->boxedLabelSlots,
                                        manager->boxedLabelCapacity, handle);
}

bool removeBoxedLabel(UIManager* manager, SDL_GPUDevice* device, UIHandle handle) {
    if (!manager) return false;
    UIBoxedLabel removed = {0};
    if (!removeSwapDense(manager->boxedLabels, sizeof(UIBoxedLabel), &manager->boxedLabelSize,
        manager->boxedLabelSlots, manager->boxedLabelSlotToDense,
        manager->boxedLabelCapacity, handle, &removed)) {
        return false;
        }
        destroyLabel(&removed.label, device);
    destroyUIBox(&removed.panel, device);
    return true;
}

void destroyUIManager(UIManager* manager, SDL_GPUDevice* device) {
    if (!manager) return;

    for (uint16_t i = 0; i < manager->labelSize; ++i) {
        destroyLabel(&manager->labels[i], device);
    }
    free(manager->labels);
    free(manager->labelSlots);
    free(manager->labelSlotToDense);
    manager->labels = NULL;
    manager->labelSlots = NULL;
    manager->labelSlotToDense = NULL;
    manager->labelSize = 0;
    manager->labelCapacity = 0;

    for (uint16_t i = 0; i < manager->boxesSize; ++i) {
        destroyUIBox(&manager->boxes[i], device);
    }
    free(manager->boxes);
    free(manager->boxSlots);
    free(manager->boxSlotToDense);
    manager->boxes = NULL;
    manager->boxSlots = NULL;
    manager->boxSlotToDense = NULL;
    manager->boxesSize = 0;
    manager->boxesCapacity = 0;

    for (uint16_t i = 0; i < manager->boxedLabelSize; ++i) {
        destroyLabel(&manager->boxedLabels[i].label, device);
        destroyUIBox(&manager->boxedLabels[i].panel, device);
    }
    free(manager->boxedLabels);
    free(manager->boxedLabelSlots);
    free(manager->boxedLabelSlotToDense);
    manager->boxedLabels = NULL;
    manager->boxedLabelSlots = NULL;
    manager->boxedLabelSlotToDense = NULL;
    manager->boxedLabelSize = 0;
    manager->boxedLabelCapacity = 0;
}

// Text box with background
UIBoxedLabel createUIBoxedLabel(SDL_GPUDevice* device, TTF_Font* font, const char* text,
                                int x, int y, uint16_t padding, uint8_t borderRadius) {
    UIBoxedLabel boxLabel = {
        .label = createLabel(font, text, x, y)
    };

    UIBox panel = createUIBox(0, 0, 100, 100);
    panel.borderRadius = borderRadius;
    panel.padding = padding;
    boxLabel.panel = panel;

    // update panel size
    updateUIBoxedLabel(device, &boxLabel);

    return boxLabel;
}

void updateUIBoxedLabel(SDL_GPUDevice* device, UIBoxedLabel* boxLabel) {
    if (syncLabelTexture(&boxLabel->label, device)) {
        // calculate the offset of the label
        Vector2D lblOffset = (Vector2D){
            boxLabel->panel.padding + boxLabel->position.x,
            boxLabel->panel.padding + boxLabel->position.y
        };

        Vector2D panelSize = (Vector2D){
            boxLabel->panel.padding * 2 + boxLabel->label.size.x,
            boxLabel->panel.padding * 2 + boxLabel->label.size.y
        };

        boxLabel->panel.size = panelSize;
        boxLabel->panel.position = boxLabel->position;
        boxLabel->label.position = lblOffset;
    }
}

// Create a box
UIBox createUIBox(int x, int y, int w, int h) {
    UIBox box = {
        .position     = (Vector2D){ .x = x, .y = y },
        .size         = (Vector2D){ .x = w, .y = h },
        .offset       = (Vector2F){ .x = 0.f, .y = 0.f },
        .color        = (SDL_Color){ 100, 100, 100, 255 },
        .borderRadius = 0,
        .gpuTexture   = NULL
    };
    return box;
}

void destroyUIBox(UIBox* box, SDL_GPUDevice* device) {
    if (!box) return;
    if (device && box->gpuTexture) {
        SDL_ReleaseGPUTexture(device, box->gpuTexture);
        box->gpuTexture = NULL;
    }
}

static char* dupString(const char* src) {
    if (!src) return NULL;
    size_t len = strlen(src) + 1;
    char* copy = (char*)malloc(len);
    if (copy) {
        memcpy(copy, src, len);
    }
    return copy;
}

SDL_GPUTexture* uploadSurfaceToGPUTexture(SDL_GPUDevice* device, SDL_Surface* surface, int* outW, int* outH) {
    if (!device || !surface || surface->w <= 0 || surface->h <= 0) {
        return NULL;
    }

    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ABGR8888);
    if (!rgba) {
        SDL_Log("Failed to convert text surface to ABGR8888: %s", SDL_GetError());
        return NULL;
    }

    Uint32 width = (Uint32)rgba->w;
    Uint32 height = (Uint32)rgba->h;
    Uint32 rowBytes = width * 4u;
    Uint32 totalBytes = rowBytes * height;

    SDL_GPUTextureCreateInfo texInfo = {0};
    texInfo.type = SDL_GPU_TEXTURETYPE_2D;
    texInfo.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texInfo.width = width;
    texInfo.height = height;
    texInfo.layer_count_or_depth = 1;
    texInfo.num_levels = 1;
    texInfo.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;

    SDL_GPUTexture* texture = SDL_CreateGPUTexture(device, &texInfo);
    if (!texture) {
        SDL_Log("Failed to create UI GPU texture: %s", SDL_GetError());
        SDL_DestroySurface(rgba);
        return NULL;
    }

    SDL_GPUTransferBufferCreateInfo xferInfo = {0};
    xferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    xferInfo.size = totalBytes;

    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &xferInfo);
    if (!transfer) {
        SDL_Log("Failed to create UI transfer buffer: %s", SDL_GetError());
        SDL_ReleaseGPUTexture(device, texture);
        SDL_DestroySurface(rgba);
        return NULL;
    }

    uint8_t* mapped = (uint8_t*)SDL_MapGPUTransferBuffer(device, transfer, false);
    if (!mapped) {
        SDL_Log("Failed to map UI transfer buffer: %s", SDL_GetError());
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTexture(device, texture);
        SDL_DestroySurface(rgba);
        return NULL;
    }

    const uint8_t* srcPixels = (const uint8_t*)rgba->pixels;
    for (Uint32 y = 0; y < height; y++) {
        memcpy(mapped + (y * rowBytes), srcPixels + (y * (Uint32)rgba->pitch), rowBytes);
    }

    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        SDL_Log("Failed to acquire command buffer for UI upload: %s", SDL_GetError());
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTexture(device, texture);
        SDL_DestroySurface(rgba);
        return NULL;
    }

    SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmd);
    if (!copyPass) {
        SDL_Log("Failed to begin copy pass for UI upload: %s", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTexture(device, texture);
        SDL_DestroySurface(rgba);
        return NULL;
    }

    SDL_GPUTextureTransferInfo src = {
        .transfer_buffer = transfer,
        .offset = 0,
        .pixels_per_row = width,
        .rows_per_layer = height
    };

    SDL_GPUTextureRegion dst = {
        .texture = texture,
        .mip_level = 0,
        .layer = 0,
        .x = 0,
        .y = 0,
        .z = 0,
        .w = width,
        .h = height,
        .d = 1
    };

    SDL_UploadToGPUTexture(copyPass, &src, &dst, false);
    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_WaitForGPUIdle(device);
    SDL_ReleaseGPUTransferBuffer(device, transfer);

    if (outW) *outW = rgba->w;
    if (outH) *outH = rgba->h;

    SDL_DestroySurface(rgba);
    return texture;
}

TTF_Font* createFont(const char* fontPath, int fontSize) {
    TTF_Font* font = TTF_OpenFont(fontPath, (float)fontSize);
    if (!font) {
        SDL_Log("Failed to load font '%s': %s", fontPath, SDL_GetError());
        return NULL;
    }
    return font;
}

void destroyFont(TTF_Font* font) {
    if (font) {
        TTF_CloseFont(font);
    }
}

Label createLabel(TTF_Font* font, const char* text, int x, int y) {
    Label label = {0};
    label.position   = (Vector2D){ x, y };
    label.offset     = (Vector2F){ 0.0f, 0.0f };
    label.font       = font;
    label.text       = dupString(text ? text : "");
    label.color      = (SDL_Color){ 255, 255, 255, 255 };
    label.gpuTexture = NULL;
    label.dirty      = true;
    return label;
}

bool syncLabelTexture(Label* label, SDL_GPUDevice* device) {
    if (!label || !device) {
        return false;
    }
    if (!label->dirty && label->gpuTexture != NULL) {
        return true;
    }
    if (!label->font || !label->text || label->text[0] == '\0') {
        if (label->gpuTexture) {
            SDL_ReleaseGPUTexture(device, label->gpuTexture);
            label->gpuTexture = NULL;
        }
        label->size = (Vector2D){ 0, 0 };
        label->dirty = false;
        return true;
    }

    SDL_Surface* surf = TTF_RenderText_Blended(label->font, label->text, 0, label->color);
    if (!surf) {
        SDL_Log("Failed to render text surface: %s", SDL_GetError());
        return false;
    }

    int w = 0;
    int h = 0;
    SDL_GPUTexture* newTex = uploadSurfaceToGPUTexture(device, surf, &w, &h);
    SDL_DestroySurface(surf);

    if (!newTex) {
        return false;
    }

    if (label->gpuTexture) {
        SDL_ReleaseGPUTexture(device, label->gpuTexture);
    }

    label->gpuTexture = newTex;
    label->size = (Vector2D){ w, h };
    label->dirty = false;
    return true;
}

void destroyLabel(Label* label, SDL_GPUDevice* device) {
    if (!label) {
        return;
    }

    if (device && label->gpuTexture) {
        SDL_ReleaseGPUTexture(device, label->gpuTexture);
        label->gpuTexture = NULL;
    }

    free(label->text);
    label->text = NULL;
    label->size = (Vector2D){ 0, 0 };
    label->dirty = false;
}

TTF_Font* createFirstAvailableFont(float fontSize) {
    #if defined(_WIN32)
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\arial.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf"
    };
    #elif defined(__APPLE__)
    const char* candidates[] = {
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "/Library/Fonts/Arial.ttf"
    };
    #else
    const char* candidates[] = {
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/liberation2/LiberationSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf"
    };
    #endif

    size_t count = sizeof(candidates) / sizeof(candidates[0]);
    for (size_t i = 0; i < count; ++i) {
        TTF_Font* font = TTF_OpenFont(candidates[i], fontSize);
        if (font) {
            return font;
        }
    }

    SDL_Log("No fallback font found; last error: %s", SDL_GetError());
    return NULL;
}

int setLabelText(Label* label, const char* newText) {
    if (!label || !newText) {
        return 0;
    }

    if (label->text && strcmp(label->text, newText) == 0) {
        return 1;
    }

    char* copy = dupString(newText);
    if (!copy) {
        return 0;
    }

    free(label->text);
    label->text = copy;
    label->dirty = true;
    return 1;
}
