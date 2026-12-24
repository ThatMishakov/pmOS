return Package {
    name = "hyper-config",
    version = "1",
    revision = 1,
    source = RequireSource("scripts"),
    env = { PMOS_KERNEL_ARCH = c.kernel_arch },
    dependencies = {  },
    build = [=[
FILE_NAME=hyper.cfg
LIBRARIES=$LIBRARIES ${SOURCE_DIR}/make_hyper_config.sh "$FILE_NAME" "$BOOT_SERVICES" "$PMOS_KERNEL_ARCH"
    ]=],
    install = [=[
FILE_NAME=hyper.cfg
mkdir -p "${INSTALL_DIR}/boot"
cp "${FILE_NAME}" "${INSTALL_DIR}/boot/${FILE_NAME}"
    ]=],
}
