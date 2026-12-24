local source = Source {
    name = "ps2d",
    Local("userspace/ps2d"),
}

return CMakePackage {
    name = "ps2d",
    version = "0.0.1",
    revision = 1,
    source = source,
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmos-helpers"),
        Toolchain(),
        Cxx(),
    },
    runtime_dependencies = { RequirePackage("mlibc"), RequirePackage("mlibc-headers"), RequirePackage("pmos-helpers") },
    post_install = [=[
DESTDIR="${INSTALL_DIR}" make install
cp ${SOURCE_DIR}/ps2d.yaml "${INSTALL_DIR}/boot/ps2d.yaml"
    ]=],
}
