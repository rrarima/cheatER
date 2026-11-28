#!/bin/bash
# Build and run the PC tests. From the repo folder in Windows: wsl bash tests/host/run.sh
set -e
cd "$(dirname "$0")"
REPO=../..
mkdir -p build
gcc -std=gnu17 -O1 -Wall -Wno-unused-function -Wno-pointer-sign -Wno-int-to-pointer-cast \
    -Wno-pointer-to-int-cast -Wno-div-by-zero \
    -Istubs -I"$REPO/include" -I"$REPO/src" \
    -o build/search_and_cwcheat_test search_and_cwcheat_test.c
./build/search_and_cwcheat_test
