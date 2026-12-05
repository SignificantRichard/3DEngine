#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "image.h"
#include "files.h"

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

static uint16_t readU16LE(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t readU32LE(const uint8_t* p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static bool decodeStreamValues(
    const uint8_t* data,
    size_t end,
    size_t* cursor,
    size_t count,
    bool chainEnabled,
    int* outValues
) {
    if (!chainEnabled) {
        if (*cursor + count > end) {
            return false;
        }
        for (size_t i = 0; i < count; i++) {
            outValues[i] = (int)data[(*cursor)++];
        }
        return true;
    }

    for (size_t i = 0; i < count; i++) {
        int acc = 0;
        bool terminated = false;
        while (*cursor < end) {
            uint8_t b = data[(*cursor)++];
            acc = (acc << 7) | (int)(b & LIF_PAYLOAD_MASK);
            if ((b & LIF_CHAIN_BIT) == 0) {
                terminated = true;
                break;
            }
        }
        if (!terminated) {
            return false;
        }
        outValues[i] = acc;
    }
    return true;
}

static bool decodeRleIndexedStream(
    const uint8_t* data,
    size_t end,
    size_t* cursor,
    size_t count,
    bool chainEnabled,
    int* outIndices
) {
    size_t written = 0;
    while (written < count) {
        int pair[2] = {0, 0};
        if (!decodeStreamValues(data, end, cursor, 2, chainEnabled, pair)) {
            return false;
        }
        int runLen = pair[0];
        int indexVal = pair[1];
        if (runLen <= 0 || written + (size_t)runLen > count) {
            return false;
        }
        for (int i = 0; i < runLen; i++) {
            outIndices[written++] = indexVal;
        }
    }
    return true;
}

Sprite constructSprite(int width, int height) {
    Sprite sprite;
    sprite.width = width;
    sprite.height = height;
    sprite.size = width * height;
    sprite.brightness = 1.0f;

    if (sprite.size > 0) {
        sprite.data = (uint32_t*)malloc((size_t)sprite.size * sizeof(uint32_t));
        if (sprite.data) {
            for (int i = 0; i < sprite.size; i++) {
                sprite.data[i] = makeColor(255, 255, 255, 255);
            }
        } else {
            sprite.size = 0;
        }
    } else {
        sprite.data = NULL;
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

    a <<= 24;
    b <<= 16;
    g <<= 8;
    r |= g;
    r |= b;
    r |= a;

    color |= r;
    return color;
}

int getColorFragment(uint32_t color, int place) {
    color >>= (3 - place) * 8;
    color &= 0x000000ff;
    return (int)color;
}

int getColorFragment_BigEndian(uint32_t color, int place) {
    color >>= place * 8;
    color &= 0x000000ff;
    return (int)color;
}

Sprite loadImageAsSprite(char* path) {
    BinaryFileContents imageData = readBinFromFile(path);
    if (imageData.content == NULL || imageData.size < LIF_BASE_HEADER_LEN) {
        fprintf(stderr, "Failed to read or invalid LIF header in: %s\n", path);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    uint16_t headerLen = readU16LE(&imageData.content[0]);
    uint16_t versionCode = readU16LE(&imageData.content[2]);
    uint32_t payloadLen = readU32LE(&imageData.content[4]);
    int width = (int)readU16LE(&imageData.content[8]);
    int height = (int)readU16LE(&imageData.content[10]);
    size_t paletteCount = (size_t)readU16LE(&imageData.content[12]);

    if (headerLen < LIF_BASE_HEADER_LEN || (size_t)headerLen > imageData.size || width <= 0 || height <= 0) {
        fprintf(stderr, "Invalid LIF header or dimensions (%dx%d, hdr=%u) in: %s\n",
                width, height, headerLen, path);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    bool chainEnabled = (versionCode & LIF_FLAG_CHAIN_BODY) != 0;
    bool gInHeader = (versionCode & LIF_FLAG_G_IN_HEADER) != 0;

    const uint8_t* gHeaderPalette = NULL;
    size_t gHeaderCount = 0;
    size_t hdrCursor = LIF_BASE_HEADER_LEN;

    if (gInHeader) {
        if (hdrCursor + 2u > (size_t)headerLen) {
            fprintf(stderr, "Truncated G header in LIF file: %s\n", path);
            free(imageData.content);
            return constructSprite(0, 0);
        }
        gHeaderCount = (size_t)readU16LE(&imageData.content[hdrCursor]);
        hdrCursor += 2u;
        if (hdrCursor + gHeaderCount > (size_t)headerLen) {
            fprintf(stderr, "G header palette exceeds header length in LIF file: %s\n", path);
            free(imageData.content);
            return constructSprite(0, 0);
        }
        gHeaderPalette = &imageData.content[hdrCursor];
    }

    size_t availablePayload = imageData.size - (size_t)headerLen;
    size_t effectivePayloadLen = (size_t)payloadLen <= availablePayload
        ? (size_t)payloadLen
        : availablePayload;

    size_t paletteBytesLen = paletteCount * 2u;
    if (paletteBytesLen > effectivePayloadLen) {
        fprintf(stderr, "Palette size (%zu bytes) exceeds payload (%zu bytes) in: %s\n",
                paletteBytesLen, effectivePayloadLen, path);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    int rbW = (width + 1) / 2;
    int rbH = (height + 1) / 2;
    size_t rbCount = (size_t)rbW * (size_t)rbH;
    size_t pixelCount = (size_t)width * (size_t)height;

    int* rbValues = (int*)malloc(rbCount * sizeof(int));
    int* gValues = (int*)malloc(pixelCount * sizeof(int));
    int* aValues = (int*)malloc(rbCount * sizeof(int));

    if (!rbValues || !gValues || !aValues) {
        fprintf(stderr, "Failed to allocate decode buffers for: %s\n", path);
        free(rbValues);
        free(gValues);
        free(aValues);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    const uint8_t* payload = imageData.content + headerLen;
    const uint8_t* palette = payload;
    size_t bodyCursor = paletteBytesLen;

    bool ok = decodeRleIndexedStream(payload, effectivePayloadLen, &bodyCursor, rbCount, chainEnabled, rbValues);
    if (ok) {
        ok = decodeRleIndexedStream(payload, effectivePayloadLen, &bodyCursor, pixelCount, chainEnabled, gValues);
    }

    bool hasAlpha = false;
    if (ok && bodyCursor < effectivePayloadLen) {
        size_t savedCursor = bodyCursor;
        if (decodeRleIndexedStream(payload, effectivePayloadLen, &bodyCursor, rbCount, chainEnabled, aValues)) {
            hasAlpha = true;
        } else {
            bodyCursor = savedCursor;
        }
    }

    if (!ok) {
        fprintf(stderr, "Failed to decode LIF body stream in: %s\n", path);
        free(rbValues);
        free(gValues);
        free(aValues);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    Sprite sprite = constructSprite(width, height);
    if (!sprite.data) {
        free(rbValues);
        free(gValues);
        free(aValues);
        free(imageData.content);
        return constructSprite(0, 0);
    }

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            size_t pixelIdx = (size_t)y * (size_t)width + (size_t)x;
            size_t rbIdx = (size_t)(y / 2) * (size_t)rbW + (size_t)(x / 2);

            int palIndex = rbValues[rbIdx];
            uint8_t r = 0;
            uint8_t b = 0;

            size_t palByteOffset = (size_t)palIndex * 2u;
            if (palIndex >= 0 && (size_t)palIndex < paletteCount &&
                palByteOffset + 1u < paletteBytesLen) {
                r = palette[palByteOffset];
                b = palette[palByteOffset + 1u];
            }

            uint8_t g = 0;
            if (gInHeader) {
                int gIdx = gValues[pixelIdx];
                if (gIdx >= 0 && (size_t)gIdx < gHeaderCount && gHeaderPalette != NULL) {
                    g = gHeaderPalette[gIdx];
                }
            } else {
                g = (uint8_t)(gValues[pixelIdx] & 0xFF);
            }

            uint8_t a = hasAlpha ? (uint8_t)(aValues[rbIdx] & 0xFF) : 255u;

            setPixel(&sprite, x, y, makeColor(r, g, b, a));
        }
    }

    free(rbValues);
    free(gValues);
    free(aValues);
    free(imageData.content);

    return sprite;
}

void destroySprite(Sprite* sprite) {
    free(sprite->data);
    sprite->data = NULL;
}