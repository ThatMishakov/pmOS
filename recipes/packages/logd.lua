return CMakePackage {
    name = "logd",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "logd",
        Local("userspace/logd"),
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
cp ${SOURCE_DIR}/logd.yaml "${INSTALL_DIR}/boot/logd.yaml"
    ]=],
}
