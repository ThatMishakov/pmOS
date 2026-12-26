return CMakePackage {
    name = "ns16550",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "ns16550",
        Local("userspace/ns16550"),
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
cp ${SOURCE_DIR}/ns16550.yaml "${INSTALL_DIR}/boot/ns16550.yaml"
    ]=],
}
