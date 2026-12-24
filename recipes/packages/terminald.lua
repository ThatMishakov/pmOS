local source = Source {
    name = "terminald",
    Local("userspace/terminald"),
}

return CMakePackage {
    name = "terminald",
    version = "0.0.1",
    revision = 1,
    source = source,
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/terminald.yaml "${INSTALL_DIR}/boot/terminald.yaml"
    ]=],
}
