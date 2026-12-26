local source = Source {
    name = "virtio-blk",
    Local("userspace/virtio-blk"),
}

return CMakePackage {
    name = "virtio-blk",
    version = "0.0.1",
    revision = 1,
    source = source,
    dependencies = flatten_deps({
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
        Toolchain(),
    }),
    runtime_dependencies = {
        RequirePackage("mlibc"),
        RequirePackage("mlibc-headers"),
        RequirePackage("pmoscxx"),
        Cxx(),
    },
    post_install = [=[
cp ${SOURCE_DIR}/virtio-blk.yaml "${INSTALL_DIR}/boot/virtio-blk.yaml"
    ]=],
}
