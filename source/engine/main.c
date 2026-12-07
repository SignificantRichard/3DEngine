/**
 * @file main.c
 * @author Wen Xin Gao (gaowenxin2007@gmail.com)
 * @brief 
 * @version 0.2
 * @date 2026-11-26
 */

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <float.h>
#include "asset_manager.h"
#include "mesh.h"
#include "mesh_extended.h"
#include "world.h"
#include "instances.h"
#include "render.h"
#include "ray.h"
#include "ui.h"
#include "ui_render.h"
// #include "sound.h"
#include "controller.h"
#include "entry.h"
#include "lua_bindings.h"
#include "face.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#include "settings.h"

static Vector transformPointLocalToWorld(Vector p, const Mesh* mesh) {
    float s = (mesh->scale != 0.0f) ? mesh->scale : 1.0f;
    Vector out = createVector(p.x * s, p.y * s, p.z * s);

    /* Apply XYZ rotation matching buildModelMatrix in render.c */
    float cx = cosf(mesh->rotation.x), sx = sinf(mesh->rotation.x);
    float cy = cosf(mesh->rotation.y), sy = sinf(mesh->rotation.y);
    float cz = cosf(mesh->rotation.z), sz = sinf(mesh->rotation.z);

    /* Rx */
    float y1 = out.y * cx - out.z * sx;
    float z1 = out.y * sx + out.z * cx;
    out.y = y1;
    out.z = z1;

    /* Ry */
    float x2 = out.x * cy + out.z * sy;
    float z2 = -out.x * sy + out.z * cy;
    out.x = x2;
    out.z = z2;

    /* Rz */
    float x3 = out.x * cz - out.y * sz;
    float y3 = out.x * sz + out.y * cz;
    out.x = x3;
    out.y = y3;

    out.x += mesh->position.x;
    out.y += mesh->position.y;
    out.z += mesh->position.z;
    return out;
}

static bool facesCollideBetweenSteps(
    const Mesh* meshA, Face faceA, Vector deltaA,
    const Mesh* meshB, Face faceB, Vector deltaB
) {
    if (!meshA || !meshB || !faceA.a || !faceA.b || !faceA.c || !faceB.a || !faceB.b || !faceB.c) {
        return false;
    }

    Vector a0 = transformPointLocalToWorld(*faceA.a, meshA);
    Vector a1 = transformPointLocalToWorld(*faceA.b, meshA);
    Vector a2 = transformPointLocalToWorld(*faceA.c, meshA);

    Vector b0 = transformPointLocalToWorld(*faceB.a, meshB);
    Vector b1 = transformPointLocalToWorld(*faceB.b, meshB);
    Vector b2 = transformPointLocalToWorld(*faceB.c, meshB);

    Face worldA = createFace(&a0, &a1, &a2);
    Face worldB = createFace(&b0, &b1, &b2);

    return facesCollidedSwept(worldA, deltaA, worldB, deltaB) != 0;
}

static bool modelsCollideBetweenSteps(
    const Mesh* meshA, Vector deltaA,
    const Mesh* meshB, Vector deltaB
) {
    if (!meshA || !meshB || !meshA->faces || !meshB->faces) {
        return false;
    }

    for (int i = 0; i < meshA->faceAmount; i++) {
        for (int j = 0; j < meshB->faceAmount; j++) {
            if (facesCollideBetweenSteps(meshA, meshA->faces[i], deltaA, meshB, meshB->faces[j], deltaB)) {
                return true;
            }
        }
    }

    return false;
}

static bool tryMoveAxis(
    World* world,
    Mesh* playerMesh,
    Vector* pos,
    float deltaX,
    float deltaZ
) {
    Vector stepDelta = createVector(deltaX, 0.0f, deltaZ);
    if (vectorMag(stepDelta, blankVector()) <= 1e-6f) {
        return false;
    }

    playerMesh->position = *pos;

    for (int m = 0; m < world->worldSize; m++) {
        Mesh* candidate = &world->meshes[m];
        if (!candidate || candidate == playerMesh || !candidate->collision) {
            continue;
        }

        if (modelsCollideBetweenSteps(playerMesh, stepDelta, candidate, blankVector())) {
            return true; // Blocked on this axis
        }
    }

    pos->x += deltaX;
    pos->z += deltaZ;
    return false;
}

void plrCollisionCheck(World* world, Body* player, float totalDist, Vector moveXZ) {
    if (!world || !player || !player->model || totalDist <= 0.0001f) {
        return;
    }

    Mesh* playerMesh = player->model;
    Vector origMeshPos = playerMesh->position;
    Vector nextPos = player->position;

    tryMoveAxis(world, playerMesh, &nextPos, moveXZ.x, 0.0f);
    tryMoveAxis(world, playerMesh, &nextPos, 0.0f, moveXZ.z);

    player->position.x = nextPos.x;
    player->position.z = nextPos.z;
    playerMesh->position = origMeshPos;
}

