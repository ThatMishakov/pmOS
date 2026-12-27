return BasePackage {
    name = "limine-disk-image",
    version = "1",
    revision = 4,
    source = RequireSource("scripts"),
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
    env = BootEnv(),
    build = [=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_limine_disk_image.sh "${BUILD_DIR}/pmos.img" "${BOOT_SERVICES}" "limine.conf"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp --reflink=auto --sparse=always "${BUILD_DIR}/pmos.img" "${INSTALL_DIR}/images/"
    ]=],
}
