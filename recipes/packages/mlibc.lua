local package = MesonPackage {
    name = "mlibc",
    version = "0.0.1",
    revision = 1,
    source = RequireSource("mlibc"),
    dependencies = flatten_deps({
        "build-essential",
        "meson",
        "ninja-build",
        "pkg-config",
        RequirePackage("mlibc-headers"),
        RequirePackage("frigg"),
        RequirePackage("libsmarter"),
        Toolchain(),
    }),
    runtime_dependencies = { RequirePackage("mlibc-headers") },
    configure = [=[
CFLAGS="$TARGET_CFLAGS" \
CXXFLAGS="$TARGET_CXXFLAGS" \
LDFLAGS="$TARGET_LDFLAGS" \
meson_configure_noflags \
-Dno_headers=true \
-Ddefault_library=both
    ]=],
}

return package
