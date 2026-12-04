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

static Face worldFaceFromMesh(const Mesh* mesh, int faceIdx, Vector outVerts[3]) {
    const Face* src = &mesh->faces[faceIdx];
    outVerts[0] = transformPointLocalToWorld(*src->a, mesh);
    outVerts[1] = transformPointLocalToWorld(*src->b, mesh);
    outVerts[2] = transformPointLocalToWorld(*src->c, mesh);

    Face wf = {
        .a = &outVerts[0],
        .b = &outVerts[1],
        .c = &outVerts[2],
        .hasUVs = src->hasUVs
    };
    return wf;
}

static void buildHorizontalProbeQuad(float px, float y, float pz, float r,
                                     Vector verts[4], Face tris[2]) {
    verts[0] = createVector(px - r, y, pz - r);
    verts[1] = createVector(px + r, y, pz - r);
    verts[2] = createVector(px + r, y, pz + r);
    verts[3] = createVector(px - r, y, pz + r);

    tris[0] = (Face){ .a = &verts[0], .b = &verts[1], .c = &verts[2], .hasUVs = false };
    tris[1] = (Face){ .a = &verts[0], .b = &verts[2], .c = &verts[3], .hasUVs = false };
}

static bool playerVolumeCollidesWorld(const World* world, const Body* player,
                                        Vector testPos, float radius, float eyeHeight) {
    Vector probeVerts[8];
    Face probeTris[4];

    float footY = testPos.y - eyeHeight + 0.15f;
    float midY  = testPos.y - (eyeHeight * 0.5f);

    buildHorizontalProbeQuad(testPos.x, footY, testPos.z, radius, &probeVerts[0], &probeTris[0]);
    buildHorizontalProbeQuad(testPos.x, midY,  testPos.z, radius, &probeVerts[4], &probeTris[2]);

    for (int m = 0; m < world->worldSize; m++) {
        const Mesh* mesh = &world->meshes[m];
        if (!mesh->collision) continue;
        if (player->model && mesh == player->model) continue;

        for (int f = 0; f < mesh->faceAmount; f++) {
            Vector wVerts[3];
            Face wFace = worldFaceFromMesh(mesh, f, wVerts);

            for (int p = 0; p < 4; p++) {
                if (facesCollided(probeTris[p], wFace)) {
                    return true;
                }
            }
        }
    }

    return false;
}
void plrCollisionCheck(World* world, Body* player, float PLAYER_RADIUS,
                       float EYE_HEIGHT, float totalDist, Vector moveXZ) {
    if (!world || !player) return;

    float maxSubStep = PLAYER_RADIUS * 0.5f;
    if (maxSubStep <= 0.0001f) maxSubStep = 0.25f;

    int subSteps = (int)ceilf(totalDist / maxSubStep);
    if (subSteps < 1) subSteps = 1;
    if (subSteps > 8) subSteps = 8;

    float dx = (moveXZ.x / (float)subSteps);
    float dz = (moveXZ.z / (float)subSteps);

    for (int s = 0; s < subSteps; s++) {
        Vector candidate = player->position;
        candidate.x += dx;
        if (!playerVolumeCollidesWorld(world, player, candidate, PLAYER_RADIUS, EYE_HEIGHT)) {
            player->position.x = candidate.x;
        }

        candidate = player->position;
        candidate.z += dz;
        if (!playerVolumeCollidesWorld(world, player, candidate, PLAYER_RADIUS, EYE_HEIGHT)) {
            player->position.z = candidate.z;
        }
    }
}

void gameLoop(lua_State* L, World* world, AssetManager* assetManager, Renderer* gpuRenderer, UiRenderer* uiRenderer) {
    SDL_Gamepad* gamepad = NULL;

    Body player = { .position = blankVector(), .rotation = blankVector(), .movementDirection = blankVector(), .speed = 0.0f };
    
    int playerMeshIdx = loadAndAddModel(world, assetManager, "./source/res/models/capsole.mdl");
    player.model = &world->meshes[playerMeshIdx];
    
    struct Camera camera = { .position = blankVector(), .rotation = blankVector() };

    world->character = &player;

    bool running = true;

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const double targetFrameSec = (FRAME_RATE > 0.0) ? (1.0 / (double)FRAME_RATE) : 0.0;

    uint64_t frameStart = SDL_GetPerformanceCounter();
    double deltaTimeMs = (targetFrameSec > 0.0) ? (targetFrameSec * 1000.0) : 16.667;
    
    // uint64_t tick = 0;

    // add ui elements (test)
    TTF_Font* defaultFont = createFirstAvailableFont(128);
    Label label = createLabel(defaultFont, "TEST", 0, 0);
    bool synced = syncLabelTexture(&label, gpuRenderer->device);

    if (synced) {
        puts("Synced and created");
    }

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
            Vector origin = createVector(player.position.x, player.position.y + 1.0f, player.position.z);
            RaycastResult ray = raycast(origin, createVector(0.0f, player.velocity.y - 20.0f, 0.0f), world);

            if (ray.hit) {
                float nextY = player.position.y + player.velocity.y;
                float groundY = ray.position.y + player.hipHeight;

                if (nextY <= groundY && (groundY - nextY) <= (player.hipHeight + 0.5f)) {
                    player.position.y = groundY;
                    player.velocity.y = 0.0f;
                    player.touchingGround = 1;
                } else {
                    if (player.velocity.y > -TERMINAL_VELOCITY) {
                        player.velocity.y -= GRAVITY * deltaTimeMs * 0.0001f;
                    }
                    player.touchingGround = 0;
                }
            } else {
                if (player.velocity.y > -TERMINAL_VELOCITY) {
                    player.velocity.y -= GRAVITY * deltaTimeMs * 0.0001f;
                }
                player.touchingGround = 0;
            }
        }

        { // movement direction
            pollInput(L, &player, deltaTimeMs, gamepad);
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
            linearMult(&moveXZ, player.speed);
            float totalDist = vectorMag(moveXZ, blankVector());

            if (totalDist <= 0.0001f) {
                goto SKIP_MOVEMENT;
            }

            plrCollisionCheck(world, &player, PLAYER_RADIUS, EYE_HEIGHT, totalDist, moveXZ);

            SKIP_MOVEMENT:

            player.position.y += player.velocity.y * deltaTimeMs;

            camera.position = player.position;
            camera.rotation = player.rotation;

            // set model position to player position

        }

        if (player.rotation.x > 1.57) {
            player.rotation.x = 1.57;
        } else if (player.rotation.x < -1.57) {
            player.rotation.x = -1.57;
        }
        camera.rotation = player.rotation;

        // call lua
        onFrame(L, world, deltaTimeMs);

        world->meshes[playerMeshIdx].position = player.position;
        player.model = &world->meshes[playerMeshIdx];

        SDL_GPUCommandBuffer* cmd = NULL;
        SDL_GPUTexture* swapchain = NULL;
        Uint32 fbW = 0, fbH = 0;

        if (beginWorldRender(gpuRenderer, world, camera, assetManager, &cmd, &swapchain, &fbW, &fbH)) {
            setUiViewportSize(uiRenderer, (float)fbW, (float)fbH);
            renderLabelGPU(uiRenderer, gpuRenderer, cmd, swapchain, &label);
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

        // tick++;
    }

    if (gamepad) {
        SDL_CloseGamepad(gamepad);
    }

    destroyUiRenderer(uiRenderer, gpuRenderer);
    destroyLabel(&label, gpuRenderer ? gpuRenderer->device : NULL);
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