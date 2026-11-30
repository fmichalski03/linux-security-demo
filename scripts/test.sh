#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
check() {
    local profile=$1 ipv4=$2 unix=$3 output actual key expected
    output=$(NO_COLOR=1 ./sandbox --profile "$profile") || {
        printf '%s\n' "$output"; echo "FAIL: $profile" >&2; exit 1;
    }
    for pair in FILE_READ:OK TERMINAL_WRITE:OK "IPV4_SOCKET:$ipv4" "UNIX_SOCKET:$unix"; do
        key=${pair%:*}; expected=${pair#*:}
        actual=$(awk -v k="$key" '$1 == k {print $2}' <<< "$output")
        if [[ $actual != "$expected" ]]; then
            printf 'FAIL: %s %s: expected %s, got %s\n' "$profile" "$key" "$expected" "$actual" >&2
            exit 1
        fi
        if [[ $expected == BLOCKED ]]; then
            grep -Eq "^${key}[[:space:]]+BLOCKED[[:space:]]+\\(EPERM:" <<< "$output"
        fi
    done
    grep -Fxq 'Expected behavior: PASS' <<< "$output"
    printf 'PASS: %-12s (4 operations)\n' "$profile"
}
check default OK OK
check no-sockets BLOCKED BLOCKED
check local-only BLOCKED OK
if ./sandbox --profile invalid >/dev/null 2>&1; then
    echo 'FAIL: invalid profile accepted' >&2; exit 1
fi
echo 'PASS: invalid profile rejected'
echo 'All 12 operation checks and CLI validation passed.'
