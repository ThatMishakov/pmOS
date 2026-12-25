return BasePackage {
    name = "grub-iso",
    version = "1",
    revision = 2,
    source = RequireSource("scripts"),
    env = { PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" },
    dependencies = {
        "grub2",
        "xorriso",
        RequirePackage("grub-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
    },
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_grub_iso.sh "${BUILD_DIR}/pmos-grub.iso" "${BOOT_SERVICES}" "grub.cfg"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos-grub.iso" "${INSTALL_DIR}/images/"
    ]=],
}
