return CMakePackage {
    name = "devicesd",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "devicesd",
        Local("userspace/devicesd"),
    },
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmos-containers"),
        RequirePackage("pmos-helpers"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmos-containers"),
        RequirePackage("pmos-helpers"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/devicesd.yaml "${INSTALL_DIR}/boot/devicesd.yaml"
    ]=],
}
