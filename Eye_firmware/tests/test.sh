#!/bin/bash
# Tous les essais sur PC (g++ et node) : bash tests/test.sh
set -eu
ici="$(cd "$(dirname "$0")" && pwd)"
t="$(mktemp -d)"
trap 'rm -rf "$t"' EXIT
cd "$t"
# Sous Windows (Git Bash), un programme prendrait les bibliotheques de Git, d'un autre g++.
case "$(uname)" in MINGW*|MSYS*) fixe=-static;; *) fixe=;; esac
for n in test suivi transitions jeu vecto reserve son sens; do
 g++ -std=c++17 -O2 -pthread $fixe -I"$ici/substituts" "$ici/$n.cpp" -o $n &
done
wait
node "$ici/../outil/vecto.cjs" "$t" > /dev/null
./test
./suivi
./transitions
./jeu 0 > /dev/null
./vecto "$t/vecto.bin"
./reserve
./sens
./son "$ici/../MicroSD/OEIL/SONS" "$t"
echo "Tout est juste."
