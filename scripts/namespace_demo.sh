#!/usr/bin/env bash
set -euo pipefail
# Do not change the outer hostname. The only hostname change is after unshare.
outer_host=$(hostname)
outer_ns=$(readlink /proc/self/ns/uts)
new_host=sandbox-demo
[[ $outer_host != "$new_host" ]] || new_host=sandbox-demo-alt
printf '\n=== UTS NAMESPACE DEMO ===\n'
printf 'OUTSIDE BEFORE | hostname: %s | UTS: %s\n' "$outer_host" "$outer_ns"
runner=()
if (( EUID != 0 )); then runner=(sudo); fi
# Fail immediately if unshare fails; hostname cannot run in the outer namespace.
if ! "${runner[@]}" unshare --uts -- bash -euc '
    current_ns=$(readlink /proc/self/ns/uts)
    [[ $current_ns != "$1" ]] || { echo "ERROR: UTS namespace did not change" >&2; exit 1; }
    printf "INSIDE BEFORE  | hostname: %s | UTS: %s\n" "$(hostname)" "$current_ns"
    hostname "$2"
    [[ $(hostname) == "$2" ]] || exit 1
    printf "INSIDE AFTER   | hostname: %s | UTS: %s\n" "$(hostname)" "$current_ns"
' bash "$outer_ns" "$new_host"; then
    echo 'Could not complete the UTS demo. Use a Linux VM with CAP_SYS_ADMIN and UTS support.' >&2
    exit 1
fi
printf 'OUTSIDE AFTER  | hostname: %s | UTS: %s\n' "$(hostname)" "$(readlink /proc/self/ns/uts)"
if [[ $(hostname) != "$outer_host" || $(readlink /proc/self/ns/uts) != "$outer_ns" ]]; then
    echo 'FAIL: outside environment changed' >&2; exit 1
fi
echo 'PASS: different UTS namespace; original hostname unchanged.'
