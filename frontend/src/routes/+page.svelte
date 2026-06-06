<script lang="ts">
  import { onMount } from 'svelte';
  import WikiPanel from '$lib/WikiPanel.svelte';
  import type { WikiTermId } from '$lib/wiki';

  type Side = 'buy' | 'sell';
  type DataSource = {
    id: string;
    label: string;
    description: string;
    collection: string;
    assets: string[];
  };
  type ExchangeState = {
    ts: number;
    symbol: string;
    bid: number;
    ask: number;
    mid: number;
    bid_qty: number;
    ask_qty: number;
    volatility: number;
    order_flow_imbalance: number;
    trade_intensity: number;
    signal: number;
  };
  type TraderEvent = {
    ts: number;
    symbol: string;
    strategy: string;
    side: Side;
    price: number;
    qty: number;
    filled: boolean;
    fee: number;
    inventory: number;
    cash: number;
    equity: number;
    pnl: number;
    latency_ns: number;
  };
  type SimulationSnapshot = {
    type: 'simulation';
    config: {
      seed: number;
      samples: number;
      strategy: string;
      fee_bps: number;
      trader: { name: string; starting_cash: number };
    };
    states: ExchangeState[];
    trader_events: TraderEvent[];
  };
  type ReplayTab = 'data' | 'exchange';
  type DecisionMetric = { label: string; value: string; term?: WikiTermId };

  const dataSources: DataSource[] = [
    {
      id: 'synthetic-csv',
      label: 'Synthetic CSV baseline',
      description: 'Repository fixture used as a simple baseline for initial simulated prices.',
      collection: 'Generated locally by the project. The dynamic exchange uses it only to seed a plausible starting price for the SIM asset.',
      assets: ['SIM']
    },
    {
      id: 'binance-spot-klines',
      label: 'Binance Spot klines',
      description: 'Authentic Binance Spot 1-minute OHLCV fixture used to seed realistic starting prices.',
      collection: 'Collected from Binance public daily kline archives for BTCUSDT and ETHUSDT on 2024-01-01. The dynamic exchange uses the first fixture price as the initial market level, then generates seeded stochastic activity around plausible microstructure patterns.',
      assets: ['BTCUSDT', 'ETHUSDT']
    }
  ];

  const strategies = [
    { id: 'market_making', label: 'Market making' },
    { id: 'order_book_imbalance', label: 'Order book imbalance' },
    { id: 'trend_following', label: 'Trend following' }
  ];

  let selectedDataset = '';
  let selectedAssets: string[] = [];
  let selectedStrategy = 'market_making';
  let traderBudget = 100000;
  let feeBps = 0.5;
  let seed = 42;
  let samples = 5000;
  let status = 'idle';
  let snapshot: SimulationSnapshot | null = null;
  let replayIndex = 0;
  let activeReplayTab: ReplayTab = 'data';
  let ws: WebSocket | null = null;
  let wikiOpen = false;
  let selectedTerm: WikiTermId = 'trader';

  let activeDataset: DataSource | undefined;
  let maxReplayIndex = 0;
  let currentState: ExchangeState | undefined;
  let currentEvents: TraderEvent[] = [];
  let latestEvents: TraderEvent[] = [];
  let filledEvents: TraderEvent[] = [];
  let averageLatency = 0;
  let p95Latency = 0;
  let endingEquity = 0;
  let netPnl = 0;
  let fillRatio = 0;
  let symbols: string[] = [];
  let decisionMetrics: DecisionMetric[] = [];
  let currentSpread = 0;
  let currentInventory = 0;
  let currentPnl = 0;
  let currentLatency = 0;

  $: activeDataset = dataSources.find((source) => source.id === selectedDataset);
  $: if (activeDataset && selectedAssets.length === 0) selectedAssets = [activeDataset.assets[0]];
  $: symbols = activeDataset?.assets ?? [];
  $: maxReplayIndex = Math.max(0, (snapshot?.states.length ?? 1) - 1);
  $: if (replayIndex > maxReplayIndex) replayIndex = maxReplayIndex;
  $: currentState = snapshot?.states[replayIndex];
  $: currentEvents = currentState
    ? snapshot?.trader_events.filter((event) => event.ts === currentState?.ts && event.symbol === currentState?.symbol) ?? []
    : [];
  $: latestEvents = currentState
    ? snapshot?.trader_events
        .filter((event) => event.ts <= currentState!.ts)
        .slice(-12)
        .reverse() ?? []
    : [];
  $: filledEvents = snapshot?.trader_events.filter((event) => event.filled) ?? [];
  $: averageLatency = average(snapshot?.trader_events.map((event) => event.latency_ns) ?? []);
  $: p95Latency = percentile(snapshot?.trader_events.map((event) => event.latency_ns) ?? [], 0.95);
  $: endingEquity = latestEvents[0]?.equity ?? snapshot?.config.trader.starting_cash ?? traderBudget;
  $: netPnl = endingEquity - (snapshot?.config.trader.starting_cash ?? traderBudget);
  $: fillRatio = snapshot && snapshot.trader_events.length > 0 ? filledEvents.length / snapshot.trader_events.length : 0;
  $: currentSpread = currentState ? currentState.ask - currentState.bid : 0;
  $: currentInventory = currentEvents.at(-1)?.inventory ?? latestEvents.find((event) => event.symbol === currentState?.symbol)?.inventory ?? 0;
  $: currentPnl = currentEvents.at(-1)?.pnl ?? latestEvents[0]?.pnl ?? 0;
  $: currentLatency = currentEvents.length > 0 ? average(currentEvents.map((event) => event.latency_ns)) : 0;
  $: decisionMetrics = decisionMetricRows(selectedStrategy, currentState, currentEvents);

  function openWiki(term: WikiTermId) {
    selectedTerm = term;
    wikiOpen = true;
  }

  function money(value: number) {
    return `$${value.toLocaleString(undefined, { minimumFractionDigits: 2, maximumFractionDigits: 4 })}`;
  }

  function compact(value: number, digits = 2) {
    return value.toLocaleString(undefined, { maximumFractionDigits: digits });
  }

  function average(values: number[]) {
    if (values.length === 0) return 0;
    return values.reduce((sum, value) => sum + value, 0) / values.length;
  }

  function percentile(values: number[], q: number) {
    if (values.length === 0) return 0;
    const sorted = [...values].sort((a, b) => a - b);
    return sorted[Math.min(sorted.length - 1, Math.floor((sorted.length - 1) * q))];
  }

  function strategyLabel(id: string) {
    return strategies.find((strategy) => strategy.id === id)?.label ?? id;
  }

  function decisionMetricRows(strategy: string, state: ExchangeState | undefined, events: TraderEvent[]): DecisionMetric[] {
    if (!state) return [];
    const rows: DecisionMetric[] = [
      { label: 'Strategy', value: strategyLabel(strategy), term: 'strategy' },
      { label: 'Best bid', value: money(state.bid), term: 'bid' },
      { label: 'Best ask', value: money(state.ask), term: 'ask' },
      { label: 'Spread', value: money(state.ask - state.bid), term: 'spread' },
      { label: 'Volatility', value: state.volatility.toFixed(6), term: 'volatility' },
      { label: 'Order-flow imbalance', value: state.order_flow_imbalance.toFixed(3), term: 'order-flow-imbalance' },
      { label: 'Trade intensity', value: state.trade_intensity.toFixed(3), term: 'trade-intensity' },
      { label: 'Signal', value: state.signal.toFixed(6), term: 'strategy-telemetry' },
      { label: 'Orders this timestamp', value: String(events.length) },
      { label: 'Fills this timestamp', value: String(events.filter((event) => event.filled).length), term: 'fill' }
    ];
    if (strategy === 'market_making') {
      rows.push(
        { label: 'Bid quote target', value: events.find((event) => event.side === 'buy') ? money(events.find((event) => event.side === 'buy')!.price) : 'none', term: 'bid-quote' },
        { label: 'Ask quote target', value: events.find((event) => event.side === 'sell') ? money(events.find((event) => event.side === 'sell')!.price) : 'none', term: 'ask-quote' }
      );
    } else if (strategy === 'order_book_imbalance') {
      rows.push({ label: 'Decision threshold', value: '0.220', term: 'order-flow-imbalance' });
    } else {
      rows.push({ label: 'Trend threshold', value: '0.000080', term: 'strategy-telemetry' });
    }
    return rows;
  }

  function orderLaneTop(index: number) {
    return `${28 + (index % 4) * 18}%`;
  }

  function selectDataset() {
    snapshot = null;
    replayIndex = 0;
    activeReplayTab = 'data';
    selectedAssets = activeDataset?.assets.slice(0, 1) ?? [];
    status = selectedDataset ? 'ready' : 'idle';
  }

  function toggleAsset(asset: string) {
    if (selectedAssets.includes(asset)) {
      selectedAssets = selectedAssets.filter((item) => item !== asset);
    } else {
      selectedAssets = [...selectedAssets, asset];
    }
  }

  function disconnect() {
    if (ws) {
      const previous = ws;
      ws = null;
      previous.close();
    }
  }

  function runSimulation() {
    if (!selectedDataset || selectedAssets.length === 0) return;
    disconnect();
    status = 'running';
    snapshot = null;
    replayIndex = 0;
    const params = new URLSearchParams({
      mode: 'simulation',
      dataset: selectedDataset,
      assets: selectedAssets.join(','),
      pair: selectedAssets[0],
      strategy: selectedStrategy,
      budget: String(Math.max(1, traderBudget)),
      fee_bps: String(Math.max(0, feeBps)),
      seed: String(Math.max(0, seed)),
      samples: String(Math.max(1000, samples))
    });
    ws = new WebSocket(`ws://localhost:9001/?${params.toString()}`);
    const current = ws;
    current.onopen = () => { status = 'running'; };
    current.onmessage = (event) => {
      snapshot = JSON.parse(event.data) as SimulationSnapshot;
      replayIndex = 0;
      status = 'complete';
      disconnect();
    };
    current.onerror = () => { status = 'offline'; };
    current.onclose = () => {
      if (ws === current && status === 'running') status = 'offline';
    };
  }

  onMount(() => () => disconnect());
