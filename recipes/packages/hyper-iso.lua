return BasePackage {
    name = "hyper-iso",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    env = { PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" },
    dependencies = {
        "xorriso",
        "e2fsprogs",
        "mtools",
        RequirePackage("hyper-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
        RequireTool("hyper"),
    },
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_hyper_iso.sh "${BUILD_DIR}/pmos-hyper.iso" "${BOOT_SERVICES}" "hyper.cfg"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos-hyper.iso" "${INSTALL_DIR}/images/"
    ]=],
}
