#!/bin/sh
set -eu

CHARIOT_RELEASE=v3.1.0
CHARIOT_SHA256=882b701b20e6d3838125e8b28dae9c71d2f66aef48d88a5876425342846e44cf

case "$(uname -s)/$(uname -m)" in
    Linux/x86_64) ;;
    *)
        echo "The pinned Chariot release provides a Linux x86-64 binary only." >&2
        echo "Set CHARIOT=/absolute/path/to/a/compatible/chariot when invoking Make." >&2
        exit 1
        ;;
esac

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CHARIOT_BIN_DIR="$PROJECT_DIR/.chariot-tools/bin"
mkdir -p "$CHARIOT_BIN_DIR"
CHARIOT_DOWNLOAD=$(mktemp "$CHARIOT_BIN_DIR/.chariot.XXXXXX")
trap 'rm -f "$CHARIOT_DOWNLOAD"' 0
trap 'exit 1' HUP INT TERM

curl --fail --location --show-error \
    "https://github.com/chariot-build/chariot/releases/download/$CHARIOT_RELEASE/chariot-linux-x86_64" \
    --output "$CHARIOT_DOWNLOAD"
printf '%s  %s\n' "$CHARIOT_SHA256" "$CHARIOT_DOWNLOAD" | sha256sum --check --status
chmod 755 "$CHARIOT_DOWNLOAD"
mv -f "$CHARIOT_DOWNLOAD" "$CHARIOT_BIN_DIR/chariot"
touch "$CHARIOT_BIN_DIR/chariot"
