return BasePackage {
    name = "manifest-file",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    dependencies = {  },
    env = BootEnv(),
    build = [=[
FILE_NAME=manifest.txt
LIBRARIES=$LIBRARIES ${SOURCE_DIR}/make_initrd_manifest.sh "$FILE_NAME" "$BOOT_SERVICES" "$PMOS_KERNEL_ARCH"
    ]=],
    install = [=[
FILE_NAME=manifest.txt
mkdir -p "${INSTALL_DIR}/boot"
cp "${FILE_NAME}" "${INSTALL_DIR}/boot/${FILE_NAME}"
    ]=],
}
