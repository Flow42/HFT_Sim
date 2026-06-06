-- Usage:
-- duckdb out/hft.duckdb -c ".read scripts/duckdb/report.sql"
CREATE OR REPLACE TABLE benchmark AS
SELECT * FROM read_csv_auto('out/benchmark.csv');

CREATE OR REPLACE TABLE simulation_benchmark AS
SELECT * FROM read_csv_auto('out/simulation_benchmark.csv');

COPY benchmark TO 'out/benchmark.parquet' (FORMAT PARQUET);
COPY simulation_benchmark TO 'out/simulation_benchmark.parquet' (FORMAT PARQUET);

SELECT
  rank,
  name,
  net_pnl,
  sharpe,
  max_drawdown,
  fill_ratio,
  inventory_risk
FROM benchmark
ORDER BY rank;

SELECT
  strategy,
  seed,
  budget,
  assets,
  net_pnl,
  return_pct,
  sharpe_like,
  max_drawdown,
  fill_ratio,
  avg_latency_ns,
  p95_latency_ns,
  trader_events
FROM simulation_benchmark
ORDER BY net_pnl DESC;
