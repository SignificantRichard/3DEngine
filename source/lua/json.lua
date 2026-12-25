function ReadGeneric(fileName)
    local file = io.open(fileName, "r")
    if file == nil then
        print("Attempt file read, got nil")
        return nil
    end

    local contents = file:read("*a")
    io.close(file)
    return contents
end

local function skipWhitespace(str, pos)
    local _, nextPos = str:find("^[ \t\r\n]*", pos)
    return nextPos + 1
end

local parseValue -- forward declaration

local function parseString(str, pos)
    pos = pos + 1 -- skip opening '"'
    local res = {}
    while pos <= #str do
        local c = str:sub(pos, pos)
        if c == '"' then
            return table.concat(res), pos + 1
        elseif c == '\\' then
            local nextChar = str:sub(pos + 1, pos + 1)
            local escapes = { ['"'] = '"', ['\\'] = '\\', ['/'] = '/', b = '\b', f = '\f', n = '\n', r = '\r', t = '\t' }
            table.insert(res, escapes[nextChar] or nextChar)
            pos = pos + 2
        else
            table.insert(res, c)
            pos = pos + 1
        end
    end
    error("Unterminated string in JSON")
end

local function parseNumber(str, pos)
    local numStr = str:match("^-?%d+%.?%d*[eE]?[+-]?%d*", pos)
    return tonumber(numStr), pos + #numStr
end

local function parseArray(str, pos)
    pos = skipWhitespace(str, pos + 1) -- skip '['
    local arr = {}
    if str:sub(pos, pos) == "]" then
        return arr, pos + 1
    end
    while pos <= #str do
        local val
        val, pos = parseValue(str, pos)
        table.insert(arr, val)
        pos = skipWhitespace(str, pos)
        local c = str:sub(pos, pos)
        if c == "]" then
            return arr, pos + 1
        elseif c == "," then
            pos = skipWhitespace(str, pos + 1)
        else
            error("Expected ',' or ']' in array at position " .. pos)
        end
    end
end

local function parseObject(str, pos)
    pos = skipWhitespace(str, pos + 1) -- skip '{'
    local obj = {}
    if str:sub(pos, pos) == "}" then
        return obj, pos + 1
    end
    while pos <= #str do
        if str:sub(pos, pos) ~= '"' then
            error("Expected string key at position " .. pos)
        end
        local key, val
        key, pos = parseString(str, pos)
        pos = skipWhitespace(str, pos)
        if str:sub(pos, pos) ~= ":" then
            error("Expected ':' after key at position " .. pos)
        end
        pos = skipWhitespace(str, pos + 1)
        val, pos = parseValue(str, pos)
        obj[key] = val
        pos = skipWhitespace(str, pos)
        local c = str:sub(pos, pos)
        if c == "}" then
            return obj, pos + 1
        elseif c == "," then
            pos = skipWhitespace(str, pos + 1)
        else
            error("Expected ',' or '}' in object at position " .. pos)
        end
    end
end

parseValue = function(str, pos)
    pos = skipWhitespace(str, pos)
    local c = str:sub(pos, pos)
    if c == "{" then
        return parseObject(str, pos)
    elseif c == "[" then
        return parseArray(str, pos)
    elseif c == '"' then
        return parseString(str, pos)
    elseif c:match("[%d%-]") then
        return parseNumber(str, pos)
    elseif str:sub(pos, pos + 3) == "true" then
        return true, pos + 4
    elseif str:sub(pos, pos + 4) == "false" then
        return false, pos + 5
    elseif str:sub(pos, pos + 3) == "null" then
        return nil, pos + 4
    else
        error("Unexpected token '" .. c .. "' at position " .. pos)
    end
end

function ReadJSON(fileName)
    local contents = ReadGeneric(fileName)
    if contents == nil then
        return nil
    end

    local result, _ = parseValue(contents, 1)
    return result
end

local function escapeString(str)
    local escapes = {
        ['"']  = '\\"',
        ['\\'] = '\\\\',
        ['\b'] = '\\b',
        ['\f'] = '\\f',
        ['\n'] = '\\n',
        ['\r'] = '\\r',
        ['\t'] = '\\t',
    }
    return str:gsub('["\\\b\f\n\r\t]', escapes)
end

local function isArray(tbl)
    local count = 0
    for k, _ in pairs(tbl) do
        if type(k) ~= "number" or k < 1 or math.floor(k) ~= k then
            return false
        end
        count = count + 1
    end
    -- Guard against sparse arrays (e.g. { [1] = "a", [5] = "b" })
    for i = 1, count do
        if tbl[i] == nil then
            return false
        end
    end
    return count > 0
end

local function encodeValue(val, indent, depth, seen)
    local t = type(val)

    if t == "nil" then
        return "null"
    elseif t == "boolean" then
        return val and "true" or "false"
    elseif t == "number" then
        if val ~= val or val == math.huge or val == -math.huge then
            error("Cannot encode non-finite number in JSON")
        end
        return tostring(val)
    elseif t == "string" then
        return '"' .. escapeString(val) .. '"'
    elseif t == "table" then
        if seen[val] then
            error("Circular table reference detected in JSON encode")
        end
        seen[val] = true

        local nextDepth = depth + 1
        local pad = indent and string.rep(indent, nextDepth) or ""
        local closePad = indent and string.rep(indent, depth) or ""
        local sep = indent and ",\n" or ","
        local nl = indent and "\n" or ""

        local parts = {}

        if isArray(val) then
            for i = 1, #val do
                local encoded = encodeValue(val[i], indent, nextDepth, seen)
                table.insert(parts, pad .. encoded)
            end
            seen[val] = nil
            if #parts == 0 then
                return "[]"
            end
            return "[" .. nl .. table.concat(parts, sep) .. nl .. closePad .. "]"
        else
            -- Sort keys for deterministic output (great for diffs / asset manifests)
            local keys = {}
            for k, _ in pairs(val) do
                if type(k) == "string" or type(k) == "number" then
                    table.insert(keys, k)
                end
            end
            table.sort(keys, function(a, b)
                return tostring(a) < tostring(b)
            end)

            for _, k in ipairs(keys) do
                local encodedVal = encodeValue(val[k], indent, nextDepth, seen)
                local keyStr = '"' .. escapeString(tostring(k)) .. '"'
                local entry = indent and (keyStr .. ": " .. encodedVal) or (keyStr .. ":" .. encodedVal)
                table.insert(parts, pad .. entry)
            end
            seen[val] = nil
            if #parts == 0 then
                return "{}"
            end
            return "{" .. nl .. table.concat(parts, sep) .. nl .. closePad .. "}"
        end
    else
        error("Unsupported Lua type for JSON encode: " .. t)
    end
end

function EncodeJSON(data, pretty)
    local indent = (pretty == nil or pretty) and "  " or nil
    return encodeValue(data, indent, 0, {})
end

function WriteJSON(fileName, data, pretty)
    local ok, encoded = pcall(EncodeJSON, data, pretty)
    if not ok then
        print("JSON encode failed: " .. tostring(encoded))
        return false
    end

    local file = io.open(fileName, "w")
    if file == nil then
        print("Attempt file write, got nil: " .. tostring(fileName))
        return false
    end

    file:write(encoded)
    file:write("\n")
    io.close(file)
    return true
end