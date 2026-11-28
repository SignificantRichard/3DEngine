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
#include "image.h"
#include "asset_manager.h"
#include "mesh.h"
#include "mesh_extended.h"
#include "world.h"
#include "instances.h"
#include "render.h"
#include "ray.h"
#include "ui.h"
#include "ui_render.h"
#include "sound.h"
#include "controller.h"
#include "entry.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#include "settings.h"

static void uploadWorldMeshesToGPU(World* world, SDL_GPUDevice* device) {
    if (!world || !device || world->worldSize <= 0) return;

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        fprintf(stderr, "Failed to acquire command buffer for mesh upload: %s\n", SDL_GetError());
        return;
    }

    SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmd);
    if (!copyPass) {
        fprintf(stderr, "Failed to begin copy pass for mesh upload: %s\n", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }

    for (int i = 0; i < world->worldSize; i++) {
        Mesh* m = &world->meshes[i];
        if (!m->gpuVertices && m->faceAmount > 0) {
            buildMeshGpuVertices(m);
        }
        uploadMeshToGPU(m, device, copyPass);
    }

    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_WaitForGPUIdle(device);
}

static void releaseWorldGPUBuffers(World* world, SDL_GPUDevice* device) {
    if (!world || !device) return;
    for (int i = 0; i < world->worldSize; i++) {
        if (world->meshes[i].gpuVertexBuffer) {
            SDL_ReleaseGPUBuffer(device, world->meshes[i].gpuVertexBuffer);
            world->meshes[i].gpuVertexBuffer = NULL;
        }
    }
}

