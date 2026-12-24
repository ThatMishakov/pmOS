require("recipes.common")

MesonPackage = {}
MesonPackage.__index = MesonPackage

function MesonPackage:extend(defaults)
    local cls = defaults or {}
    cls.__index = cls
    cls.__call = self.__call
    return setmetatable(cls, { __index = self, __call = self.__call })
end

function MesonPackage:__call(spec)
    local instance = setmetatable(spec, { __index = self })
    local pkg = flatten(instance)

    pkg.configure = instance:make_configure()
    pkg.build     = instance:make_build()
    pkg.install   = instance:make_install()
    pkg.env       = instance:make_env()

    pkg.cmake_args = nil

    return Package(pkg)
end

function MesonPackage:make_configure()
    if self.configure then return self.configure end
    local args = self.cmake_args and (" " .. self.cmake_args) or ""
    return c.script("cmake_configure" .. args .. "\n")
end

function MesonPackage:make_build()
    return self.build or [=[
ninja -j${PARALLELISM}
    ]=]
end

function MesonPackage:make_install()
    local base = self.install or [=[
DESTDIR="${INSTALL_DIR}" ninja install
    ]=]

    if self.post_install then
        return base .. "\n" .. self.post_install
    end
    return base
end

function MesonPackage:make_env()
    return self.env or {}
end

setmetatable(MesonPackage, { __call = MesonPackage.__call })
