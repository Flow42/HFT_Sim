# HFT Sim

Minimal research platform for deterministic market replay, L2 book reconstruction, strategy simulation, telemetry, dashboard visualization, and DuckDB benchmark reporting.

## Run

```sh
docker compose up --build
```

Open `http://localhost:3000`. The backend WebSocket telemetry endpoint is `ws://localhost:9001`.

## Local backend

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/hft_sim data/synthetic/events.csv
./build/hft_bench
```

Outputs are written to `out/`:

- `normalized_events.csv`
- `benchmark.csv`
- `metrics.json`
- `fills_market_making.csv`
- `fills_order_book_imbalance.csv`

Convert outputs to Parquet and query rankings:

```sh
duckdb out/hft.duckdb -c ".read scripts/duckdb/normalize.sql"
duckdb out/hft.duckdb -c ".read scripts/duckdb/report.sql"
```

## Local frontend

```sh
pnpm install
pnpm --filter hft-sim-dashboard run build
pnpm --filter hft-sim-dashboard run dev
```

## Data

The normalized event schema is:

```text
ts,type,side,price,qty,order_id
```

Supported import formats are CSV and JSON/JSONL in the C++ loader. Parquet normalization and benchmark result storage are handled with DuckDB scripts so the simulation core stays small and deterministic.

## Backend

- `OrderBook`: deterministic L2 reconstruction from add, modify, cancel, and trade events.
- `Replay`: stable timestamp/order-id sort and deterministic strategy/execution loop.
- `ExecutionSimulator`: configurable latency, fees, slippage, max fill quantity, and partial fills.
- `Strategies`: market making and order book imbalance implemented with `std::variant` rather than virtual dispatch.
- `Benchmarks`: net PnL, Sharpe, max drawdown, fill ratio, inventory risk, latency, and throughput.
- `Telemetry`: browser-compatible WebSocket endpoint broadcasting dashboard snapshots.

## Scope

This project is for simulation, education, and benchmarking only. It intentionally contains no broker integration, exchange connectivity, credential handling, or real trading path.
