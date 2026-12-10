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
for LIBRARY in ${LIBRARIES:-}; do
    echo "Copying library $LIBRARY..."
    LIBRARY_FILE=${LIBRARY##*/}
    cp -L "$SYSROOT/$LIBRARY" "$OUT_BOOT_DIR/$LIBRARY_FILE"
done

# Pack as a deterministic POSIX ustar archive under boot/ and compress with zstd
# Write the tar to a temp file first so zstd embeds the exact uncompressed size in the frame header.
mkdir -p "$(dirname "$OUTPUT_FILE")"
TAR_FILE="$STAGE_DIR/initrd.tar"
(
    cd "$STAGE_DIR"
    LC_ALL=C tar \
        --format=ustar \
        --sort=name \
        --mtime=@0 \
        --owner=0 \
        --group=0 \
        --numeric-owner \
        -cf "$TAR_FILE" boot
)
zstd -19 -f -q "$TAR_FILE" -o "$OUTPUT_FILE"
