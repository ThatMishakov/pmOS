local function find_recipes(dir)
    local names = {}
    for _, entry in ipairs(chariot.list_dir(dir)) do
        if entry.is_dir then
            names[entry.filename] = true
        elseif entry.filename:ends_with(".lua") then
            names[entry.filename:sub(1, -5)] = true
        end
    end
    return names
end

local tools <const> = find_recipes("recipes/tools")
local packages <const> = find_recipes("recipes/packages")
local sources <const> = find_recipes("recipes/sources")

function RequireTool(name)
    if not tools[name] then
        error("Unknown tool `" .. name .. "`")
    end
    return (require("recipes.tools." .. name))
end

function RequirePackage(name)
    if not packages[name] then
        error("Unknown package `" .. name .. "`")
    end
    return (require("recipes.packages." .. name))
end

function RequireSource(name)
    if not sources[name] then
        error("Unknown source `" .. name .. "`")
    end
    return (require("recipes.sources." .. name))
end

for name in pairs(tools) do
    RequireTool(name)
end

for name in pairs(packages) do
    RequirePackage(name)
end

for name in pairs(sources) do
    RequireSource(name)
end
