#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -Ih4/src tests/scripts/continue_save.cpp -lz -o "$work/test"
"$work/test" "$work/saves"
python3 tests/scripts/test_touch_cancel_menu.py