</script>

<svelte:head><title>HFT Sim</title></svelte:head>

<main>
  <header>
    <div>
      <h1>HFT Simulation Cockpit</h1>
      <p>
        Configure a <button class="term-link" type="button" onclick={() => openWiki('trader')}>trader</button>,
        run a seeded exchange simulation, then replay the trader's interaction with best bids, asks, fills, latency, and financial metrics.
      </p>
    </div>
    <div class="header-actions">
      <a href="/wiki">Wiki</a>
      <span class="status" class:live={status === 'complete'}>{status}</span>
    </div>
  </header>

  <section class="setup">
    <div class="field wide">
      <label>
        <span>Dataset seed source</span>
        <select bind:value={selectedDataset} onchange={selectDataset}>
          <option value="">Select source</option>
          {#each dataSources as source}
            <option value={source.id}>{source.label}</option>
          {/each}
        </select>
      </label>
      {#if activeDataset}
        <p>{activeDataset.description}</p>
        <p>{activeDataset.collection}</p>
      {:else}
        <p>Select a source before running the exchange simulation. No replay data is generated until you press Run.</p>
      {/if}
    </div>

    <label>
      <span>Strategy</span>
      <select bind:value={selectedStrategy} disabled={!selectedDataset}>
        {#each strategies as strategy}
          <option value={strategy.id}>{strategy.label}</option>
        {/each}
      </select>
    </label>

    <label>
      <span><button class="term-link field-link" type="button" onclick={() => openWiki('budget')}>Trader budget</button> ($)</span>
      <input type="number" min="1" step="1000" bind:value={traderBudget} disabled={!selectedDataset} />
    </label>

    <label>
      <span>Fees (bps)</span>
      <input type="number" min="0" step="0.1" bind:value={feeBps} disabled={!selectedDataset} />
    </label>

    <label>
      <span>Seed</span>
      <input type="number" min="0" step="1" bind:value={seed} disabled={!selectedDataset} />
    </label>

    <label>
      <span>Samples</span>
      <input type="number" min="1000" max="25000" step="1000" bind:value={samples} disabled={!selectedDataset} />
    </label>

    <div class="asset-picker">
      <span>Assets</span>
      {#each symbols as asset}
        <button class:active={selectedAssets.includes(asset)} type="button" onclick={() => toggleAsset(asset)} disabled={!selectedDataset}>
          {asset}
        </button>
      {/each}
    </div>

    <button class="run-button" type="button" onclick={runSimulation} disabled={!selectedDataset || selectedAssets.length === 0 || status === 'running'}>
      Run simulation and store replay
    </button>
  </section>

  {#if !snapshot}
    <section class="empty">
      <h2>No simulation replay loaded</h2>
      <p>Set initial parameters and run the simulation. Trader events will be written to <code>out/trader_events.csv</code> by the backend.</p>
    </section>
  {:else}
    <section class="summary">
      <div><span>Trader</span><strong>{snapshot.config.trader.name}</strong></div>
      <div><span>Starting budget</span><strong>{money(snapshot.config.trader.starting_cash)}</strong></div>
      <div><span><button class="term-link field-link" type="button" onclick={() => openWiki('equity')}>Ending equity</button></span><strong>{money(endingEquity)}</strong></div>
      <div><span><button class="term-link field-link" type="button" onclick={() => openWiki('pnl')}>Net PnL</button></span><strong class:positive={netPnl >= 0} class:negative={netPnl < 0}>{money(netPnl)}</strong></div>
      <div><span><button class="term-link field-link" type="button" onclick={() => openWiki('fill-ratio')}>Fill ratio</button></span><strong>{(fillRatio * 100).toFixed(1)}%</strong></div>
      <div><span><button class="term-link field-link" type="button" onclick={() => openWiki('decision-latency')}>Avg latency</button></span><strong>{compact(averageLatency, 0)} ns</strong></div>
      <div><span><button class="term-link field-link" type="button" onclick={() => openWiki('decision-latency')}>P95 latency</button></span><strong>{compact(p95Latency, 0)} ns</strong></div>
      <div><span>Events stored</span><strong>{snapshot.trader_events.length}</strong></div>
    </section>

    <nav class="replay-tabs" aria-label="Replay views">
      <button class:active={activeReplayTab === 'data'} type="button" onclick={() => { activeReplayTab = 'data'; }}>Replay data</button>
      <button class:active={activeReplayTab === 'exchange'} type="button" onclick={() => { activeReplayTab = 'exchange'; }}>Exchange abstraction</button>
    </nav>

    <section class="replay">
      <div class="replay-head">
        <h2>Replay</h2>
        <span>{replayIndex + 1} / {snapshot.states.length}</span>
      </div>
      <div class="controls">
        <button type="button" onclick={() => { replayIndex = Math.max(0, replayIndex - 1); }} disabled={replayIndex === 0}>Prev</button>
        <input type="range" min="0" max={maxReplayIndex} bind:value={replayIndex} />
        <button type="button" onclick={() => { replayIndex = Math.min(maxReplayIndex, replayIndex + 1); }} disabled={replayIndex === maxReplayIndex}>Next</button>
      </div>

      {#if currentState}
        {#if activeReplayTab === 'data'}
          <div class="replay-grid">
            <article>
              <h3><button class="term-link heading" type="button" onclick={() => openWiki('order-book')}>Exchange top of book</button></h3>
              <div class="book-row ask"><span>Best ask</span><strong>{money(currentState.ask)}</strong><em>{compact(currentState.ask_qty)} qty</em></div>
              <div class="book-row mid"><span>Mid</span><strong>{money(currentState.mid)}</strong><em>{currentState.symbol}</em></div>
              <div class="book-row bid"><span>Best bid</span><strong>{money(currentState.bid)}</strong><em>{compact(currentState.bid_qty)} qty</em></div>
            </article>

            <article>
              <h3>Timestamp metrics</h3>
              <dl>
                <dt>Timestamp</dt><dd>{currentState.ts}</dd>
                <dt><button class="term-link field-link" type="button" onclick={() => openWiki('volatility')}>Volatility</button></dt><dd>{currentState.volatility.toFixed(6)}</dd>
                <dt><button class="term-link field-link" type="button" onclick={() => openWiki('order-flow-imbalance')}>Order-flow imbalance</button></dt><dd>{currentState.order_flow_imbalance.toFixed(3)}</dd>
                <dt><button class="term-link field-link" type="button" onclick={() => openWiki('trade-intensity')}>Trade intensity</button></dt><dd>{currentState.trade_intensity.toFixed(3)}</dd>
                <dt><button class="term-link field-link" type="button" onclick={() => openWiki('strategy-telemetry')}>Signal</button></dt><dd>{currentState.signal.toFixed(6)}</dd>
              </dl>
            </article>

            <article>
              <h3>Trader bids and asks</h3>
              <table>
                <thead><tr><th>Side</th><th>Price</th><th>Qty</th><th>Fill</th><th>Latency</th></tr></thead>
                <tbody>
                  {#each currentEvents as event}
                    <tr>
                      <td class:buy={event.side === 'buy'} class:sell={event.side === 'sell'}>{event.side}</td>
                      <td>{money(event.price)}</td>
                      <td>{event.qty.toFixed(4)}</td>
                      <td>{event.filled ? 'yes' : 'no'}</td>
                      <td>{compact(event.latency_ns, 0)} ns</td>
                    </tr>
                  {:else}
                    <tr><td colspan="5">No trader order at this timestamp.</td></tr>
                  {/each}
                </tbody>
              </table>
            </article>
          </div>
        {:else}
          <div class="exchange-grid">
            <article class="exchange-stage">
              <div class="stage-column trader-node">
                <h3><button class="term-link heading" type="button" onclick={() => openWiki('trader')}>Trader process</button></h3>
                <div class="node-card">
                  <strong>{strategyLabel(selectedStrategy)}</strong>
                  <span>{currentState.symbol}</span>
                  <span>Inventory {currentInventory.toFixed(4)}</span>
                  <span class:positive={currentPnl >= 0} class:negative={currentPnl < 0}>{money(currentPnl)}</span>
                </div>
              </div>

              <div class="order-flow" aria-label="Animated trader orders moving to the exchange">
                <div class="flow-line"></div>
                {#each currentEvents as event, index (`${replayIndex}-${index}-${event.side}-${event.price}`)}
                  <div
                    class:buy-order={event.side === 'buy'}
                    class:sell-order={event.side === 'sell'}
                    class:filled-order={event.filled}
                    class="moving-order"
                    style={`top:${orderLaneTop(index)}; animation-delay:${index * 120}ms`}
                  >
                    <strong>{event.side === 'buy' ? 'Bid' : 'Ask'}</strong>
                    <span>{money(event.price)}</span>
                  </div>
                {:else}
                  <div class="idle-flow">No trader order at this timestamp</div>
                {/each}
              </div>

              <div class="stage-column book-node">
                <h3><button class="term-link heading" type="button" onclick={() => openWiki('order-book')}>Exchange book</button></h3>
                <div class="abstract-book">
                  <div class="book-level ask"><span>Ask</span><strong>{money(currentState.ask)}</strong><em>{compact(currentState.ask_qty)} qty</em></div>
                  <div class="book-level mid"><span>Mid</span><strong>{money(currentState.mid)}</strong><em>{money(currentSpread)} spread</em></div>
                  <div class="book-level bid"><span>Bid</span><strong>{money(currentState.bid)}</strong><em>{compact(currentState.bid_qty)} qty</em></div>
                </div>
              </div>
            </article>

            <article class="decision-panel">
              <h3>Strategy decision inputs</h3>
              <dl>
                {#each decisionMetrics as metric}
                  <dt>
                    {#if metric.term}
                      <button class="term-link field-link" type="button" onclick={() => openWiki(metric.term!)}>{metric.label}</button>
                    {:else}
                      {metric.label}
                    {/if}
                  </dt>
                  <dd>{metric.value}</dd>
                {/each}
                <dt>Avg order latency</dt><dd>{compact(currentLatency, 0)} ns</dd>
              </dl>
            </article>
          </div>
        {/if}
      {/if}
    </section>

    <section class="events">
      <h2>Recent trader event data</h2>
      <table>
        <thead><tr><th>Ts</th><th>Asset</th><th>Side</th><th>Price</th><th>Filled</th><th>Inventory</th><th>PnL</th></tr></thead>
        <tbody>
          {#each latestEvents as event}
            <tr>
              <td>{event.ts}</td>
              <td>{event.symbol}</td>
              <td class:buy={event.side === 'buy'} class:sell={event.side === 'sell'}>{event.side}</td>
              <td>{money(event.price)}</td>
              <td>{event.filled ? 'yes' : 'no'}</td>
              <td>{event.inventory.toFixed(4)}</td>
              <td>{money(event.pnl)}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </section>
  {/if}
</main>

<WikiPanel open={wikiOpen} selected={selectedTerm} onClose={() => { wikiOpen = false; }} onSelect={(term) => { selectedTerm = term; }} />

<style>
  :global(body) { margin: 0; font-family: Inter, ui-sans-serif, system-ui, sans-serif; background: #101418; color: #e8eef2; }
  main { max-width: 1320px; margin: 0 auto; padding: 28px; }
  header { display: flex; align-items: end; justify-content: space-between; gap: 24px; margin-bottom: 22px; }
  h1, h2, h3, p { margin: 0; letter-spacing: 0; }
  h1 { font-size: 30px; }
  h2 { font-size: 17px; }
  h3 { margin-bottom: 14px; color: #aebbc4; font-size: 14px; text-transform: uppercase; }
  p { color: #8fa0ab; margin-top: 6px; line-height: 1.45; }
  code { color: #d8f3ff; }
  .header-actions { display: flex; align-items: center; gap: 10px; }
  .header-actions a, .status { border: 1px solid #3b4650; border-radius: 999px; padding: 6px 12px; color: #bec9d1; text-decoration: none; }
  .status.live { color: #72e0a2; border-color: #2b7a4d; }
  .setup, .empty, .summary, .replay, .events, article {
    border: 1px solid #29343d;
    border-radius: 8px;
    background: #161d23;
  }
  .setup {
    display: grid;
    grid-template-columns: minmax(280px, 1.4fr) repeat(5, minmax(130px, 0.7fr));
    gap: 14px;
    align-items: end;
    padding: 18px;
    margin-bottom: 16px;
  }
  .field.wide { align-self: stretch; }
  label, .asset-picker { display: grid; gap: 5px; color: #8fa0ab; font-size: 11px; font-weight: 700; text-transform: uppercase; }
  select, input {
    width: 100%;
    min-width: 0;
    border: 1px solid #3b4650;
    border-radius: 6px;
    background: #10161b;
    color: #e8eef2;
    padding: 8px 10px;
    font: inherit;
    color-scheme: dark;
    box-sizing: border-box;
  }
  .asset-picker { display: flex; align-items: end; gap: 8px; flex-wrap: wrap; }
  .asset-picker > span { width: 100%; }
  button {
    border: 1px solid #40505c;
    border-radius: 6px;
    background: #24313a;
    color: #e8eef2;
    padding: 8px 12px;
    cursor: pointer;
  }
  button:disabled { opacity: 0.45; cursor: not-allowed; }
  .asset-picker button.active, .run-button { border-color: #2b7a4d; background: #17442d; color: #dfffe9; }
  .run-button { min-height: 38px; }
  .empty { display: grid; place-items: center; min-height: 260px; padding: 28px; text-align: center; }
  .summary {
    display: grid;
    grid-template-columns: repeat(4, minmax(0, 1fr));
    gap: 10px;
    padding: 14px;
    margin-bottom: 16px;
  }
  .summary div {
    border-radius: 4px;
    background: #10161b;
    padding: 12px;
  }
  .summary span {
    display: block;
    margin-bottom: 5px;
    color: #8fa0ab;
    font-size: 11px;
    font-weight: 700;
    text-transform: uppercase;
  }
  .summary strong { font-size: 17px; }
  .positive { color: #72e0a2; }
  .negative { color: #ff7b72; }
  .replay-tabs {
    display: flex;
    gap: 8px;
    margin: 0 0 12px;
    border-bottom: 1px solid #29343d;
  }
  .replay-tabs button {
    border: 0;
    border-bottom: 2px solid transparent;
    border-radius: 0;
    background: transparent;
    color: #8fa0ab;
    padding: 12px 14px;
  }
  .replay-tabs button.active { color: #e8eef2; border-color: #5cc8ff; }
  .replay, .events { padding: 18px; margin-bottom: 16px; }
  .replay-head { display: flex; justify-content: space-between; gap: 16px; margin-bottom: 12px; }
  .replay-head span { color: #8fa0ab; }
  .controls { display: grid; grid-template-columns: auto minmax(160px, 1fr) auto; gap: 10px; margin-bottom: 16px; }
  .replay-grid { display: grid; grid-template-columns: 0.8fr 1fr 1.4fr; gap: 16px; }
  .exchange-grid { display: grid; grid-template-columns: minmax(0, 1.6fr) minmax(280px, 0.8fr); gap: 16px; }
  article { padding: 16px; min-width: 0; }
  .exchange-stage {
    display: grid;
    grid-template-columns: 210px minmax(260px, 1fr) 240px;
    gap: 14px;
    min-height: 360px;
    overflow: hidden;
  }
  .stage-column { display: grid; align-content: stretch; gap: 12px; }
  .node-card,
  .abstract-book,
  .order-flow {
    border-radius: 6px;
    background: #10161b;
  }
  .node-card {
    display: grid;
    gap: 8px;
    align-content: center;
    min-height: 230px;
    padding: 14px;
  }
  .node-card strong { font-size: 18px; }
  .node-card span { color: #aebbc4; }
  .order-flow {
    position: relative;
    min-height: 270px;
    overflow: hidden;
    border: 1px solid #29343d;
  }
  .flow-line {
    position: absolute;
    left: 24px;
    right: 24px;
    top: 50%;
    height: 2px;
    background: linear-gradient(90deg, #40505c, #5cc8ff, #40505c);
    opacity: 0.55;
  }
  .flow-line::after {
    content: '';
    position: absolute;
    right: -1px;
    top: -5px;
    width: 12px;
    height: 12px;
    border-top: 2px solid #5cc8ff;
    border-right: 2px solid #5cc8ff;
    transform: rotate(45deg);
  }
  .moving-order {
    position: absolute;
    left: 14px;
    width: 118px;
    min-height: 48px;
    display: grid;
    align-content: center;
    gap: 2px;
    border: 1px solid currentColor;
    border-radius: 6px;
    background: #172026;
    padding: 7px 9px;
    box-sizing: border-box;
    animation: move-to-book 1400ms ease-in-out both;
    box-shadow: 0 8px 20px rgb(0 0 0 / 0.24);
  }
  .moving-order strong { font-size: 12px; text-transform: uppercase; }
  .moving-order span { font-size: 12px; color: #d9e5eb; overflow: hidden; text-overflow: ellipsis; }
  .buy-order { color: #72e0a2; }
  .sell-order { color: #ff7b72; }
  .filled-order { background: #202513; box-shadow: 0 0 0 2px rgb(246 211 101 / 0.24), 0 8px 20px rgb(0 0 0 / 0.24); }
  .idle-flow {
    position: absolute;
    inset: 0;
    display: grid;
    place-items: center;
    color: #8fa0ab;
    text-align: center;
    padding: 16px;
  }
  .abstract-book {
    display: grid;
    gap: 8px;
    align-content: center;
    min-height: 230px;
    padding: 14px;
  }
  .book-level {
    display: grid;
    grid-template-columns: 48px 1fr;
    gap: 5px 10px;
    align-items: center;
    padding: 10px;
    border-radius: 4px;
    background: #161d23;
  }
  .book-level span { color: #8fa0ab; font-size: 11px; font-weight: 700; text-transform: uppercase; }
  .book-level strong { text-align: right; }
  .book-level em { grid-column: 1 / -1; color: #8fa0ab; font-size: 12px; font-style: normal; text-align: right; }
  .decision-panel dl { align-items: start; }
  @keyframes move-to-book {
    0% { left: 14px; opacity: 0; transform: scale(0.96); }
    15% { opacity: 1; }
    72% { left: calc(100% - 132px); opacity: 1; transform: scale(1); }
    100% { left: calc(100% - 132px); opacity: 0.78; transform: scale(0.98); }
  }
  .book-row { display: grid; grid-template-columns: 88px 1fr auto; gap: 10px; align-items: center; padding: 10px; border-radius: 4px; background: #10161b; }
  .book-row + .book-row { margin-top: 6px; }
  .book-row span, .book-row em, dt { color: #8fa0ab; font-style: normal; }
  .book-row strong { text-align: right; }
  .ask strong, .sell { color: #ff7b72; }
  .bid strong, .buy { color: #72e0a2; }
  .mid strong { color: #d8f3ff; }
  dl { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin: 0; }
  dd { margin: 0; text-align: right; }
  table { width: 100%; border-collapse: collapse; font-size: 13px; }
  th, td { padding: 9px 8px; border-bottom: 1px solid #29343d; text-align: left; white-space: nowrap; }
  th { color: #8fa0ab; font-weight: 600; }
  .term-link { appearance: none; border: 0; background: transparent; color: #9bdcff; padding: 0; border-radius: 0; font: inherit; text-decoration: underline; text-underline-offset: 3px; cursor: pointer; }
  .term-link:hover, .term-link:focus-visible { color: #d8f3ff; outline: none; }
  .term-link.field-link, .term-link.heading { color: inherit; font-weight: inherit; }
  @media (max-width: 1100px) {
    main { padding: 16px; }
    header { align-items: start; flex-direction: column; }
    .setup, .summary, .replay-grid, .exchange-grid, .exchange-stage { grid-template-columns: 1fr; }
    .controls { grid-template-columns: 1fr; }
    .order-flow { min-height: 220px; }
  }
</style>
