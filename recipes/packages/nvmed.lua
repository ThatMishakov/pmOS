return CMakePackage {
    name = "nvmed",
    version = "0.0.1",
    revision = 1,
    source = Source {
            name = "nvmed",
            Local("userspace/nvmed"),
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
cp ${SOURCE_DIR}/nvmed.yaml "${INSTALL_DIR}/boot/nvmed.yaml"
    ]=],
}
