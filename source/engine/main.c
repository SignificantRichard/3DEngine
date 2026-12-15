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
#include "physics.h"
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#include "settings.h"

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

    for (uint32_t m = 0; m < world->worldSize; m++) {
        Mesh* candidate = &world->meshes[m];
        if (candidate == playerMesh || !candidate->collision) {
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

static bool meshWithinMoveReach(const Mesh* m, Vector pos, Vector delta, float reachRadius) {
    if (!m || !m->collision || !m->faces || m->faceAmount <= 0) {
        return false;
    }
    float dx = m->position.x - (pos.x + delta.x * 0.5f);
    float dy = m->position.y - (pos.y + delta.y * 0.5f);
    float dz = m->position.z - (pos.z + delta.z * 0.5f);
    float moveRad = 0.5f * sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    float r = reachRadius + moveRad + 8.0f; // generous margin for large/offset meshes like fences
    return (dx * dx + dy * dy + dz * dz) <= (r * r);
}

void plrCollisionCheck(World* world, Body* player, float totalDist, Vector moveXZ) {
    if (!world || !player || !player->model || totalDist <= 0.0001f) {
        return;
    }

    Mesh* playerMesh = player->model;
    Vector origMeshPos = playerMesh->position;
    playerMesh->position = player->position;

    bool blockedFull = false;
    for (uint32_t m = 0; m < world->worldSize; m++) {
        Mesh* candidate = &world->meshes[m];
        if (candidate == playerMesh || !candidate->collision) {
            continue;
        }
        if (!meshWithinMoveReach(candidate, player->position, moveXZ, 2.0f)) {
            continue;
        }
        if (modelsCollideBetweenSteps(playerMesh, moveXZ, candidate, blankVector())) {
            blockedFull = true;
            break;
        }
    }

    if (!blockedFull) {
        player->position.x += moveXZ.x;
        player->position.z += moveXZ.z;
        playerMesh->position = origMeshPos;
        return;
    }

    // Fallback: try X and Z separately only when combined movement hits
    Vector nextPos = player->position;
    tryMoveAxis(world, playerMesh, &nextPos, moveXZ.x, 0.0f);
    tryMoveAxis(world, playerMesh, &nextPos, 0.0f, moveXZ.z);

    player->position.x = nextPos.x;
    player->position.z = nextPos.z;
    playerMesh->position = origMeshPos;
}


static MeshHandle spawnPhysicsCube(World* world, AssetManager* assetManager, Vector spawnPos, float mass) {
    MeshHandle invalid = { UINT32_MAX, 0 };
    if (!world || !assetManager) {
        return invalid;
    }

    int cubeMeshIdx = loadAndAddModel(world, assetManager, "./source/res/models/cube.mdl");
    if (cubeMeshIdx < 0 || (uint32_t)cubeMeshIdx >= world->pointerSize) {
        return invalid;
    }

    MeshHandle cubeHandle = {
        .slotIndex = (uint32_t)cubeMeshIdx,
        .generation = world->meshPointers[cubeMeshIdx].generation
    };

    Mesh* cubeWorldMesh = getMeshFromWorld(world, cubeHandle);
    if (cubeWorldMesh) {
        rescaleMesh(cubeWorldMesh, 10.0f);
        buildMeshGpuVertices(cubeWorldMesh);
        cubeWorldMesh->position = spawnPos;
        cubeWorldMesh->collision = 1;
    }

    PhysicsObject cubePhys = createPhysicsObject(world, cubeHandle, Classic, mass);
    cubePhys.position = spawnPos;
    cubePhys.rotation = createVector(45.f, 0.f, 0.f);
    cubePhys.mass = 0.1f;
    if (addPhysicsObjectToWorld(world, &cubePhys) < 0) {
        return invalid;
    }

    return cubeHandle;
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
    MeshHandle playerMeshHandle = { UINT32_MAX, 0 };
    if (playerMeshIdx >= 0 && (uint32_t)playerMeshIdx < world->pointerSize) {
        playerMeshHandle.slotIndex = (uint32_t)playerMeshIdx;
        playerMeshHandle.generation = world->meshPointers[playerMeshHandle.slotIndex].generation;
        player.model = getMeshFromWorld(world, playerMeshHandle);
    }

    // TEST
    spawnPhysicsCube(world, assetManager, createVector(0.0f, 100.0f, 0.0f), 1.0f);

    player.model = getMeshFromWorld(world, playerMeshHandle);

    PlayerPhysicsRig plrRig = {0};
    plrRig.bodyPhys = createPhysicsObject(world, playerMeshHandle, Classic, 180.0f);
    plrRig.bodyPhys.position = player.position;
    plrRig.bodyPhys.hasMesh = (player.model != NULL);
    if (player.model) {
        plrRig.bodyPhys.mesh = *player.model;
    }
    plrRig.worldPhysIndex = addPhysicsObjectToWorld(world, &plrRig.bodyPhys);

    Camera camera = { .position = blankVector(), .rotation = blankVector() };

    pushLuaCamera(L, &camera);
    lua_setglobal(L, "camera");

    world->character = &player;

    bool running = true;

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const double targetFrameSec = (FRAME_RATE > 0.0) ? (1.0 / (double)FRAME_RATE) : 0.0;

    uint64_t frameStart = SDL_GetPerformanceCounter();
    double deltaTimeMs = (targetFrameSec > 0.0) ? (targetFrameSec * 1000.0) : 16.667;

    TTF_Font* defaultFont = createFirstAvailableFont(128);
    lua_pushlightuserdata(L, defaultFont);
    lua_setglobal(L, "defaultFont");

    UIManager uiManager = createUIManager();
    pushLuaUIManager(L, &uiManager, gpuRenderer->device);
    lua_setglobal(L, "uiManager");

    onLoad(L);
    uploadWorldMeshesToGPU(world, gpuRenderer->device);

    while (running) {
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

        float frameDt = (float)(deltaTimeMs * 0.001);
        if (frameDt > 0.05f) frameDt = 0.05f; // clamp spike on frame stalls

        {
            Vector origin = createVector(player.position.x, player.position.y + 1.0f, player.position.z);
            RaycastResult ray = raycast(origin, createVector(0.0f, player.velocity.y * frameDt - 20.0f, 0.0f), world);

            if (!player.touchingGround || player.velocity.y < 0.0f) {
                if (player.velocity.y > -TERMINAL_VELOCITY) {
                    player.velocity.y -= GRAVITY * frameDt;
                    if (player.velocity.y < -TERMINAL_VELOCITY) {
                        player.velocity.y = -TERMINAL_VELOCITY;
                    }
                }
            }

            float nextY = player.position.y + player.velocity.y * frameDt;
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

            if (camera.rotation.x > 1.57f) {
                camera.rotation.x = 1.57f;
            } else if (camera.rotation.x < -1.57f) {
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

            if (totalDist > 0.0001f) {
                plrCollisionCheck(world, &player, totalDist, moveXZ);
            }

            camera.position = player.position;

            Vector plrStepVel = createVector(
                wishDir.x * player.speed,
                player.velocity.y,
                wishDir.z * player.speed
            );

            if (camera.rotation.x > 1.57f) {
                camera.rotation.x = 1.57f;
            } else if (camera.rotation.x < -1.57f) {
                camera.rotation.x = -1.57f;
            }
            player.rotation.z = camera.rotation.z;

            player.model = getMeshFromWorld(world, playerMeshHandle);
            if (player.model != NULL) {
                player.model->position = player.position;
                player.model->rotation = player.rotation;

                if (plrRig.worldPhysIndex >= 0 &&
                    (uint32_t)plrRig.worldPhysIndex < world->physicsObjectCount) {
                    PhysicsObject* wPlrPhys = &world->physicsObjects[plrRig.worldPhysIndex];
                    wPlrPhys->position = player.position;
                    wPlrPhys->rotation = player.rotation;
                    wPlrPhys->velocity = plrStepVel;
                    wPlrPhys->mesh = *player.model;
                    wPlrPhys->mesh.position = player.position;
                    wPlrPhys->mesh.rotation = player.rotation;
                    wPlrPhys->hasMesh = true;
                }
            }
        }

        // Step physics solver and keep player mesh pointer fresh after any world reallocs
        calculatePhysics(world, (double)frameDt);
        player.model = getMeshFromWorld(world, playerMeshHandle);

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

    lua_State* L = luaL_newstate();
    registerLuaTypes(L);
    luaL_openlibs(L);

    registerEngineLua(L);
    luaL_dofile(L, "./source/lua/main.lua");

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