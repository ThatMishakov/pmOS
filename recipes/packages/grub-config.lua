return BasePackage {
    name = "grub-config",
    version = "1",
    revision = 2,
    source = RequireSource("scripts"),
    dependencies = {  },
    env = BootEnv(),
    build = [=[
CONFIG_FILE="grub.cfg"
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_grub_config.sh "$CONFIG_FILE" "$BOOT_SERVICES"
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/boot"
cp "grub.cfg" "${INSTALL_DIR}/boot/grub.cfg"
    ]=],
}
