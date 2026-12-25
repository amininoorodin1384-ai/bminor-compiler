#!/usr/bin/env bash

set -u

BINARY="$1"
SOURCE="$2"

fail() {
    echo "Smoke check failed: $1" >&2
    exit 1
}

output=$("${BINARY}" --check "${SOURCE}") || fail "--check rejected a valid program"
case "${output}" in
    *"0 error(s)"*) ;;
    *) fail "--check did not summarise a clean run" ;;
esac

"${BINARY}" --hover "${SOURCE}" 3 12 | grep -q "kind: parameter" \
    || fail "--hover did not describe the parameter"

"${BINARY}" --hover "${SOURCE}" 3 12 --diagnostics=json | grep -q '"name":"value"' \
    || fail "--hover did not produce machine readable output"

"${BINARY}" --complete "${SOURCE}" 7 3 | grep -qE '^values[[:space:]]' \
    || fail "--complete did not offer the local array"

if "${BINARY}" --complete "${SOURCE}" 7 3 | grep -qE '^value[[:space:]]'; then
    fail "--complete leaked a parameter of another function"
fi

if "${BINARY}" --hover "${SOURCE}" 5 1 > /dev/null 2>&1; then
    fail "--hover reported a symbol for an empty position"
fi

if "${BINARY}" --complete "${SOURCE}" 7 > /dev/null 2>&1; then
    fail "--complete accepted a missing column"
fi

if "${BINARY}" --complete "${SOURCE}" 7 0 > /dev/null 2>&1; then
    fail "--complete accepted column zero"
fi

echo "CLI smoke checks passed."
exit 0