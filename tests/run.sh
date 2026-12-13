#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
compile() {
    "${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I. "$@"
}
compile tests/test_fsm.cpp -o build/test_fsm
build/test_fsm
compile tests/replay.cpp ToneDetector.cpp -o build/replay
python3 tests/test_wav.py
