---@meta

---@class Mesh
---@field texture string

---@class Vector
---@field x number
---@field y number
---@field z number
---@operator add(Vector): Vector
---@operator sub(Vector): Vector
---@operator mul(number|Vector): Vector

---@param x? number
---@param y? number
---@param z? number
---@return Vector
function Vector(x, y, z) end

---@class Body
---@field position Vector
---@field velocity Vector
---@field movementDirection Vector
---@field rotation Vector
---@field rotationDirection Vector
---@field touchingGround boolean
---@field hipHeight number
---@field speed number

---@class World
---@field meshes Mesh[]
---@field worldSize integer
---@field drawOrder integer[]
---@field character Body
---@field rescaleMesh function
---@field setMeshCollision function
---@field setMeshTexture function
---@field setMeshRotation function
---@field setMeshPosition function
---@field getMeshPosition function
---@field getMeshAlpha function
---@field setMeshAlpha function
---@field gameSpace table

---@type World
world = world
World = World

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

---Raycast
---@param origin Vector|table
---@param direction Vector|table
---@param world? World
---@return RaycastResult
function Raycast(origin, direction, world) end

---Loads a mesh
---@param path string
---@param assetManager AssetManager
---@return integer
function LoadMesh(path, assetManager) end

---@class Engine
---@field LoadMesh function
---@field world World

---@type Engine
Engine = Engine

---@class AssetManager
---@field meshes table
---@field meshCount integer
---@field images table
---@field imageCount integer
---@field textureCount integer
local AssetManager = {}

---@param path string
---@return integer
function AssetManager:loadTexture(path) end

---@param path string
---@return integer
function AssetManager:findTexture(path) end

---@param index integer
function AssetManager:removeTexture(index) end

---@type AssetManager
assetManager = assetManager

--[[ ---------------- UI ---------------- ]]

---@alias UIPos2D Vector|{ x: integer, y: integer }|{ [1]: integer, [2]: integer }

---@class TextLabel
---@field x integer
---@field y integer
---@field position Vector
---@field text string
local TextLabelClass = {}

---@overload fun(self: TextLabel, pos: UIPos2D)
---@param x integer
---@param y integer
function TextLabelClass:move(x, y) end

---@class Box
---@field x integer
---@field y integer
---@field w integer
---@field h integer
---@field width integer
---@field height integer
---@field position Vector
---@field borderRadius integer
---@field padding integer
local BoxClass = {}

---@overload fun(self: Box, pos: UIPos2D)
---@param x integer
---@param y integer
function BoxClass:move(x, y) end

---@class BoxedLabel
---@field x integer
---@field y integer
---@field position Vector
---@field text string
local BoxedLabelClass = {}

---@overload fun(self: BoxedLabel, pos: UIPos2D)
---@param x integer
---@param y integer
function BoxedLabelClass:move(x, y) end

---@class UIHandle
---@field valid boolean
local UIHandleClass = {}

---@overload fun(self: UIHandle, pos: UIPos2D)
---@param x integer
---@param y integer
function UIHandleClass:move(x, y) end

---@class UIManager
---@field labelCount integer
---@field boxCount integer
---@field boxedLabelCount integer
local UIManagerClass = {}

---@type UIManager
uiManager = uiManager

---@overload fun(self: UIManager, font: lightuserdata, text?: string, x?: integer, y?: integer): UIHandle
---@overload fun(self: UIManager, fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer): UIHandle
---@param text? string
---@param x? integer
---@param y? integer
---@return UIHandle
function UIManagerClass:createLabel(text, x, y) end

---@param x? integer
---@param y? integer
---@param w? integer
---@param h? integer
---@return UIHandle
function UIManagerClass:createBox(x, y, w, h) end

---@overload fun(self: UIManager, device: lightuserdata, font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): UIHandle
---@overload fun(self: UIManager, font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): UIHandle
---@overload fun(self: UIManager, fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): UIHandle
---@param text? string
---@param x? integer
---@param y? integer
---@param padding? integer
---@param borderRadius? integer
---@return UIHandle
function UIManagerClass:createBoxedLabel(text, x, y, padding, borderRadius) end

---@overload fun(self: UIManager, handle: UIHandle, pos: UIPos2D)
---@param handle UIHandle
---@param x integer
---@param y integer
function UIManagerClass:move(handle, x, y) end

---@param handle UIHandle
---@param device? lightuserdata
---@return boolean
function UIManagerClass:remove(handle, device) end

--[[ ---------------- Global UI Constructors ---------------- ]]

---@overload fun(font: lightuserdata, text?: string, x?: integer, y?: integer): TextLabel
---@overload fun(fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer): TextLabel
---@param text? string
---@param x? integer
---@param y? integer
---@return TextLabel
function CreateLabel(text, x, y) end

---@overload fun(font: lightuserdata, text?: string, x?: integer, y?: integer): TextLabel
---@overload fun(fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer): TextLabel
---@param text? string
---@param x? integer
---@param y? integer
---@return TextLabel
function TextLabel(text, x, y) end

---@param x? integer
---@param y? integer
---@param w? integer
---@param h? integer
---@return Box
function CreateBox(x, y, w, h) end

---@param x? integer
---@param y? integer
---@param w? integer
---@param h? integer
---@return Box
function Box(x, y, w, h) end

---@overload fun(device: lightuserdata, font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@overload fun(font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@overload fun(fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@param text? string
---@param x? integer
---@param y? integer
---@param padding? integer
---@param borderRadius? integer
---@return BoxedLabel
function CreateBoxedLabel(text, x, y, padding, borderRadius) end

---@overload fun(device: lightuserdata, font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@overload fun(font: lightuserdata, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@overload fun(fontPath: string, fontSize?: integer, text?: string, x?: integer, y?: integer, padding?: integer, borderRadius?: integer): BoxedLabel
---@param text? string
---@param x? integer
---@param y? integer
---@param padding? integer
---@param borderRadius? integer
---@return BoxedLabel
function BoxedLabel(text, x, y, padding, borderRadius) end

---@param device? lightuserdata
---@return UIManager
function CreateUIManager(device) end

---@param device? lightuserdata
---@return UIManager
function UIManager(device) end

---@type lightuserdata?
gpuDevice = gpuDevice

---@type lightuserdata?
defaultFont = defaultFont

---@class Camera
---@field position Vector
---@field rotation Vector

---@type Camera
camera = camera