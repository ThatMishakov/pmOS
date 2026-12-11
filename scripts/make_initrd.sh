#!/bin/sh
set -eu

if [ "$#" -ne 3 ]; then
    echo "Usage: $0 <initrd output file> <services> <manifest file name>" >&2
    exit 1
fi

if [ -z "${SYSROOT+x}" ]; then
    echo "Error: SYSROOT is not set" >&2
    exit 1
fi

BOOT_DIR="$SYSROOT/boot"

OUTPUT_FILE="$1"
SERVICES="$2"
MANIFEST_FILE="$3"

STAGE_DIR=$(mktemp -d)
trap 'rm -rf "$STAGE_DIR"' EXIT

OUT_BOOT_DIR="$STAGE_DIR/boot"
mkdir -p "$OUT_BOOT_DIR"

# Copy manifest
cp -L "$BOOT_DIR/$MANIFEST_FILE" "$OUT_BOOT_DIR/$MANIFEST_FILE"

# Copy bootstrapd
cp -L "$BOOT_DIR/bootstrapd" "$OUT_BOOT_DIR/bootstrapd"

# Copy services
for SERVICE in $SERVICES; do
    echo "Copying service $SERVICE..."
    cp -L "${BOOT_DIR}/${SERVICE}" "$OUT_BOOT_DIR/${SERVICE}.elf"
    cp -L "${BOOT_DIR}/${SERVICE}.yaml" "$OUT_BOOT_DIR/${SERVICE}.yaml"
done

# Copy libraries
mkdir -p "$OUT_BOOT_DIR/usr/lib"
for LIBRARY in ${LIBRARIES:-}; do
    echo "Copying library $LIBRARY..."
    LIBRARY_FILE=${LIBRARY##*/}
    cp -L "$SYSROOT/$LIBRARY" "$OUT_BOOT_DIR/usr/lib/$LIBRARY_FILE"
done

CPIO_FILE="$STAGE_DIR/initrd.cpio"
find "$OUT_BOOT_DIR" -exec touch -d @0 {} +
(
    cd "$STAGE_DIR"
    find boot | LC_ALL=C sort | cpio --quiet -o -H newc -R 0:0 --reproducible > "$CPIO_FILE"
)
# zstd -19 -f -q "$CPIO_FILE" -o "$OUTPUT_FILE"
mv "$CPIO_FILE" "$OUTPUT_FILE"
