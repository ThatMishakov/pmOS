return MesonPackage {
    name = "mlibc-headers",
    version = "0.0.1",
    revision = 1,
    source = RequireSource("mlibc"),
    dependencies = { "meson", "ninja-build", "pkg-config", "clang", "lld", "llvm" },
    configure = meson_configure("-Dheaders_only=true"),
}
