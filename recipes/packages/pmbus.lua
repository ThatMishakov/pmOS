return CMakePackage {
    name = "pmbus",
    version = "0.0.1",
    revision = 1,
    source = Source {
            name = "pmbus",
            Local("userspace/pmbus"),
        },
    dependencies = flatten_deps({
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
        Toolchain(),
    }),
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/pmbus.yaml "${INSTALL_DIR}/boot/pmbus.yaml"
    ]=],
}
