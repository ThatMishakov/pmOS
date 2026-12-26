return CMakePackage {
    name = "pmos-helpers",
    version = "0.1",
    revision = 1,
    source = Source {
        name = "pmos-helpers",
        Local("libs/pmos-helpers"),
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
