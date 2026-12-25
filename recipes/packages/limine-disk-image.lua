return BasePackage {
    name = "limine-disk-image",
    version = "1",
    revision = 4,
    source = RequireSource("scripts"),
    env = { PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" },
    dependencies = {
        "e2fsprogs",
        "mtools",
        "fdisk",
        RequirePackage("limine-config"),
        RequirePackage("kernel"),
        RequirePackage("bootstrapd"),
        Services(),
        RequirePackage("bash"),
        RequirePackage("ncurses"),
        RequirePackage("coreutils"),
        RequirePackage("base-fs"),
        RequireTool("limine"),
    },
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_limine_disk_image.sh "${BUILD_DIR}/pmos.img" "${BOOT_SERVICES}" "limine.conf"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos.img" "${INSTALL_DIR}/images/"
    ]=],
}
