return Package {
    name = "limine-config",
    version = "1",
    revision = 2,
    source = RequireSource("scripts"),
    env = { PMOS_KERNEL_ARCH = c.kernel_arch },
    dependencies = {  },
    build = [=[
CONFIG_FILE="limine.conf"
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_limine_cnf.sh "$CONFIG_FILE" "$BOOT_SERVICES" "$PMOS_KERNEL_ARCH"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/boot"
cp "limine.conf" "${INSTALL_DIR}/boot/limine.conf"
    ]=],
}
