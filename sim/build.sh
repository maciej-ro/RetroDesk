#!/bin/sh
# Build and run the RetroDesk simulator on Linux/macOS (needs gcc/g++). Screenshots go to sim/shots/.
# Extra compiler flags can be given in SIMFLAGS (e.g. SIMFLAGS="-g -fsanitize=address").
set -e
cd "$(dirname "$0")"
SRC=../firmware/RetroDesk/src
mkdir -p obj shots
# zlib (inside the PNG decoder) is C code
for f in $(find $SRC -name '*.c'); do
  o=obj/$(basename "$f" .c).o
  gcc -O1 -w -D__LINUX__ $SIMFLAGS -c "$f" -o "$o"
done
g++ -std=gnu++17 -O1 -w -D__LINUX__ $SIMFLAGS -I../firmware/RetroDesk \
  $(find $SRC -name '*.cpp') obj/*.o sim_platform.cpp sim_main.cpp -o retrodesk_sim
./retrodesk_sim "$@"
