-- Usage:
-- duckdb out/hft.duckdb -c ".read scripts/duckdb/normalize.sql"
CREATE OR REPLACE TABLE normalized_events AS
SELECT
  CAST(ts AS BIGINT) AS ts,
  type,
  side,
  CAST(price AS DOUBLE) AS price,
  CAST(qty AS DOUBLE) AS qty,
  CAST(order_id AS UBIGINT) AS order_id
FROM read_csv_auto('out/normalized_events.csv');

COPY normalized_events TO 'out/normalized_events.parquet' (FORMAT PARQUET);
