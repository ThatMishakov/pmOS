local source = Source {
    name = "tests",
    Local("userspace/tests"),
}

return CMakePackage {
    name = "tests",
    version = "0.0.1",
    revision = 1,
    source = source,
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
cp ${SOURCE_DIR}/tests.yaml "${INSTALL_DIR}/boot/tests.yaml"
mkdir -p "${INSTALL_DIR}/root"
cp ${SOURCE_DIR}/test_file.txt "${INSTALL_DIR}/root/test_file.txt"
    ]=],
}
