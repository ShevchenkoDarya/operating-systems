#!/usr/bin/env bash

set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

echo "== модульные тесты структур =="
./structure_tests

echo
echo "== стресс с переиспользованием слотов =="
./queue_stress

echo
echo "== сценарии и сравнение =="
output="$(mktemp "${TMPDIR:-/tmp}/lab3-tests.XXXXXX")"
trap 'rm -f "${output}"' EXIT

./lab3 --items 2000 --runs 2 --threads 2 --writers 2 --readers 2 --timeout 20 > "${output}"
grep -q "очередь: проверка писателя — PASS" "${output}"
grep -q "стек: проверка писателей 1..2 — PASS" "${output}"
grep -q "Сравнение скорости" "${output}"
grep -q "Очередь, мкс" "${output}"

./lab3 --items 1 --runs 2 --threads 2 --writers 1 --readers 1 --timeout 20 > /dev/null

cores=$(nproc 2>/dev/null || echo 2)
if [ "${cores}" -ge 3 ]; then
    scenario_threads=${cores}
    if [ "${scenario_threads}" -gt 4 ]; then
        scenario_threads=4
    fi
    ./lab3 --items 1000 --runs 2 --threads "${scenario_threads}" \
        --writers 2 --readers 3 --timeout 20 > /dev/null
fi

if ./lab3 --threads 1 > /dev/null 2>&1; then
    echo "run_tests.sh: некорректный --threads был принят" >&2
    exit 1
fi

if ./lab3 --unknown > /dev/null 2>&1; then
    echo "run_tests.sh: неизвестный параметр был принят" >&2
    exit 1
fi

echo
echo "все тесты пройдены"