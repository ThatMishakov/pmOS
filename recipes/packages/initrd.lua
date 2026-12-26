return BasePackage {
    name = "initrd",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    dependencies = {
        "zstd",
        RequirePackage("manifest-file"),
        RequirePackage("bootstrapd"),
        Services(),
    },
    env = BootEnv(),
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_initrd.sh "${BUILD_DIR}/initrd.tar" "${BOOT_SERVICES}" "manifest.txt"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/initrd.tar" "${INSTALL_DIR}/images/"
    ]=],
}
