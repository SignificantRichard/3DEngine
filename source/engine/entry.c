// Function that calls lua

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "vector.h"
#include "controller.h"
#include "instances.h"
#include "settings.h"
#include "world.h"

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h> 

void preframe(lua_State* L, World* world, float delta) {
    lua_getglobal(L, "Preframe");

    if (!lua_isfunction(L, -1)) {
        puts("fail");
        lua_pop(L, 1);
        return;
    }

    // push world as user data
    lua_pushlightuserdata(L, world);

    // push 2 cast to num
    lua_pushnumber(L, (lua_Number)delta);

    if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua OnFrame error: %s\n", lua_tostring(L, -1));
        puts("error in OnFrame");
        lua_pop(L, 1); // pop error message
        return;
    }
}

void onFrame(lua_State* L, World* world, float delta) {
    lua_getglobal(L, "OnFrame");

    if (!lua_isfunction(L, -1)) {
        puts("fail");
        lua_pop(L, 1);
        return;
    }

    // push world as user data
    lua_pushlightuserdata(L, world);

    // push 2 cast to num
    lua_pushnumber(L, (lua_Number)delta);

    if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
        fprintf(stderr, "Lua OnFrame error: %s\n", lua_tostring(L, -1));
        puts("error in OnFrame");
        lua_pop(L, 1); // pop error message
        return;
    }
}

void pollInput(Body* body, float delta, SDL_Gamepad* gamepad) {
    const bool *keyStates = SDL_GetKeyboardState(NULL);
    Vector localMovementDirection = blankVector();

    ControllerOutput output = {0};

    getGamepadInputs(&output, gamepad);
    localMovementDirection.x = output.left.x / 0xffff;
    localMovementDirection.z = output.left.y / -0xffff;

    if (keyStates[SDL_SCANCODE_W]) {
        localMovementDirection.z -= 1.0f;
    }
    if (keyStates[SDL_SCANCODE_S]) {
        localMovementDirection.z += 1.0f;
    }
    if (keyStates[SDL_SCANCODE_A]) {
        localMovementDirection.x -= 1.0f;
    }
    if (keyStates[SDL_SCANCODE_D]) {
        localMovementDirection.x += 1.0f;
    }

    if ((keyStates[SDL_SCANCODE_SPACE] || decodeButtonState(&output, SDL_GAMEPAD_BUTTON_SOUTH)) && body->touchingGround) {
        body->velocity.y = JUMP_POWER;
    }

    if (keyStates[SDL_SCANCODE_0]) {
        body->position = blankVector();
        body->rotation = blankVector();
        body->velocity = blankVector();
    }

    if (keyStates[SDL_SCANCODE_9]) {
        body->velocity = createVector(0.0f, 1.0f, 0.0f);
    }

    float speed = WALK_SPEED;
    if (keyStates[SDL_SCANCODE_LSHIFT]) {
        speed = RUN_SPEED;
    }

    if (keyStates[SDL_SCANCODE_LCTRL]) {
        body->hipHeight = 5.0f;
        speed = 0.05f;
    } else {
        body->hipHeight = 10.0f;
    }

    linearMult(&localMovementDirection, delta * speed);
    body->movementDirection = localMovementDirection;

    // backup
    localMovementDirection = blankVector();
    // mouse movement
    Vector mouseDelta = blankVector();

    SDL_GetRelativeMouseState(&mouseDelta.y, &mouseDelta.x);

    localMovementDirection.y = output.right.x / 0xffff;
    localMovementDirection.x = output.right.y / 0xffff;

    if (keyStates[SDL_SCANCODE_UP]) {
        localMovementDirection.x += 1.0f;
    }
    if (keyStates[SDL_SCANCODE_DOWN]) {
        localMovementDirection.x -= 1.0f;
    }
    if (keyStates[SDL_SCANCODE_LEFT]) {
        localMovementDirection.y += 1.0f;
    }
    if (keyStates[SDL_SCANCODE_RIGHT]) {
        localMovementDirection.y -= 1.0f;
    }
    
    // normalizeVector(&mouseDelta);
    linearMult(&mouseDelta, -0.01f);
    linearMult(&localMovementDirection, delta * 0.0025f);
    body->rotationDirection = localMovementDirection;
    vectorAdd(&body->rotation, &mouseDelta);
}