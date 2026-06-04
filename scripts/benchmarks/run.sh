#!/usr/bin/env sh
set -eu
mkdir -p out
./build/hft_bench
duckdb out/hft.duckdb -c ".read scripts/duckdb/normalize.sql" || true
duckdb out/hft.duckdb -c ".read scripts/duckdb/report.sql" || true
