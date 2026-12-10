return function(c)
    return Package {
        name = "initrd",
        version = "1",
        revision = 1,
        source = c.source("scripts"),
        dependencies = c.deps {
            "zstd",
            c.pkg("manifest-file"),
            c.pkg("bootstrapd"),
            c.services(),
        },
        build = c.script([=[
SYSROOT="$SYSROOT_DIR" \
LIBRARIES=$LIBRARIES \
${SOURCE_DIR}/make_initrd.sh "${BUILD_DIR}/initrd.tar.zst" "${BOOT_SERVICES}" "manifest.txt"
        ]=]),
        install = c.script([=[
mkdir -p "${INSTALL_DIR}/images"
cp "${BUILD_DIR}/initrd.tar.zst" "${INSTALL_DIR}/images/"
        ]=]),
    }
end
