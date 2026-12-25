return BasePackage {
    name = "hyper-disk-image",
    version = "1",
    revision = 2,
    source = RequireSource("scripts"),
    env = { PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" },
    dependencies = {
        "e2fsprogs",
        "mtools",
        "fdisk",
        RequirePackage("hyper-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
        RequirePackage("bash"),
        RequirePackage("ncurses"),
        RequirePackage("coreutils"),
        RequirePackage("base-fs"),
        RequireTool("hyper"),
    },
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_hyper_disk_image.sh "${BUILD_DIR}/pmos-hyper.img" "${BOOT_SERVICES}" "hyper.cfg"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos-hyper.img" "${INSTALL_DIR}/images/"
    ]=],
}
