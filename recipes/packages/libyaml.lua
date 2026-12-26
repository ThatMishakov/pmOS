return CMakePackage {
    name = "libyaml",
    version = "0.2.5",
    revision = 1,
    source = Source {
        name = "libyaml",
        Git("https://github.com/yaml/libyaml.git", "0.2.5"),
    },
    dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        Cxx(),
        Toolchain(),
    },
    runtime_dependencies = {
        RequirePackage("mlibc"),
        Cxx(),
    },
    cmake_args = "-DYAML_BUILD_TESTS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5",
}
