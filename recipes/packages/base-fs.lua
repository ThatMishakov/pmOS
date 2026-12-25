return BasePackage {
    name = "base-fs",
    version = "1",
    revision = 1,
    dependencies = {  },
    install = [=[
        mkdir -p ${INSTALL_DIR}/run/initramfs
    ]=],
}
