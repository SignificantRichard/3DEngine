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
world = world