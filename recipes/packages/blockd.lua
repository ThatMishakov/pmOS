return CMakePackage {
    name = "blockd",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "blockd",
        Local("userspace/blockd"),
    },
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
cp ${SOURCE_DIR}/blockd.yaml "${INSTALL_DIR}/boot/blockd.yaml"
    ]=],
}
