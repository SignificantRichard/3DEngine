#ifndef IMAGE_H
#define IMAGE_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "files.h"

#define LIF_BASE_HEADER_LEN   14u
#define LIF_FLAG_CHAIN_BODY   0x0001u
#define LIF_FLAG_G_IN_HEADER  0x0002u
#define LIF_CHAIN_BIT         0x80u
#define LIF_PAYLOAD_MASK      0x7Fu

typedef struct {
    uint32_t* data;
    int width;
    int height;
    int size;
    float brightness;
} Sprite;

enum INTERPOLATION_METHOD {
    NEAREST_NEIGHBOR,
    BILINEAR,
    BICUBIC,
    REPEAT
};

Sprite constructSprite(int width, int height);
uint32_t getPixel(Sprite* sprite, int x, int y);
void setPixel(Sprite* sprite, int x, int y, uint32_t color);
uint32_t makeColor(uint32_t r, uint32_t g, uint32_t b, uint32_t a);
int getColorFragment_BigEndian(uint32_t color, int place);
int getColorFragment(uint32_t color, int place);
Sprite loadImageAsSprite(char* path);
void destroySprite(Sprite* sprite);

#endif