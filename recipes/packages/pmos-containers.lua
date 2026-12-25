return BasePackage {
    name = "pmos-containers",
    version = "0.0.1",
    revision = 1,
    source = Source {
            name = "pmos-containers",
            Local("libs/pmos-containers"),
        },
    dependencies = { "make" },
    install = [=[
DESTDIR="${INSTALL_DIR}" make -C ${SOURCE_DIR} install
    ]=],
}
