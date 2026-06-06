-- Usage after a dashboard simulation run:
-- duckdb out/hft.duckdb -c ".read scripts/duckdb/trader_events.sql"
CREATE OR REPLACE TABLE trader_events AS
SELECT
  CAST(ts AS BIGINT) AS ts,
  symbol,
  strategy,
  side,
  CAST(price AS DOUBLE) AS price,
  CAST(qty AS DOUBLE) AS qty,
  CAST(filled AS BOOLEAN) AS filled,
  CAST(fee AS DOUBLE) AS fee,
  CAST(inventory AS DOUBLE) AS inventory,
  CAST(cash AS DOUBLE) AS cash,
  CAST(equity AS DOUBLE) AS equity,
  CAST(pnl AS DOUBLE) AS pnl,
  CAST(latency_ns AS BIGINT) AS latency_ns
FROM read_csv_auto('out/trader_events.csv');

COPY trader_events TO 'out/trader_events.parquet' (FORMAT PARQUET);

SELECT
  strategy,
  symbol,
  COUNT(*) AS submitted_orders,
  SUM(CASE WHEN filled THEN 1 ELSE 0 END) AS fills,
  AVG(latency_ns) AS avg_latency_ns,
  QUANTILE_CONT(latency_ns, 0.95) AS p95_latency_ns,
  LAST(equity ORDER BY ts) AS ending_equity,
  LAST(pnl ORDER BY ts) AS ending_pnl
FROM trader_events
GROUP BY strategy, symbol
ORDER BY ending_pnl DESC;