void gameLoop(lua_State* L, World* world, AssetManager* assetManager, Renderer* gpuRenderer, UiRenderer* uiRenderer) {
    SDL_Gamepad* gamepad = NULL;

    Body player = {
        .position = blankVector(),
        .rotation = blankVector(),
        .movementDirection = blankVector(),
        .velocity = blankVector(),
        .speed = 0.0f,
        .hipHeight = 1.0f,
        .eyeHeight = 1.65f,
        .touchingGround = 0
    };
    
    int playerMeshIdx = loadAndAddModel(world, assetManager, "./source/res/models/capsole.mdl");
    player.model = &world->meshes[playerMeshIdx];
    
    Camera camera = { .position = blankVector(), .rotation = blankVector() };

    pushLuaCamera(L, &camera);
    lua_setglobal(L, "camera");

    world->character = &player;

    bool running = true;

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const double targetFrameSec = (FRAME_RATE > 0.0) ? (1.0 / (double)FRAME_RATE) : 0.0;

    uint64_t frameStart = SDL_GetPerformanceCounter();
    double deltaTimeMs = (targetFrameSec > 0.0) ? (targetFrameSec * 1000.0) : 16.667;
    
    // uint64_t tick = 0;

    // add ui elements (test)
    TTF_Font* defaultFont = createFirstAvailableFont(128);
    lua_pushlightuserdata(L, defaultFont);
    lua_setglobal(L, "defaultFont");

    UIManager uiManager = createUIManager();
    pushLuaUIManager(L, &uiManager, gpuRenderer->device);
    lua_setglobal(L, "uiManager");

    onLoad(L);
    uploadWorldMeshesToGPU(world, gpuRenderer->device);

    while (running) {
        // events and input
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_EVENT_QUIT:
                
                running = false;
                break;
                
                case SDL_EVENT_GAMEPAD_ADDED:
                
                printf("Gamepad added (id=%u)\n", (unsigned)event.gdevice.which);
                fflush(stdout);
                if (!gamepad) {
                    gamepad = SDL_OpenGamepad(event.gdevice.which);
                }
                break;
                
                case SDL_EVENT_GAMEPAD_REMOVED:
                
                if (gamepad && event.gdevice.which == SDL_GetGamepadID(gamepad)) {
                    SDL_CloseGamepad(gamepad);
                    gamepad = getGamepad();
                }
                break;
            }
        }

        preframe(L, world, deltaTimeMs);

        {
            float dt = (float)(deltaTimeMs * 0.001);
            if (dt > 0.05f) dt = 0.05f; // clamp spike on frame stalls

            Vector origin = createVector(player.position.x, player.position.y + 1.0f, player.position.z);
            RaycastResult ray = raycast(origin, createVector(0.0f, player.velocity.y * dt - 20.0f, 0.0f), world);

            if (!player.touchingGround || player.velocity.y < 0.0f) {
                if (player.velocity.y > -TERMINAL_VELOCITY) {
                    player.velocity.y -= GRAVITY * dt;
                    if (player.velocity.y < -TERMINAL_VELOCITY) {
                        player.velocity.y = -TERMINAL_VELOCITY;
                    }
                }
            }

            float nextY = player.position.y + player.velocity.y * dt;
            float groundY = ray.position.y + player.hipHeight;

            if (ray.hit && player.velocity.y <= 0.0f && nextY <= groundY && (groundY - nextY) <= (player.hipHeight + 0.5f)) {
                player.position.y = groundY;
                player.velocity.y = 0.0f;
                player.touchingGround = 1;
            } else {
                player.position.y = nextY;
                player.touchingGround = 0;
            }
        }

        { // movement direction
            pollInput(L, &player, deltaTimeMs, gamepad);
            vectorAdd(&camera.rotation, &player.rotationDirection);

            if (player.rotation.x > 1.57f) {
                camera.rotation.x = 1.57f;
            } else if (player.rotation.x < -1.57f) {
                camera.rotation.x = -1.57f;
            }

            Vector wishDir = blankVector();
            wishDir.x = cosf(camera.rotation.y) * player.movementDirection.x + sinf(camera.rotation.y) * player.movementDirection.z;
            wishDir.z = -sinf(camera.rotation.y) * player.movementDirection.x + cosf(camera.rotation.y) * player.movementDirection.z;

            player.velocity.x = wishDir.x;
            player.velocity.z = wishDir.z;

            Vector moveXZ = createVector(player.velocity.x, 0.0f, player.velocity.z);
            linearMult(&moveXZ, player.speed);
            float totalDist = vectorMag(moveXZ, blankVector());

            if (totalDist <= 0.0001f) {
                goto SKIP_MOVEMENT;
            }

            plrCollisionCheck(world, &player, totalDist, moveXZ);

            SKIP_MOVEMENT:

            camera.position = player.position;
        }

        if (camera.rotation.x > 1.57) {
            camera.rotation.x = 1.57;
        } else if (camera.rotation.x < -1.57) {
            camera.rotation.x = -1.57;
        }
        player.rotation.z = camera.rotation.z;

        world->meshes[playerMeshIdx].position = player.position;
        // call lua
        onFrame(L, world, deltaTimeMs);

        SDL_GPUCommandBuffer* cmd = NULL;
        SDL_GPUTexture* swapchain = NULL;
        Uint32 fbW = 0, fbH = 0;

        if (beginWorldRender(gpuRenderer, world, camera, assetManager, &cmd, &swapchain, &fbW, &fbH)) {
            setUiViewportSize(uiRenderer, (float)fbW, (float)fbH);
            for (int i = 0; i < uiManager.boxesSize; i++) {
                renderUIBox(uiRenderer, gpuRenderer, cmd, swapchain, &uiManager.boxes[i]);
            }
            for (int i = 0; i < uiManager.labelSize; i++) {
                renderLabel(uiRenderer, gpuRenderer, cmd, swapchain, &uiManager.labels[i]);
            }
            for (int i = 0; i < uiManager.boxedLabelSize; i++) {
                renderUIBox(uiRenderer, gpuRenderer, cmd, swapchain, &uiManager.boxedLabels[i].panel);
                renderLabel(uiRenderer, gpuRenderer, cmd, swapchain, &uiManager.boxedLabels[i].label);
            }
            SDL_SubmitGPUCommandBuffer(cmd);
        }

        if (targetFrameSec > 0.0) {
            uint64_t beforeSleep = SDL_GetPerformanceCounter();
            double elapsedSec = (double)(beforeSleep - frameStart) / (double)freq;
            if (targetFrameSec > elapsedSec) {
                double sleepSec = targetFrameSec - elapsedSec;
                if (sleepSec > 0.001) {
                    SDL_Delay((uint32_t)((sleepSec - 0.0005) * 1000.0));
                }
            }
        }

        uint64_t frameEnd = SDL_GetPerformanceCounter();
        deltaTimeMs = ((double)(frameEnd - frameStart) * 1000.0) / (double)freq;
        frameStart = frameEnd;

        player.model = &world->meshes[playerMeshIdx];
    }

    if (gamepad) {
        SDL_CloseGamepad(gamepad);
    }

    destroyUiRenderer(uiRenderer, gpuRenderer);
    destroyFont(defaultFont);
}

