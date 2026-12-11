#!/bin/sh

write_service_entry() {
    FILE="$1"
    NAME="$2"
    cat <<EOF >> "$FILE"
[module]
path = "/${NAME}.elf"
name = "file"

[module]
path = "/${NAME}.yaml"
name = "init-config"

EOF
}

# TODO: Add a separate path entry here
write_library_entry() {
    FILE="$1"
    NAME="$2"
    NAME=${NAME##*/}
    LIBPATH="$3"
    cat <<EOF >> "$FILE"
[module]
path = "/${LIBPATH}/${NAME}"
name = "file"

EOF
}

FILE="$1"
SERVICES="$2"

for SERVICE in $SERVICES; do
    write_service_entry "$FILE" "$SERVICE"
done

for LIBRARY in $LIBRARIES; do
    write_library_entry "$FILE" "$LIBRARY" "usr/lib"
done

cat <<EOF >> "$FILE"
[module]
path = "/bootstrapd"
name = "bootstrap"
EOF
