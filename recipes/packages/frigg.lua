return BasePackage {
    name = "frigg",
    version = "b9ce1199489f25add06d66c5cc355e2c17dbe027",
    revision = 1,
    source = Source {
        name = "frigg",
        Git("https://github.com/managarm/frigg.git", "b9ce1199489f25add06d66c5cc355e2c17dbe027"),
    },
    dependencies = { "meson", "ninja-build", "pkg-config" },
    configure = [=[
meson_configure \
    --includedir=include \
    -Dbuild_tests=disabled
    ]=],
    build = [=[
ninja -j${PARALLELISM}
    ]=],
    install = [=[
DESTDIR="${INSTALL_DIR}" ninja install

    ]=],
}
