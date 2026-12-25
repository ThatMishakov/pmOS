return CMakePackage {
    name = "processd",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "processd",
        Local("userspace/processd"),
    },
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        RequirePackage("frigg"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        RequirePackage("frigg"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/processd.yaml "${INSTALL_DIR}/boot/processd.yaml"
    ]=],
}
