-- engine library
require("./source/lua/definitions")

ControllerTranslation = {
    EAST = Keycode.KEYCODE_E,
    SOUTH = Keycode.KEYCODE_SPACE,
    NORTH = Keycode.KEYCODE_F,
    WEST = Keycode.KEYCODE_R,
    DPAD_UP = Keycode.KEYCODE_BLANK, -- TODO: verify names
    DPAD_DOWN = Keycode.KEYCODE_BLANK,
    DPAD_LEFT = Keycode.KEYCODE_BLANK,
    DPAD_RIGHT = Keycode.KEYCODE_BLANK,
    BACK = Keycode.KEYCODE_BLANK,
    MENU = Keycode.KEYCODE_BLANK,
    FORWARD = Keycode.KEYCODE_BLANK,
    LT = Keycode.KEYCODE_BLANK,
    LB = Keycode.KEYCODE_BLANK,
    RT = Keycode.KEYCODE_BLANK,
    RB = Keycode.KEYCODE_BLANK,
}

function CastControllerButtonToKey(button)
    return ControllerButton[button]
end

function CastAllControllerButtonsToInputTable(controllerButtons)
    local changes = {}
    for button, pressed in pairs(controllerButtons) do
        if pressed == true then
            local keycode = CastControllerButtonToKey(button)
            table.insert(changes, keycode)
        end
    end
    return changes
end

function ChangeControllerTranslationType(controllerButton, keycode)
    ControllerTranslation[controllerButton] = keycode
end

function Split(str, by)
    if by == nil or by == "" then
        return nil
    end

    local out = {}
    local start = 1

    while true do
        local found_start, found_end = string.find(str, by, start, true)
        if not found_start then
            table.insert(out, string.sub(str, start))
            break
        end
        table.insert(out, string.sub(str, start, found_start - 1))
        start = found_end + 1
    end

    return out
end

local function printTable(tbl, indent)
    indent = indent or ""
    if type(tbl) ~= "table" then
        print(indent .. tostring(tbl))
        return
    end

    for k, v in pairs(tbl) do
        if type(v) == "table" then
            print(indent .. tostring(k) .. " = {")
            printTable(v, indent .. "  ")
            print(indent .. "}")
        else
            print(indent .. tostring(k) .. " = " .. tostring(v))
        end
    end
end

function PrintWorldMeshes()
    if world == nil then
        print("world is nil")
        return
    end

    local count = world.worldSize or 0
    print("Meshes in world (" .. count .. "):")
    for i = 0, count - 1 do
        local pos = world:getMeshPosition(i)
        print(string.format("  [%d] pos=(%.2f, %.2f, %.2f)", i, pos.x, pos.y, pos.z))
    end
end

local function parseVec3Parts(parts)
    if type(parts) ~= "table" or #parts < 3 then
        return nil
    end
    local x = tonumber(parts[1])
    local y = tonumber(parts[2])
    local z = tonumber(parts[3])
    if not x or not y or not z then
        return nil
    end
    return x, y, z
end

local function parseBoolValue(val)
    if type(val) == "boolean" then
        return val
    end
    local s = tostring(val):lower()
    if s == "1" or s == "true" or s == "yes" then
        return true
    end
    if s == "0" or s == "false" or s == "no" then
        return false
    end
    return nil
end

local function resolveTexturePath(texArg)
    if type(texArg) ~= "string" or texArg == "" then
        return "./source/res/images/default.lif"
    end
    if texArg:find("/") or texArg:find("\\") or texArg:find("%.") then
        return texArg
    end
    return "./source/res/images/" .. texArg .. ".lif"
end

local function applyObjectMutations(meshIndex, mutations)
    if type(mutations) ~= "table" or world == nil then
        return
    end

    if mutations.pos then
        local x, y, z = parseVec3Parts(mutations.pos)
        if x and type(world.setMeshPosition) == "function" then
            world:setMeshPosition(meshIndex, Vector(x, y, z))
        end
    end

    if mutations.rot then
        local rx, ry, rz = parseVec3Parts(mutations.rot)
        if rx and type(world.setMeshRotation) == "function" then
            world:setMeshRotation(meshIndex, Vector(rx, ry, rz))
        end
    end

    if mutations.collide ~= nil then
        local rawCollide = type(mutations.collide) == "table" and mutations.collide[1] or mutations.collide
        local enabled = parseBoolValue(rawCollide)
        if enabled ~= nil and type(world.setMeshCollision) == "function" then
            world:setMeshCollision(meshIndex, enabled)
        end
    end

    if mutations.tex ~= nil then
        local rawTex = type(mutations.tex) == "table" and mutations.tex[1] or mutations.tex
        local texPath = resolveTexturePath(rawTex)
        if type(world.setMeshTexture) == "function" then
            world:setMeshTexture(meshIndex, texPath)
        end
    end

    if mutations.siz ~= nil then
        local rawSize = type(mutations.siz) == "table" and mutations.siz[1] or mutations.siz
        local numSize = tonumber(rawSize)
        if numSize and type(world.rescaleMesh) == "function" then
            world:rescaleMesh(meshIndex, numSize)
        end
    end

    if mutations.alpha ~= nil then
        local rawAlpha = type(mutations.alpha) == "table" and mutations.alpha[1] or mutations.alpha
        local alpha = tonumber(rawAlpha)
        print("raw file alpha:", type(rawAlpha), tostring(rawAlpha))
        print(string.format("mesh=%s raw=%s (%s) alpha=%s",
            tostring(meshIndex), tostring(rawAlpha), type(mutations.alpha), tostring(alpha)))
        if alpha and type(world.setMeshAlpha) == "function" then
            world:setMeshAlpha(meshIndex, alpha)
        end
    end

end

function LoadLevel(fileName, assetManager)
    local file = io.open(fileName, "r")

    if (file == nil) then
        print("level read error")
        return
    end

    io.input(file)

    local objects = {}
    local commentMode = -1
    local verbose = false

    while true do
        local line = file:read("l")
        if line == nil then
            break
        end
        line = line:gsub("\r$", "")

        if line == "comment" then
            commentMode = 1
        elseif line == "verbose" then
            verbose = true
        end

        if commentMode == -1 then
            local args = Split(line, " ")
            if args ~= nil and #args > 0 and args[1] ~= "" then
                if args[1] == "load" and args[2] ~= nil then
                    local kind, name = args[2]:match("^([^=]+)=(.+)$")
                    if kind and name then
                        objects[name] = {
                            kind = kind,
                            name = name,
                            mutations = {}
                        }
                    end
                else
                    if verbose then
                        print("\n")
                        print("action: ", line)
                    end

                    local objName, mutatorKey, rawValue = line:match("^([^%.]+)%.([^=]+)=(.+)$")
                    if objName and mutatorKey and rawValue and objects[objName] then
                        rawValue = rawValue:gsub("\r$", "")
                        local by = Split(rawValue, ",")

                        if verbose then
                            print("\naction: ", line)
                            print("object: ", objName)
                            print("mutator: ", mutatorKey)
                            print("by: ", by)
                        end

                        objects[objName].mutations[mutatorKey] = by
                    end
                end
            end
        end

        if line == "end comment" then
            commentMode = -1
        end
    end

    file:close()

    for item, values in pairs(objects) do
        local index = LoadMesh("./source/res/models/" .. values.kind .. ".mdl", assetManager)

        if index and world then
            local meshIndex = index - 1
            applyObjectMutations(meshIndex, values.mutations)
        end
    end
end