require("recipes.common")

CMakePackage = BasePackage:extend()

local cmake_cross_file = chariot.read_file("scripts/CMakeToolchain.txt")

function cmake_configure(args)
    return "envsubst > ./CMakeToolchain.txt <<'PMOS_CMAKE_TOOLCHAIN_FILE'\n"
        .. cmake_cross_file .. "\n"
        .. "PMOS_CMAKE_TOOLCHAIN_FILE\n"
        .. "cmake \"$SOURCE_DIR\""
        .. " -DTARGET_ARCH=$PMOS_ARCH"
        .. " -DCMAKE_TOOLCHAIN_FILE=\"$(pwd -P)/CMakeToolchain.txt\""
        .. " -DCMAKE_INSTALL_PREFIX=$PREFIX"
        .. " -DCMAKE_INSTALL_SYSCONFDIR=/etc"
        .. " -DCMAKE_INSTALL_LOCALSTATEDIR=/var"
        .. " -DCMAKE_INSTALL_LIBDIR=lib"
        .. " -DCMAKE_INSTALL_SBINDIR=bin"
        .. (args or "")
        .. "\n"
end

function CMakePackage:make_configure()
    if self.configure then return self.configure end
    local args = self.cmake_args and (" " .. self.cmake_args) or ""
    return cmake_configure(args) .. "\n"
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
