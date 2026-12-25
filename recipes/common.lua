require("recipes.toolchain")

function flatten(obj)
    local chain, cur = {}, obj
    while cur do
        table.insert(chain, cur)
        local mt = getmetatable(cur)
        cur = mt and mt.__index
        if type(cur) ~= "table" then break end
    end

    local result = {}
    for i = #chain, 1, -1 do
        for k, v in pairs(chain[i]) do
            if type(v) ~= "function" and k:sub(1, 2) ~= "__" then
                result[k] = v
            end
        end
    end
    return result
end

function flatten_deps(entries)
    if not entries then return nil end
    local result = {}
    local function append(entry)
        if type(entry) == "table" then
            for _, v in ipairs(entry) do append(v) end
        else
            table.insert(result, entry)
        end
    end
    append(entries)
    return result
end

BasePackage = {}
BasePackage.__index = BasePackage

function BasePackage:extend(defaults)
    local cls = defaults or {}
    cls.__index = cls
    cls.__call = self.__call
    return setmetatable(cls, { __index = self, __call = self.__call })
end

function BasePackage:__call(spec)
    local instance = setmetatable(spec, { __index = self })
    local pkg = flatten(instance)

    pkg.dependencies         = flatten_deps(pkg.dependencies)
    pkg.runtime_dependencies = flatten_deps(pkg.runtime_dependencies)
    pkg.configure            = instance:make_configure()
    pkg.build                = instance:make_build()
    pkg.install              = instance:make_install()
    pkg.env                  = instance:make_env()

    if instance.post_install and pkg.install then
        pkg.install = pkg.install .. "\n" .. instance.post_install
    end

    -- Strip helper-only fields before passing to Chariot
    pkg.cmake_args   = nil
    pkg.meson_args   = nil
    pkg.post_install = nil

    return Package(pkg)
end

function BasePackage:make_configure() return self.configure end
function BasePackage:make_build()     return self.build end
function BasePackage:make_install()   return self.install end

function BasePackage:make_env()
    local env = Env()
    if self.env then
        for k, v in pairs(self.env) do
            env[k] = v
        end
    end
    return env
end

setmetatable(BasePackage, { __call = BasePackage.__call })
