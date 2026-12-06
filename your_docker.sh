#!/bin/sh
set -e
tmpFile=$(mktemp)
gcc app/*.c lib/cjson/cJSON.c -lcurl -o $tmpFile
exec "$tmpFile" "$@"
