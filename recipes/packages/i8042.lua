return CMakePackage {
    name = "i8042",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "i8042",
        Local("userspace/i8042"),
    },
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmos-helpers"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmos-helpers"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/i8042.yaml "${INSTALL_DIR}/boot/i8042.yaml"
    ]=],
}
