return BasePackage {
    name = "libsmarter",
    version = "810746abbf03db3d95e49754a137d4417e216832",
    revision = 1,
    source = Source {
        name = "libsmarter",
        Git("https://github.com/managarm/libsmarter.git", "810746abbf03db3d95e49754a137d4417e216832"),
    },
    dependencies = { "meson", "ninja-build", "pkg-config" },
    configure = [=[
meson_configure \
--includedir=share/libsmarter/include
    ]=],
    build = [=[
ninja -j${PARALLELISM}
    ]=],
    install = [=[
DESTDIR="${INSTALL_DIR}" ninja install
    ]=],
}
