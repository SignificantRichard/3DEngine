require("./source/lua/rchlib")

function OnCreate()
    LoadLevel("./source/res/level/level1.lvl", assetManager)
    -- Basic label at (0, 0) using defaultFont
    local title = uiManager:createLabel("Text", 0, 0)
end

function Preframe(dt)
    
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

    if IsKeyHeld(Keycode.KEYCODE_SPACE, inputTable) and world.character.touchingGround then
        world.character.velocity.y = 30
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