static const luaL_Reg engine_funcs[] = {
    {"Raycast", l_raycast},
    {"LoadTexture", l_loadTexture},
    {NULL, NULL}
};

void registerEngineLua(lua_State *L) {
    luaL_newlib(L, engine_funcs);
    lua_setglobal(L, "Engine");
}

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    lua_State* L;
    L = luaL_newstate();
    registerLuaTypes(L);
    luaL_openlibs(L);

    // bind stuff
    registerEngineLua(L);

    luaL_dofile(L,"./source/lua/main.lua");

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
        return 1;
    }

    if (!TTF_Init()) {
        printf("SDL TTF FAILED\n");
        SDL_Quit();
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("Engine", INTERNAL_WIDTH, INTERNAL_HEIGHT, 0);
    if (!window) {
        SDL_Log("Couldn't create window: %s", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    Renderer gpuRenderer;
    if (!initRenderer(&gpuRenderer, window, "./source/res/shaders/mesh.vert.spv", "./source/res/shaders/mesh.frag.spv")) {
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    UiRenderer uiRenderer;
    if (!initUiRenderer(&uiRenderer, &gpuRenderer, "./source/res/shaders/ui.vert.spv", "./source/res/shaders/ui.frag.spv", INTERNAL_WIDTH, INTERNAL_HEIGHT)) {
        return 1;
    }

    // set mouse lock
    SDL_SetWindowRelativeMouseMode(window, 1);

    AssetManager assetManager = createAssetManager(gpuRenderer.device);

    World world = createWorld();

    pushLuaWorld(L, &world);
    lua_setglobal(L, "world");

    pushLuaAssetManager(L, &assetManager);
    lua_setglobal(L, "assetManager");

    gameLoop(L, &world, &assetManager, &gpuRenderer, &uiRenderer);

    releaseWorldGPUBuffers(&world, gpuRenderer.device);
    destroyWorld(L, &world);
    destroyAssetManager(&assetManager);
    destroyRenderer(&gpuRenderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();

    lua_close(L);

    return 0;
}
