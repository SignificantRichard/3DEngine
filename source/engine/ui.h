#ifndef UI_H
#define UI_H

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#define UI_INVALID_INDEX UINT16_MAX

typedef struct {
    int x;
    int y;
} Vector2D;

typedef struct {
    float x;
    float y;
} Vector2F;

typedef struct {
    Vector2D position;
    Vector2D size;
    Vector2F offset;
    TTF_Font* font;
    char* text;
    SDL_Color color;
    SDL_GPUTexture* gpuTexture;
    bool dirty;
} Label;

typedef struct {
    Vector2D position;
    Vector2D size;
    Vector2F offset;
    SDL_Color color;
    uint8_t borderRadius;
    int16_t padding;
    SDL_GPUTexture* gpuTexture;
} UIBox;

typedef struct {
    Label label;
    UIBox panel;
    Vector2D position;
} UIBoxedLabel;

// Since World is kind of buns, we have this
typedef struct { // a stable index of a ui element. Grab if need to update UI element
    uint16_t index; // index of associated slot
    uint16_t generation; // version of slot
} UIHandle;

typedef struct { // runs along side arrays for stable indexing
    uint16_t denseIndex; // where item sits
    uint16_t generation; // incremented when something is fcrreed
    bool alive; // is this address still alive?
} UISlot;

typedef struct {
    Label* labels;
    UISlot* labelSlots;
    uint16_t* labelSlotToDense;
    uint16_t labelCapacity;
    uint16_t labelSize;

    UIBox* boxes;
    UISlot* boxSlots;
    uint16_t* boxSlotToDense;
    uint16_t boxesCapacity;
    uint16_t boxesSize;

    UIBoxedLabel* boxedLabels;
    UISlot* boxedLabelSlots;
    uint16_t* boxedLabelSlotToDense;
    uint16_t boxedLabelCapacity;
    uint16_t boxedLabelSize;
} UIManager;

static inline UIHandle uiInvalidHandle(void) {
    return (UIHandle){ .index = UI_INVALID_INDEX, .generation = 0 };
}

static inline bool uiHandleIsValid(UIHandle handle) {
    return handle.index != UI_INVALID_INDEX;
}

// Manager
UIManager createUIManager(void);
void destroyUIManager(UIManager* manager, SDL_GPUDevice* device);

UIHandle addLabel(UIManager* manager, Label label);
Label* getLabel(UIManager* manager, UIHandle handle);
bool removeLabel(UIManager* manager, SDL_GPUDevice* device, UIHandle handle);

UIHandle addBox(UIManager* manager, UIBox box);
UIBox* getBox(UIManager* manager, UIHandle handle);
bool removeBox(UIManager* manager, SDL_GPUDevice* device, UIHandle handle);

UIHandle addBoxedLabel(UIManager* manager, UIBoxedLabel boxedLabel);
UIBoxedLabel* getBoxedLabel(UIManager* manager, UIHandle handle);
bool removeBoxedLabel(UIManager* manager, SDL_GPUDevice* device, UIHandle handle);

// TODO add overloading to this because 7 args is unreasonable
UIBoxedLabel createUIBoxedLabel(SDL_GPUDevice* device, TTF_Font* font, const char* text,
                                int x, int y, uint16_t padding, uint8_t borderRadius);

void updateUIBoxedLabel(SDL_GPUDevice* device, UIBoxedLabel* boxLabel); // update the size of the rect

TTF_Font* createFont(const char* fontPath, int fontSize);
void destroyFont(TTF_Font* font);

Label createLabel(TTF_Font* font, const char* text, int x, int y);
bool syncLabelTexture(Label* label, SDL_GPUDevice* device);
void destroyLabel(Label* label, SDL_GPUDevice* device);

TTF_Font* createFirstAvailableFont(float fontSize);
int setLabelText(Label* label, const char* newText);

UIBox createUIBox(int x, int y, int w, int h);
void destroyUIBox(UIBox* box, SDL_GPUDevice* device);

SDL_GPUTexture* uploadSurfaceToGPUTexture(SDL_GPUDevice* device, SDL_Surface* surface,
                                          int* outW, int* outH);

#endif
