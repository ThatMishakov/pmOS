return CMakePackage {
    name = "ahcid",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "ahcid",
        Local("userspace/ahcid"),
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
    post_install = [[
        cp ${SOURCE_DIR}/ahcid.yaml "${INSTALL_DIR}/boot/ahcid.yaml"
    ]],
}
