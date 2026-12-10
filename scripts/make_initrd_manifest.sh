#!/bin/sh

write_service_entry() {
    FILE="$1"
    NAME="$2"
    cat <<EOF >> "$FILE"
[module]
path = "/${NAME}.elf"
name = "/${NAME}.elf;file"

[module]
path = "/${NAME}.yaml"
name = "/${NAME}.yaml;init-config"

EOF
}

write_library_entry() {
    FILE="$1"
    NAME="$2"
    NAME=${NAME##*/}
    LIBPATH="$3"
    cat <<EOF >> "$FILE"
[module]
path = "/$NAME"
name = "/$LIBPATH/$NAME;file"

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
name = "bootstrapd;bootstrap"
EOF
