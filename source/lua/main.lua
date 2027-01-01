require("./source/lua/rchlib")
require("./source/lua/definitions")
require("./source/lua/json")

GameSettings = ReadJSON("./source/proj_settings/settings.json")

local CoyoteTimer = 0
local CoyoteTimerLimit = GameSettings.game.enviroment.char.coyote * 16 --frames * ms

local RunSpeed = GameSettings.game.enviroment.char.run
local WalkSpeed = GameSettings.game.enviroment.char.walk
local JumpPower = GameSettings.game.enviroment.char.jump
local TerminalVelocity = GameSettings.game.enviroment.phys.terminal
local Gravity = GameSettings.game.enviroment.phys.gravity

function OnCreate()
    LoadLevel("./source/res/level/level1.lvl", assetManager)
end

function CalcGravity(dt)

    local origin = world.character.position
    local ray = Raycast(origin, Vector(0, world.character.velocity.y - world.character.hipHeight, 0), world)

    if not world.character.touchingGround or world.character.velocity.y < 0 then
        if world.character.velocity.y > -TerminalVelocity then
            world.character.velocity.y = world.character.velocity.y - Gravity * dt
            
            if world.character.velocity.y < -TerminalVelocity then
                world.character.velocity.y = -TerminalVelocity
            end
        end
    end

    local nextY = world.character.position.y + world.character.velocity.y * dt
    local groundY = ray.position.y + world.character.hipHeight

    if ray.hit and world.character.velocity.y <= 0 and nextY <= groundY and (groundY - nextY) <= (world.character.hipHeight + 0.5) then
        world.character.position.y = groundY
        world.character.velocity.y = 0
        world.character.touchingGround = true
    else
        world.character.position.y = nextY
        world.character.touchingGround = false
    end
end

function Preframe(dt)
    if world.character.touchingGround then
        CoyoteTimer = 0
    else
        CoyoteTimer = CoyoteTimer + dt
    end

    -- gravity
    CalcGravity(dt)
end

function OnFrame(dt)
    
end

function OnInput(inputTable, dt, mouseDelta, controllerButtons, leftTrigger, rightTrigger, leftStick, rightStick)
    world.character.movementDirection.x = 0
    world.character.movementDirection.z = 0
    world.character.rotationDirection.x = 0
    world.character.rotationDirection.y = 0

    for _, changes in pairs(CastAllControllerButtonsToInputTable(controllerButtons)) do
        inputTable[changes] = true
    end

    if IsKeyHeld(Keycode.KEYCODE_W, inputTable) then
        world.character.movementDirection.z = -1
    end

    if IsKeyHeld(Keycode.KEYCODE_S, inputTable) then
        world.character.movementDirection.z = 1
    end

    if IsKeyHeld(Keycode.KEYCODE_A, inputTable) then
        world.character.movementDirection.x = -1
    end

    if IsKeyHeld(Keycode.KEYCODE_D, inputTable) then
        world.character.movementDirection.x = 1
    end

    if IsKeyHeld(Keycode.KEYCODE_SPACE, inputTable) and CoyoteTimer < CoyoteTimerLimit then
        world.character.velocity.y = JumpPower
        CoyoteTimer = CoyoteTimerLimit
    end

    if IsKeyHeld(Keycode.KEYCODE_LSHIFT, inputTable) and (world.character.touchingGround or world.character.speed == 3) then
        world.character.speed = RunSpeed
    else
        world.character.speed = WalkSpeed
    end

    if IsKeyHeld(Keycode.KEYCODE_LCTRL, inputTable) then
        world.character.hipHeight = 5
    elseif Raycast(world.character.position, Vector(0, 6, 0), world).hit == false then
        world.character.hipHeight = 10
    end

    if IsKeyHeld(Keycode.KEYCODE_UP, inputTable) then
        world.character.rotationDirection.x = 0.1
    end

    if IsKeyHeld(Keycode.KEYCODE_DOWN, inputTable) then
        world.character.rotationDirection.x = -0.1
    end

    if IsKeyHeld(Keycode.KEYCODE_RIGHT, inputTable) then
        world.character.rotationDirection.y = -0.1
    end

    if IsKeyHeld(Keycode.KEYCODE_LEFT, inputTable) then
        world.character.rotationDirection.y = 0.1
    end

    if leftStick and dt then
        world.character.movementDirection.x = world.character.movementDirection.x + leftStick.x
        world.character.movementDirection.z = world.character.movementDirection.z + leftStick.y
    end

    if rightStick and dt then
        camera.rotation.y = camera.rotation.y + (mouseDelta.x + rightStick.x * 10) / -10 / dt
        camera.rotation.x = camera.rotation.x + (mouseDelta.y + rightStick.y * 10) / -10 / dt
    elseif dt then
        camera.rotation.y = camera.rotation.y + mouseDelta.x / -10 / dt
        camera.rotation.x = camera.rotation.x + mouseDelta.y / -10 / dt
    end

    if IsKeyHeld(Keycode.KEYCODE_P, inputTable) then -- debug
        world.character.position.x = 0
        world.character.position.y = 0
        world.character.position.z = 0
        world.character.velocity.x = 0
        world.character.velocity.y = 0
        world.character.velocity.z = 0
    end
end
