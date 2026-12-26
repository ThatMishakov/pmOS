return BasePackage {
    name = "pmos-rust-lib",
    version = "0.0.1",
    revision = 1,
    source = Source {
        name = "pmos-rust-lib",
        Local("libs/rust"),
    },
    install = [=[
mkdir -p "${INSTALL_DIR}${PREFIX}/src/rust/pmos-rust-lib"
cp -r "${SOURCE_DIR}" "${INSTALL_DIR}${PREFIX}/src/rust/pmos-rust-lib/rust"
    ]=],
}
