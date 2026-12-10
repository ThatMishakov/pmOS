return function(c)
    return Package {
        name = "manifest-file",
        version = "1",
        revision = 1,
        source = c.source("scripts"),
        dependencies = c.deps {  },
        build = c.script([=[
FILE_NAME=manifest.txt
LIBRARIES=$LIBRARIES ${SOURCE_DIR}/make_initrd_manifest.sh "$FILE_NAME" "$BOOT_SERVICES" "$PMOS_KERNEL_ARCH"
        ]=]),
        install = c.script([=[
FILE_NAME=manifest.txt
mkdir -p "${INSTALL_DIR}/boot"
cp "${FILE_NAME}" "${INSTALL_DIR}/boot/${FILE_NAME}"
        ]=]),
    }
end
