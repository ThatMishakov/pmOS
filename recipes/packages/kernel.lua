if c.kernel_arch ~= chariot.target_arch then
    -- Boot data for the ia32 image, built with a separate amd64 sysroot.
    -- Make exports this package before evaluating the compat image profile.
    return Package {
        name = "kernel-x86_64",
        version = "0.0.1",
        revision = 1,
        source = Source {
            name = "kernel-x86_64",
            Local(c.kernel_binary_dir),
        },
        install = [[
install -Dm755 "${SOURCE_DIR}/kernel" "${INSTALL_DIR}/boot/kernel"
        ]],
    }
end

return CMakePackage {
    name = "kernel",
    version = "0.0.1",
    revision = 1,
    source = Source {
            name = "kernel",
            Local("kernel"),
        },
    dependencies = {
        RequirePackage("mlibc-headers"),
        RequirePackage("mlibc"),
        RequirePackage("pmos-containers"),
        Cxx(),
        Toolchain(),
    },
}
