-- Usage:
-- duckdb out/hft.duckdb -c ".read scripts/duckdb/report.sql"
CREATE OR REPLACE TABLE benchmark AS
SELECT * FROM read_csv_auto('out/benchmark.csv');

COPY benchmark TO 'out/benchmark.parquet' (FORMAT PARQUET);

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
