---@meta

---@class Mesh
---@field texture string

---@class Vector
---@field x number
---@field y number
---@field z number

---@class Body
---@field position Vector
---@field velocity Vector
---@field movementDirection Vector
---@field rotation Vector
---@field rotationDirection Vector
---@field touchingGround boolean
---@field hipHeight number

---@class World
---@field meshes Mesh[]
---@field worldSize integer
---@field drawOrder integer[]
---@field character Body

---@type World

---Called automatically when polling input
---@param inputTable table
---@param dt number
---@param mouseDelta Vector
---@param controllerButtons table
---@param leftTrigger integer
---@param rightTrigger integer
---@param leftStick Vector
---@param rightStick Vector
function OnInput(inputTable, dt, mouseDelta, controllerButtons, leftTrigger, rightTrigger, leftStick, rightStick) end

---@class RaycastResult
---@field hit boolean
---@field position Vector
---@field normal Vector
---@field distance number

---@type RaycastResult

---Raycast
---@param origin Vector
---@param direction Vector
---@param world World
---@returns RaycastResult
function Raycast(origin, direction, world) end

---Loads a mesh
---@param world World
---@param path string
function LoadMesh(world, path) end

---@class Engine
---@field LoadMesh function
---@field world World

---@type Engine

---@class AssetManager
---@field meshes table
---@field meshCount integer
---@field images table
---@field imageCount integer

---@type AssetManager

-- shut up
assetManager = assetManager
world = world
Vector = Vector