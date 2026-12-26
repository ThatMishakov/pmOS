require("recipes.common")

MesonPackage = BasePackage:extend()

local meson_cross_file = chariot.read_file("scripts/meson.cross-file")

function meson_configure(args)
    return "envsubst > ./cross-file.txt <<'PMOS_MESON_CROSS_FILE'\n"
        .. meson_cross_file .. "\n"
        .. "PMOS_MESON_CROSS_FILE\n"
        .. "meson setup \"$SOURCE_DIR\""
        .. " --cross-file=cross-file.txt"
        .. " --prefix=$PREFIX"
        .. " --sysconfdir=/etc"
        .. " --localstatedir=/var"
        .. " --libdir=lib"
        .. " --sbindir=sbin"
        .. " --bindir=bin"
        .. " --datadir=share"
        .. " --buildtype=release"
        .. " -Ddefault_library=shared " .. (args or "")
        .. "\n"
end

function MesonPackage:make_configure()
    if self.configure then return self.configure end
    local args = self.meson_args and (" " .. self.meson_args) or ""
    return self:MesonConfigure(args)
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
