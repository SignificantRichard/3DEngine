#ifndef FILES_H
#define FILES_H

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

typedef struct {
    uint8_t* content;
    size_t size;
} BinaryFileContents;

typedef struct {
    char* content;
    size_t size;
} TextFileContents;

BinaryFileContents readBinFromFile(const char* fileName);
TextFileContents readTxtFromFile(const char* fileName);
void destroyTxtFileContents(TextFileContents cont);

#endif