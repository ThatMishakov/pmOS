return BasePackage {
    name = "limine-iso",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    env = { PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" },
    dependencies = {
        "xorriso",
        RequirePackage("limine-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
        RequireTool("limine"),
    },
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
