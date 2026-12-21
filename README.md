# 3D Game Engine

## Rundown
This is a 3D engine designed to be scripted in lua. It is designed to be bare bones as to allow for ground up development.

## Supports (out of box)
- raycasting (**NOT** raytracing)
- collisions
- acceleraction based movement
- GLSL shaders
- lua obfuscation
- lua scripting
- C scripting

## Requirements
- gcc/clang
- SDL3 (see https://github.com/libsdl-org/SDL/releases)
- python
    - PIL
    - trimesh
    - numpy
    - os
    - struct
- lua

## Recommendations
- 3D modelling software capable of producing wavefront files
    - other file formats can be used for .mdl files, but wavefront is best
- msys2 for compiling for windows (including cross compile)
    - script will pull package automatically.
- the shell script for compiling will compile for your platform
    - **note:** OSX is not tested.
    - **note:** compiling is not the same as shipping, shipped code is handled by the pack script
    - **note:** Windows terminal can run bash scripts for some reason, so I'm not making batch scripts

## Why
- because I can

## Support
- This is free hobbyware, don't expect any

## Also see:
2D engine <br> 
[![GitHub](https://img.shields.io/badge/github-%23121011.svg?style=logo&logo=github&logoColor=white)](https://github.com/SignificantRichard/2D-Engine)

![Build Status]( https://img.shields.io/badge/build-working-green?style=for-the-badge) ![Development]( https://img.shields.io/badge/Development-ongoing-green?style=for-the-badge) ![Caffine Status]( https://img.shields.io/badge/Caffine-ran_out-red?style=for-the-badge)
> <hr><br>2026 Wen Xin Gao.<br><br><br>