void gameLoop(lua_State* L, World* world, AssetManager* assetManager, Renderer* gpuRenderer, UiRenderer* uiRenderer) {
    SDL_Gamepad* gamepad = NULL;

    Body player = { .position = blankVector(), .rotation = blankVector(), .movementDirection = blankVector() };
    struct Camera camera = { .position = blankVector(), .rotation = blankVector() };

    bool running = true;

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const double targetFrameSec = (FRAME_RATE > 0.0) ? (1.0 / (double)FRAME_RATE) : 0.0;

    TTF_Font* font = createFirstAvailableFont(14.0f);
    Label fpsLabel = createLabel(font, "FPS: --.-", 8, 8);
    if (gpuRenderer) {
        syncLabelTexture(&fpsLabel, gpuRenderer->device);
    }

    uint64_t frameStart = SDL_GetPerformanceCounter();
    double deltaTimeMs = (targetFrameSec > 0.0) ? (targetFrameSec * 1000.0) : 16.667;
    // uint64_t tick = 0;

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

        { // gravity logic
            Vector origin = createVector(0.0f, 1.0f, 0.0f);
            vectorAdd(&origin, &camera.position);
            RaycastResult ray = raycast(camera.position, createVector(0.0f, player.velocity.y - 20.0f, 0.0f), world);
            
            
            if (ray.hit) {
                int nextY = player.position.y + player.velocity.y;
                int groundY = ray.position.y + player.hipHeight;
                
                if (nextY < groundY || player.velocity.y <= 0 && (groundY - nextY) - player.position.y > player.hipHeight) {
                    player.position.y = groundY;
                }

                player.velocity.y = 0.0f;
                player.touchingGround = 1;

            } else {
                if (player.velocity.y > -TERMINAL_VELOCITY) {
                    player.velocity.y -= GRAVITY * deltaTimeMs * 0.0001f;
                }
                player.touchingGround = 0;
            }

        }

        { // movement direction
            pollInput(&player, deltaTimeMs, gamepad);
            vectorAdd(&player.rotation, &player.rotationDirection);

            if (player.rotation.x > 1.57f) {
                player.rotation.x = 1.57f;
            } else if (player.rotation.x < -1.57f) {
                player.rotation.x = -1.57f;
            }

            const float PLAYER_RADIUS = 1.5f;
            const float EYE_HEIGHT = 2.0f;

            Vector wishDir = blankVector();
            wishDir.x = cosf(player.rotation.y) * player.movementDirection.x + sinf(player.rotation.y) * player.movementDirection.z;
            wishDir.z = -sinf(player.rotation.y) * player.movementDirection.x + cosf(player.rotation.y) * player.movementDirection.z;

            Vector moveXZ = createVector(wishDir.x, 0.0f, wishDir.z);
            float totalDist = vectorMag(moveXZ, blankVector());

            if (totalDist > 0.0001f) {
                float maxSubStep = PLAYER_RADIUS * 0.5f;
                int subSteps = (int)ceilf(totalDist / maxSubStep);
                if (subSteps < 1) subSteps = 1;
                if (subSteps > 8) subSteps = 8;

                Vector stepVec = createVector(moveXZ.x / subSteps, 0.0f, moveXZ.z / subSteps);
                const float fanAngles[] = { 0.0f, -0.5236f, 0.5236f, -1.0472f, 1.0472f }; // 0, +-30 deg, +-60 deg
                const int numAngles = 5;

                for (int s = 0; s < subSteps; s++) {
                    Vector rem = stepVec;

                    for (int iter = 0; iter < 3; iter++) {
                        float remLen = vectorMag(rem, blankVector());
                        if (remLen <= 0.0001f) break;

                        Vector dir = rem;
                        normalizeVector(&dir);

                        float probeReach = PLAYER_RADIUS + remLen;
                        bool foundHit = false;
                        double closestDist = DBL_MAX;
                        Vector bestNormal = blankVector();

                        Vector heights[2] = {
                            createVector(player.position.x, player.position.y - EYE_HEIGHT + 0.3f, player.position.z),
                            createVector(player.position.x, player.position.y - 0.3f, player.position.z)
                        };

                        for (int h = 0; h < 2; h++) {
                            for (int a = 0; a < numAngles; a++) {
                                Vector rayDir = rotateXZ(dir, fanAngles[a]);
                                Vector raySeg = createVector(rayDir.x * probeReach, 0.0f, rayDir.z * probeReach);
                                RaycastResult hit = raycast(heights[h], raySeg, world);

                                if (hit.hit && hit.distance <= probeReach && hit.distance < closestDist) {
                                    closestDist = hit.distance;
                                    bestNormal = hit.normal;
                                    foundHit = true;
                                }
                            }
                        }

                        if (!foundHit) {
                            player.position.x += rem.x;
                            player.position.z += rem.z;
                            rem = blankVector();
                            break;
                        }

                        normalizeVector(&bestNormal);
                        bestNormal.y = 0.0f;
                        normalizeVector(&bestNormal);

                        if (closestDist < (double)PLAYER_RADIUS) {
                            float pushOut = (float)((double)PLAYER_RADIUS - closestDist) + 0.01f;
                            player.position.x += bestNormal.x * pushOut;
                            player.position.z += bestNormal.z * pushOut;
                        }

                        // Remove inward motion along wall normal and advance tangent portion
                        float vn = rem.x * bestNormal.x + rem.z * bestNormal.z;
                        if (vn < 0.0f) {
                            rem.x -= vn * bestNormal.x;
                            rem.z -= vn * bestNormal.z;
                        }

                        // Advance along remaining slide vector up to remaining reach
                        float slideLen = vectorMag(rem, blankVector());
                        if (slideLen > 0.0001f) {
                            player.position.x += rem.x;
                            player.position.z += rem.z;
                            rem = blankVector();
                        }
                    }
                }
            }

            player.position.y += player.velocity.y * deltaTimeMs;

            camera.position = player.position;
            camera.rotation = player.rotation;
        }

        if (player.rotation.x > 1.57) {
            player.rotation.x = 1.57;
        } else if (player.rotation.x < -1.57) {
            player.rotation.x = -1.57;
        }
        camera.rotation = player.rotation;

        { // player element
            Vector lVector = lookVector(camera.rotation);
            linearMult(&lVector, 1.5f);
            Vector rVector = rightVector(camera.rotation);
            linearMult(&rVector, 1.5f);
            Vector uVector = upVector(camera.rotation);
            linearMult(&uVector, 0.5f);
            world->meshes[2].position = camera.position;
            vectorAdd(&world->meshes[2].position, &rVector);
            vectorAdd(&world->meshes[2].position, &lVector);
            vectorAdd(&world->meshes[2].position, &uVector);
            world->meshes[2].rotation = camera.rotation;
        }

        // call lua
        onFrame(L, world, deltaTimeMs);

        renderWorld(gpuRenderer, world, camera, assetManager);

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

        // tick++;
    }

    if (gamepad) {
        SDL_CloseGamepad(gamepad);
    }

    destroyUiRenderer(uiRenderer, gpuRenderer);
    destroyLabel(&fpsLabel, gpuRenderer ? gpuRenderer->device : NULL);
    destroyFont(font);
}

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    lua_State* L;
    L = luaL_newstate();
    luaL_openlibs(L);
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
    if (!initUiRenderer(&uiRenderer, &gpuRenderer, "./source/res/shaders/ui.vert.spv", "./source/res/shaders/mesh.frag.spv", INTERNAL_WIDTH, INTERNAL_HEIGHT)) {
        return 1;
    }

    // set mouse lock
    SDL_SetWindowRelativeMouseMode(window, 1);

    AssetManager assetManager = createAssetManager(gpuRenderer.device);

    World world = createWorld();

    lua_pushlightuserdata(L, &world);
    lua_setglobal(L, "world");

    loadAndAddModel(&world, "./source/res/models/e1m1.mdl");
    loadImageAsset(&assetManager, "./source/res/images/alternate.lif");
    loadAndAddModel(&world, "./source/res/models/cube.mdl");
    loadAndAddModel(&world, "./source/res/models/sword.mdl");
    world.meshes[0].texture = "./source/res/images/alternate.lif";
    world.meshes[1].texture = "./source/res/images/alternate.lif";
    world.meshes[2].texture = "./source/res/images/alternate.lif";
    world.meshes[0].collision = 1;
    world.meshes[1].collision = 1;

    world.meshes[0].position = createVector(0.0f, -20.0f, 0.0f);
    world.meshes[1].position = createVector(0.0f, -10.0f, 0.0f);
    rescaleMesh(&world.meshes[0], 100.0f);

    uploadWorldMeshesToGPU(&world, gpuRenderer.device);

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