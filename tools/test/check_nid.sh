#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -vx
# Check parameter count
if [ $# -lt 2 ] || [ $# -gt 3 ]; then
    echo "Usage: $0 <private_key_path> <config_path> [password]"
    exit 1
fi

PRIVATE_KEY_PATH="$1"
CONFIG_PATH="$2"
PASSWORD="$3"

# Check if file exists
if [ ! -f "$PRIVATE_KEY_PATH" ]; then
    echo "NO"
    exit 0
fi

if [ ! -f "$CONFIG_PATH" ]; then
    echo "NO"
    exit 0
fi

# Create temporary directory
TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT
#TMP_DIR=$PWD/tmp
#mkdir -p $TMP_DIR

# Extract public key
:<<EOF
if [ -n "$PASSWORD" ]; then
    openssl ec -in "$PRIVATE_KEY_PATH" -passin "pass:$PASSWORD" -pubout -out "$TMP_DIR/public_key.pem"
else
    openssl ec -in "$PRIVATE_KEY_PATH" -pubout -out "$TMP_DIR/public_key.pem" 2>/dev/null
fi

# Check if public key extraction succeeded
if [ $? -ne 0 ]; then
    echo "NO"
    exit 0
fi

# Convert public key to DER format
openssl ec -in "$TMP_DIR/public_key.pem" -pubin -outform DER -out "$TMP_DIR/public_key.der" 2>/dev/null
EOF

openssl pkey -in "$PRIVATE_KEY_PATH" -pubout -outform der  -passin "pass:$PASSWORD" -out "$TMP_DIR/public_key.der"
# Check if conversion succeeded
if [ $? -ne 0 ]; then
    echo "NO"
    exit 0
fi

# Read public key DER format content
PUBLIC_KEY_BYTES=$(cat "$TMP_DIR/public_key.der" | tail -c 65 | xxd -p -c 1024)

# Prepend string "1003" to public key, then calculate SHA256
# Note: According to your description, nid is calculated using hashlib.sha256(bytes(pubkey_bytes)).hexdigest()
# This means we need to prepend "1003" to the public key, then calculate SHA256 for the entire result

# Create a temporary file to store concatenated data
echo -n "1003${PUBLIC_KEY_BYTES}" > "$TMP_DIR/prefixed_data"
#cat "$TMP_DIR/public_key.der" >> "$TMP_DIR/prefixed_data"
#cat "$TMP_DIR/public_key.der" | xxd -p -c 1024 >> "$TMP_DIR/prefixed_data"
cat "$TMP_DIR/prefixed_data" | xxd -r -p > "$TMP_DIR/prefixed_data_bin"

# Calculate SHA256
CALCULATED_NID=$(sha256sum "$TMP_DIR/prefixed_data_bin" | cut -d' ' -f1)

# Extract nid from configuration file
#CONFIG_NID=$(grep -o '"nid"[[:space:]]*:[[:space:]]*"[0-9a-fA-F]*"' "$CONFIG_PATH" | head -1 | sed 's/"nid"[[:space:]]*:[[:space:]]*"\([0-9a-fA-F]*\)"/\1/')
CONFIG_NID=$(jq -cr .cubenet.p2p.nid $CONFIG_PATH)

# Check if nid extraction succeeded
if [ -z "$CONFIG_NID" ]; then
    echo "NO"
    exit 0
fi

# Compare nid
if [ "$CALCULATED_NID" = "$CONFIG_NID" ]; then
    echo "YES"
else
    echo "NO"
fi
