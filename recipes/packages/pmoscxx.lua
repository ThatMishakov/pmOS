return CMakePackage {
    name = "pmoscxx",
    version = "0.1",
    revision = 1,
    source = Source {
            name = "pmoscxx",
            Local("libs/pmoscxx"),
        },
    dependencies = {
        "make",
        "cmake",
        RequirePackage("mlibc-headers"),
        RequirePackage("mlibc"),
        RequirePackage("pmos-containers"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc-headers"),
        RequirePackage("mlibc"),
        RequirePackage("pmos-containers"),
        Cxx(),
    },
}
