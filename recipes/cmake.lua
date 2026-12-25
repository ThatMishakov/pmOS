require("recipes.common")

CMakePackage = BasePackage:extend()

function CMakePackage:make_configure()
    if self.configure then return self.configure end
    local args = self.cmake_args and (" " .. self.cmake_args) or ""
    return "cmake_configure" .. args .. "\n"
end

function CMakePackage:make_build()
    return self.build or [=[
make -j ${PARALLELISM}
    ]=]
end

function CMakePackage:make_install()
    return self.install or [=[
DESTDIR="${INSTALL_DIR}" make install
    ]=]
end
