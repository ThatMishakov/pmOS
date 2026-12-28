return CMakePackage {
    name = "ext2fs",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "ext2fs",
        Local("userspace/ext2fs"),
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
cp ${SOURCE_DIR}/ext2fs.yaml "${INSTALL_DIR}/boot/ext2fs.yaml"
    ]=],
}
