#!/usr/bin/env bash
# Build and run the host tests (needs only g++).   bash ProtoDeck-Suite/tests/run.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
out="$(mktemp -d)"
g++ -std=c++17 -Wall -Wextra -Werror -I.. host_tests.cpp -o "$out/host_tests"
"$out/host_tests"
