#!/usr/bin/env bash
# Compila o Headshot_EA.mq5 com g++ (via shim da API do MT5) e roda os testes.
# Não substitui o MetaEditor: valida sintaxe, tipos e, principalmente, a lógica.
set -euo pipefail

AQUI="$(cd "$(dirname "$0")" && pwd)"
EA="$AQUI/../Headshot_EA.mq5"
OUT="${TMPDIR:-/tmp}/headshot_tests"
mkdir -p "$OUT"

# MQL5 -> C++: tira o que o g++ não entende e deixa os inputs como globais
sed -e '/^#property/d' \
    -e '/#include <Trade/d' \
    -e '/^input group/d' \
    -e 's/^input //' \
    "$EA" > "$OUT/ea_gerado.h"

g++ -std=c++17 -O1 -Wall -Wextra \
    -Wno-unused-parameter -Wno-unused-variable \
    -I"$AQUI" -I"$OUT" \
    -o "$OUT/testes" "$AQUI/test_headshot_ea.cpp"

"$OUT/testes" "$@"
