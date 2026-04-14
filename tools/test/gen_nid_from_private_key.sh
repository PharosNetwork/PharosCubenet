#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

#set -vx
# Check parameter count
if [ $# -lt 1 ] || [ $# -gt 3 ]; then
    echo "Usage: $0 <private_key_path> [password]"
    exit 1
fi

typeset PRIVATE_KEY_PATH="$1"
typeset PASSWORD="$2"

# Check if file exists
if [ ! -f "$PRIVATE_KEY_PATH" ]; then
    echo "Private key file not exist: $PRIVATE_KEY_PATH"
    exit 1
fi

# Create temporary directory
TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

# Extract public key
openssl pkey -in "$PRIVATE_KEY_PATH" -pubout -outform der  -passin "pass:$PASSWORD" -out "$TMP_DIR/public_key.der"
# Check if conversion succeeded
if [ $? -ne 0 ]; then
    echo "Get public key failed"
    exit 1
fi

# Read public key DER format content
# Why do we need tail -c 65?
:<<COMMENT_EOF
OpenSSL's DER format output includes some additional encoding information (length identifiers, etc.), while the actual public key data is usually located in the last 65 bytes:

30 56        # sequence header
30 10        # elliptic curve parameters
06 07 2A...  # curve OID
06 05 2B...  # curve parameters
03 42 00     # bit string identifier
04 ...       # 65-byte public key starts here
Use tail -c 65 to ensure only the last 65 bytes are obtained (i.e., the true uncompressed public key).
COMMENT_EOF
PUBLIC_KEY_BYTES=$(cat "$TMP_DIR/public_key.der" | tail -c 65 | xxd -p -c 1024)

# Prepend string "1003" to public key, then calculate SHA256
# Create a temporary file to store the concatenated data
echo -n "1003${PUBLIC_KEY_BYTES}" > "$TMP_DIR/prefixed_data"
cat "$TMP_DIR/prefixed_data" | xxd -r -p > "$TMP_DIR/prefixed_data_bin"

# Calculate SHA256
CALCULATED_NID=$(sha256sum "$TMP_DIR/prefixed_data_bin" | cut -d' ' -f1)
if [ $? -ne 0 ]; then
    echo "Generate nid failed"
    exit 1
fi

echo "$CALCULATED_NID"

