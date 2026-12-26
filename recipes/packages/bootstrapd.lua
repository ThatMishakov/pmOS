return CMakePackage {
    name = "bootstrapd",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "bootstrapd",
        Local("userspace/bootstrapd"),
    },
    dependencies = {
        "git",
        RequirePackage("libyaml"),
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
}
