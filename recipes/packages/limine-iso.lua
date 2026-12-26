return BasePackage {
    name = "limine-iso",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    dependencies = {
        "xorriso",
        RequirePackage("limine-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
        RequireTool("limine"),
    },
    env = BootEnv(),
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_limine_iso.sh "${BUILD_DIR}/pmos.iso" "${BOOT_SERVICES}" "limine.conf"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos.iso" "${INSTALL_DIR}/images/"
    ]=],
}
