#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include "image.h"
#include "files.h"

// NOTE: .lif in it's current format has a out of bounds exception and only supports 256 colors.
// Need to update the format

static inline int clamp(int val, int min, int max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

static inline uint8_t clampColor(float val) {
    if (val < 0.0f) return 0;
    if (val > 255.0f) return 255;
    return (uint8_t)val;
}

static float cubicWeight(float x) {
    x = fabsf(x);
    if (x <= 1.0f) {
        return 1.5f * x * x * x - 2.5f * x * x + 1.0f;
    } else if (x < 2.0f) {
        return -0.5f * x * x * x + 2.5f * x * x - 4.0f * x + 2.0f;
    }
    return 0.0f;
}


Sprite constructSprite(int width, int height) {
    Sprite sprite;
    sprite.width = width;
    sprite.height = height;
    sprite.size = width * height;
    sprite.brightness = 1.0f;
    
    sprite.data = (uint32_t*)malloc(sprite.size * sizeof(uint32_t));

    for (int i = 0; i < sprite.size; i++) {
        sprite.data[i] = makeColor(255, 255, 255, 255);
    }

    return sprite;
}

uint32_t getPixel(Sprite* sprite, int x, int y) {
    return sprite->data[y * sprite->width + x];
}


void setPixel(Sprite* sprite, int x, int y, uint32_t color) {
    sprite->data[y * sprite->width + x] = color;
}

uint32_t makeColor(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    uint32_t color = 0;
    
    r <<= 24;
    g <<= 16;
    b <<= 8;
    r |= g;
    r |= b;
    r |= a;

    color |= r;
    return color;
}

int getColorFragment(uint32_t color, int place) {
    // 0a 1g 2b 3a
    color >>= place * 8;
    // mask
    color &= 0x000000ff;
    return (int)color;
}

Sprite loadImageAsSprite(char* path) {
    BinaryFileContents imageData = readBinFromFile(path);
    if (imageData.content == NULL || imageData.size == 0) {
        fprintf(stderr, "Failed to read image file: %s\n", path);
        return constructSprite(0, 0);
    }

    // uint16_t headerLength = (imageData.content[0] << 8) + imageData.content[1];
    uint8_t widthLength = imageData.content[2];
    uint8_t heightLength = imageData.content[3];

    uint16_t width = 0;
    uint16_t height = 0;

    int idx = 4;
    for (int i = 0; i < widthLength; i++) {
        width = (width << 8) + imageData.content[idx++];
    }
    for (int i = 0; i < heightLength; i++) {
        height = (height << 8) + imageData.content[idx++];
    }
    
    // Read alpha flag (0 means alpha is enabled in your encoder script)
    uint8_t alphaEnabled = imageData.content[idx++];

    Sprite sprite = constructSprite(width, height);

    // Each palette entry is 4 bytes (RGBA) if alpha is enabled, or 3 bytes (RGB) if disabled
    int bytesPerPaletteEntry = (alphaEnabled == 0) ? 4 : 3;
    uint8_t* palette = &imageData.content[idx];

    // Compute color table offset robustly using total file size and dimensions
    int colorTableOffset = imageData.size - (width * height);

    for (int i = 0; i < width * height; i++) {
        if (colorTableOffset + i >= imageData.size) break;

        uint8_t paletteIndex = imageData.content[colorTableOffset + i];
        int a = (bytesPerPaletteEntry == 4) ? palette[paletteIndex * bytesPerPaletteEntry + 0] : 255;
        int b = palette[paletteIndex * bytesPerPaletteEntry + 1];
        int g = palette[paletteIndex * bytesPerPaletteEntry + 2];
        int r = palette[paletteIndex * bytesPerPaletteEntry + 3];

        uint32_t color = makeColor(r, g, b, a);
        int x = i % width;
        int y = i / width;
        setPixel(&sprite, x, y, color);
    }

    // Free the raw file content buffer to prevent memory leaks
    free(imageData.content);

    return sprite;
}

void destroySprite(Sprite* sprite) {
    free(sprite->data);
}