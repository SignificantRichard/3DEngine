require("./source/lua/rchlib")

function Preframe(dt)
    
end

function OnFrame(dt)
    
end

function OnInput(inputTable, dt)
    world.character.movementDirection.x = 0
    world.character.movementDirection.z = 0
    world.character.rotationDirection.x = 0
    world.character.rotationDirection.y = 0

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

    if IsKeyHeld(Keycode.KEYCODE_SPACE, inputTable) and world.character.touchingGround then
        world.character.velocity.y = 0.2
    end

    if IsKeyHeld(Keycode.KEYCODE_LSHIFT, inputTable) and world.character.touchingGround then
        world.character.speed = 3
    else
        world.character.speed = 1
    end

    if IsKeyHeld(Keycode.KEYCODE_LCTRL, inputTable) then
        world.character.hipHeight = 5
    else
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

    if IsKeyHeld(Keycode.KEYCODE_P, inputTable) then -- debug
        world.character.position.x = 0
        world.character.position.y = 0
        world.character.position.z = 0
        world.character.velocity.x = 0
        world.character.velocity.y = 0
        world.character.velocity.z = 0
    end
end