#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
profiles=(default no-sockets local-only)
keys=(FILE_READ TERMINAL_WRITE IPV4_SOCKET UNIX_SOCKET)
declare -A results
# Preserve real output and extract the statuses for the comparison table.
for profile in "${profiles[@]}"; do
    output=$(NO_COLOR=1 ./sandbox --profile "$profile") || {
        printf '%s\n' "$output"
        echo "Demo failed for $profile" >&2
        exit 1
    }
    printf '\n$ ./sandbox --profile %s\n' "$profile"
    if [[ -t 1 && -z ${NO_COLOR+x} ]]; then
        printf '%s\n' "$output" | sed -E $'s/^([A-Z_]+ +)(OK)/\\1\033[32m\\2\033[0m/; s/^([A-Z_]+ +)(BLOCKED|ERROR)/\\1\033[31m\\2\033[0m/'
    else
        printf '%s\n' "$output"
    fi
    for key in "${keys[@]}"; do
        results["$profile:$key"]=$(awk -v k="$key" '$1 == k {print $2}' <<< "$output")
        [[ -n ${results["$profile:$key"]} ]] || { echo "Missing result: $key" >&2; exit 1; }
    done
done
printf '\n%-20s %-13s %-13s %-13s\n' OPERATION DEFAULT NO-SOCKETS LOCAL-ONLY
printf '%s\n' '--------------------------------------------------------------'
for key in "${keys[@]}"; do
    printf '%-20s %-13s %-13s %-13s\n' "$key" \
        "${results[default:$key]}" "${results[no-sockets:$key]}" "${results[local-only:$key]}"
done
