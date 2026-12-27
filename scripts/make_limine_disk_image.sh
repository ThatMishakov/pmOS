#!/bin/sh
set -eu

if [ "$#" -ne 3 ]; then
    echo "Usage: $0 <disk image file> <services> <config file name>"
    exit 1
fi

if [ -z "${SYSROOT+x}" ]; then
    echo "Error: SYSROOT is not set"
    exit 1
fi

BOOT_DIR="$SYSROOT/boot"

DISK_IMAGE="$1"
SERVICES="$2"
CONFIG_FILE="$3"

BOOT_PARTITION=tmp_boot.img
EXT4_PARTITION=tmp_ext4.img
ROOTFS_STAGE=

cleanup() {
    rm -f "$BOOT_PARTITION" "$EXT4_PARTITION"
    if [ -n "$ROOTFS_STAGE" ]; then
        rm -rf "$ROOTFS_STAGE"
    fi
}
trap cleanup EXIT

copy_service() {
    SERVICE="$1"
    echo "Copying service $SERVICE..."
    mcopy -i "$BOOT_PARTITION" "${BOOT_DIR}/${SERVICE}" "::/${SERVICE}.elf"
    mcopy -i "$BOOT_PARTITION" "${BOOT_DIR}/${SERVICE}.yaml" "::/${SERVICE}.yaml"
}

# Fixed 768 MiB disk: 1 MiB partition alignment, 63.5 MiB boot, 703 MiB root.
ROOTFS_MIB=703

rm -f "$DISK_IMAGE" "$BOOT_PARTITION" "$EXT4_PARTITION"
truncate -s 768M "$DISK_IMAGE"

# Create an MBR partition table
echo 'label: dos' | sfdisk "$DISK_IMAGE"
echo '2048,130048,0x0C,*' | sfdisk --append "$DISK_IMAGE"
echo "132096,$((ROOTFS_MIB * 2048)),0x83" | sfdisk --append "$DISK_IMAGE"

# Create a FAT32 filesystem for the boot partition
truncate -s 64M "$BOOT_PARTITION"
mformat -i "$BOOT_PARTITION" -h 32 -t 32 -n 64 -c 1

# Copy config file
mcopy -i "$BOOT_PARTITION" "$BOOT_DIR/$CONFIG_FILE" "::/$CONFIG_FILE"

# Copy kernel
mcopy -i "$BOOT_PARTITION" "${BOOT_DIR}/kernel" "::/kernel"

# Copy bootstrapd
mcopy -i "$BOOT_PARTITION" "${BOOT_DIR}/bootstrapd" "::/bootstrapd"

# Copy limine
mcopy -i "$BOOT_PARTITION" "/usr/local/share/limine/limine-bios.sys" "::/limine-bios.sys"
mmd -i "$BOOT_PARTITION" "::/EFI"
mmd -i "$BOOT_PARTITION" "::/EFI/BOOT"
mcopy -i "$BOOT_PARTITION" "/usr/local/share/limine/BOOT"* "::/EFI/BOOT/"

mmd -i "$BOOT_PARTITION" "::/usr"
mmd -i "$BOOT_PARTITION" "::/usr/lib"

for LIBRARY in $LIBRARIES; do
    echo "Copying library $LIBRARY..."
    LIBRARY_FILE=${LIBRARY##*/}
    mcopy -i "$BOOT_PARTITION" "$SYSROOT/$LIBRARY" "::/usr/lib/$LIBRARY_FILE"
done

# Copy services
for SERVICE in $SERVICES; do
    copy_service "$SERVICE"
done

# Create an ext4 filesystem for the root partition
truncate -s "${ROOTFS_MIB}M" "$EXT4_PARTITION"
ROOTFS_STAGE=$(mktemp -d)
cp -a "$SYSROOT"/. "$ROOTFS_STAGE"/
mkdir -p "$ROOTFS_STAGE/run/initramfs"
touch "$ROOTFS_STAGE/run/initramfs/.keep"
mke2fs -d "$ROOTFS_STAGE" -t ext4 "$EXT4_PARTITION" -L "pmos-root"
rm -rf "$ROOTFS_STAGE"
ROOTFS_STAGE=

# Combine the partitions into the final disk image (preserving sparse holes)
dd conv=notrunc,sparse if="$BOOT_PARTITION" of="$DISK_IMAGE" bs=4096 seek=256 count=16256
dd conv=notrunc,sparse if="$EXT4_PARTITION" of="$DISK_IMAGE" bs=4096 seek=16512

limine bios-install "$DISK_IMAGE"