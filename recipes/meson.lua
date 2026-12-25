require("recipes.common")

MesonPackage = BasePackage:extend()

function MesonPackage:make_configure()
    if self.configure then return self.configure end
    local args = self.meson_args and (" " .. self.meson_args) or ""
    return "meson_configure" .. args .. "\n"
end

function MesonPackage:make_build()
    return self.build or [=[
ninja -j${PARALLELISM}
    ]=]
end

function MesonPackage:make_install()
    return self.install or [=[
DESTDIR="${INSTALL_DIR}" ninja install
    ]=]
end
