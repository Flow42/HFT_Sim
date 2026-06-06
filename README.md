# HFT Sim

Minimal research platform for deterministic market replay, seeded exchange/trader simulation, strategy telemetry, replay inspection, and DuckDB benchmark reporting.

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
- `trader_events.csv` after dashboard simulation runs
- `simulation_benchmark.csv` after `hft_bench`

Benchmarks are reported from a simulated trader account point of view. The trader has a starting cash budget, chooses an HFT algorithm, observes exchange state, submits bids or asks to the simulated exchange, and receives fills, inventory, PnL, equity, latency, and fill-ratio metrics. The dashboard exposes budget, fees, assets, seed, sample count, and strategy controls over WebSocket.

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

Available dashboard datasources are described in `data/datasources.json`:

- `synthetic-csv`: deterministic repository fixture at `data/synthetic/events.csv`; currently used to seed the initial SIM price for dynamic exchange simulation.
- `binance-spot-klines`: authentic Binance Spot 1-minute kline data for `BTCUSDT` and `ETHUSDT` on `2024-01-01`, collected from Binance's public data archive daily CSV zip files and normalized into simulator events.

The Binance fixture preserves the exchange-provided timestamps, OHLC prices, and volumes. The dynamic exchange uses the first fixture price as a realistic starting level, then generates seeded stochastic event flow with volatility clustering, order-flow imbalance, spread changes, visible top-of-book liquidity, and simulated other-trader activity. It is not an exact historical fit, but it aims for plausible distributions around real market levels.

The dashboard currently exposes parameterized simulation and replay rather than chart visualizations. Pressing Run stores trader event data to `out/trader_events.csv`, and the replay view shows best bid, best ask, trader bids/asks, fills, latency, and per-timestamp exchange metrics.

## Backend

- `OrderBook`: deterministic L2 reconstruction from add, modify, cancel, and trade events.
- `Replay`: stable timestamp/order-id sort and deterministic strategy/execution loop.
- `Simulation`: logical exchange process plus trader process. The exchange generates seeded market states and other-trader flow; the trader reacts with market-making, imbalance, or trend-following decisions.
- `ExecutionSimulator`: configurable latency, fees, slippage, max fill quantity, and partial fills.
- `Strategies`: market making, order book imbalance, and trend following in the dynamic simulation path.
- `Trader`: simulated account owner with starting cash, risk limits, selected algorithms, accepted orders, rejected orders, inventory, and equity.
- `Benchmarks`: trader-level ending equity, net PnL, return, fill ratio, average latency, p95 latency, and cross-run rankings across strategies, seeds, budgets, and assets.
- `Telemetry`: browser-compatible WebSocket endpoint broadcasting dashboard snapshots.

## Scope

This project is for simulation, education, and benchmarking only. It intentionally contains no broker integration, exchange connectivity, credential handling, or real trading path.
