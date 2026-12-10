return function(c)
    return Package {
        name = "initrd",
        version = "1",
        revision = 1,
        source = c.source("scripts"),
        dependencies = c.deps {
            c.pkg("manifest-file"),
            c.pkg("bootstrapd"),
            c.services(),
        },
        build = c.script([=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_initrd.sh "${BUILD_DIR}/pmos" "${BOOT_SERVICES}" "limine.conf"
        ]=]),
        install = c.script([=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/pmos" "${INSTALL_DIR}/images/"
        ]=]),
    }
end
