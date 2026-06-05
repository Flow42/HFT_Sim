<script lang="ts">
  import WikiPanel from '$lib/WikiPanel.svelte';
  import type { WikiTermId } from '$lib/wiki';

  type Level = { price: number; qty: number };
  type Metric = {
    name: string;
    net_pnl: number;
    sharpe: number;
    max_drawdown: number;
    fill_ratio: number;
    inventory_risk: number;
  };
  type Snapshot = {
    type: string;
    book: { bids: Level[]; asks: Level[] };
    metrics: {
      events_per_sec: number;
      decision_latency_ns: number;
      order_latency_ns: number;
      strategies: Metric[];
    };
  };

  let status = 'connecting';
  let snapshot: Snapshot | null = null;
  let midSeries: number[] = [];
  let pnlSeries: number[] = [];
  let wikiOpen = false;
  let selectedTerm: WikiTermId = 'order-book';

  function openWiki(term: WikiTermId) {
    selectedTerm = term;
    wikiOpen = true;
  }

  function money(value: number) {
    return `$${value.toFixed(4)}`;
  }

  function connect() {
    const ws = new WebSocket('ws://localhost:9001');
    ws.onopen = () => { status = 'live'; };
    ws.onmessage = (event) => {
      snapshot = JSON.parse(event.data) as Snapshot;
      const bid = snapshot.book.bids[0]?.price ?? 0;
      const ask = snapshot.book.asks[0]?.price ?? 0;
      if (bid && ask) midSeries = [...midSeries.slice(-80), (bid + ask) / 2];
      const pnl = snapshot.metrics.strategies[0]?.net_pnl ?? 0;
      pnlSeries = [...pnlSeries.slice(-80), pnl];
    };
    ws.onclose = () => {
      status = 'offline';
      setTimeout(connect, 1500);
    };
  }

  function line(points: number[], width = 520, height = 150) {
    if (points.length < 2) return '';
    const min = Math.min(...points);
    const max = Math.max(...points);
    const span = Math.max(1e-9, max - min);
    return points.map((p, i) => {
      const x = (i / (points.length - 1)) * width;
      const y = height - ((p - min) / span) * height;
      return `${i === 0 ? 'M' : 'L'}${x.toFixed(1)},${y.toFixed(1)}`;
    }).join(' ');
  }

  connect();
</script>

<svelte:head><title>HFT Sim</title></svelte:head>

<main>
  <header>
    <div>
      <h1>HFT Simulation Cockpit</h1>
      <p>
        <button class="term-link" type="button" onclick={() => openWiki('deterministic-replay')}>Deterministic replay</button>,
        <button class="term-link" type="button" onclick={() => openWiki('execution-simulation')}>execution simulation</button>,
        <button class="term-link" type="button" onclick={() => openWiki('strategy-telemetry')}>strategy telemetry</button>,
        and <button class="term-link" type="button" onclick={() => openWiki('benchmark')}>benchmark ranking</button>.
      </p>
    </div>
    <div class="header-actions">
      <a href="/wiki">Wiki</a>
      <span class:live={status === 'live'}>{status}</span>
    </div>
  </header>

  <section class="grid">
    <article class="ladder">
      <h2><button class="term-link heading" type="button" onclick={() => openWiki('order-book')}>Order Book</button></h2>
      <div class="book-header">
        <span>Qty</span>
        <span><button class="term-link book-link" type="button" onclick={() => openWiki('ask')}>Ask</button> ($)</span>
      </div>
      <div class="levels asks">
        {#each [...(snapshot?.book.asks ?? [])].reverse() as level}
          <div>
            <span>{level.qty.toFixed(2)}</span>
            <strong>{money(level.price)}</strong>
          </div>
        {/each}
      </div>
      <div class="mid">
        {#if snapshot?.book.bids[0] && snapshot?.book.asks[0]}
          {money((snapshot.book.bids[0].price + snapshot.book.asks[0].price) / 2)}
        {:else} waiting {/if}
      </div>
      <div class="book-header">
        <span><button class="term-link book-link" type="button" onclick={() => openWiki('bid')}>Bid</button> ($)</span>
        <span>Qty</span>
      </div>
      <div class="levels bids">
        {#each snapshot?.book.bids ?? [] as level}
          <div>
            <strong>{money(level.price)}</strong>
            <span>{level.qty.toFixed(2)}</span>
          </div>
        {/each}
      </div>
    </article>

    <article>
      <h2>
        <button class="term-link heading" type="button" onclick={() => openWiki('spread')}>Spread</button> /
        <button class="term-link heading" type="button" onclick={() => openWiki('mid-price')}>Mid</button>
      </h2>
      <svg viewBox="0 0 520 150" preserveAspectRatio="none"><path d={line(midSeries)} /></svg>
    </article>

    <article>
      <h2><button class="term-link heading" type="button" onclick={() => openWiki('pnl')}>PnL</button></h2>
      <svg viewBox="0 0 520 150" preserveAspectRatio="none"><path d={line(pnlSeries)} /></svg>
    </article>

    <article>
      <h2><button class="term-link heading" type="button" onclick={() => openWiki('benchmark')}>Benchmarks</button></h2>
      <table>
        <thead>
          <tr>
            <th><button class="term-link table-link" type="button" onclick={() => openWiki('strategy')}>Strategy</button></th>
            <th><button class="term-link table-link" type="button" onclick={() => openWiki('pnl')}>PnL</button></th>
            <th><button class="term-link table-link" type="button" onclick={() => openWiki('sharpe-ratio')}>Sharpe</button></th>
            <th><button class="term-link table-link" type="button" onclick={() => openWiki('fill-ratio')}>Fill</button></th>
            <th><button class="term-link table-link" type="button" onclick={() => openWiki('inventory-risk')}>Risk</button></th>
          </tr>
        </thead>
        <tbody>
          {#each snapshot?.metrics.strategies ?? [] as strategy}
            <tr>
              <td>{strategy.name}</td>
              <td>{strategy.net_pnl.toFixed(4)}</td>
              <td>{strategy.sharpe.toFixed(2)}</td>
              <td>{(strategy.fill_ratio * 100).toFixed(1)}%</td>
              <td>{strategy.inventory_risk.toFixed(2)}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </article>

    <article class="tape">
      <h2><button class="term-link heading" type="button" onclick={() => openWiki('deterministic-replay')}>Replay Controls</button></h2>
      <div class="controls">
        <button>Restart</button><button>Pause</button><button>1x</button><button>10x</button>
      </div>
      <dl>
        <dt><button class="term-link metric-link" type="button" onclick={() => openWiki('replay-throughput')}>Replay throughput</button></dt><dd>{snapshot?.metrics.events_per_sec.toLocaleString() ?? '0'} events/sec</dd>
        <dt><button class="term-link metric-link" type="button" onclick={() => openWiki('decision-latency')}>Decision latency</button></dt><dd>{snapshot?.metrics.decision_latency_ns ?? 0} ns</dd>
        <dt><button class="term-link metric-link" type="button" onclick={() => openWiki('order-latency')}>Order latency</button></dt><dd>{snapshot?.metrics.order_latency_ns ?? 0} ns</dd>
      </dl>
    </article>

    <article>
      <h2><button class="term-link heading" type="button" onclick={() => openWiki('strategy-timeline')}>Strategy Timeline</button></h2>
      <div class="timeline">
        {#each snapshot?.metrics.strategies ?? [] as strategy}
          <div style={`width:${Math.max(8, Math.min(100, strategy.fill_ratio * 100))}%`}>{strategy.name}</div>
        {/each}
      </div>
    </article>
  </section>
</main>

<WikiPanel open={wikiOpen} selected={selectedTerm} onClose={() => { wikiOpen = false; }} onSelect={(term) => { selectedTerm = term; }} />

<style>
  :global(body) { margin: 0; font-family: Inter, ui-sans-serif, system-ui, sans-serif; background: #101418; color: #e8eef2; }
  main { max-width: 1440px; margin: 0 auto; padding: 28px; }
  header { display: flex; align-items: end; justify-content: space-between; gap: 24px; margin-bottom: 24px; }
  h1, h2, p { margin: 0; letter-spacing: 0; }
  h1 { font-size: 32px; }
  h2 { font-size: 15px; color: #aebbc4; margin-bottom: 14px; }
  p { color: #8fa0ab; margin-top: 6px; }
  .header-actions { display: flex; align-items: center; gap: 10px; }
  .header-actions a,
  header span { border: 1px solid #3b4650; border-radius: 999px; padding: 6px 12px; color: #bec9d1; }
  .header-actions a { text-decoration: none; }
  header span.live { color: #72e0a2; border-color: #2b7a4d; }
  .term-link {
    appearance: none;
    border: 0;
    background: transparent;
    color: #9bdcff;
    padding: 0;
    border-radius: 0;
    font: inherit;
    text-decoration: underline;
    text-underline-offset: 3px;
    cursor: pointer;
  }
  .term-link:hover,
  .term-link:focus-visible {
    color: #d8f3ff;
    outline: none;
  }
  .term-link.heading {
    color: inherit;
    font-weight: inherit;
  }
  .term-link.table-link,
  .term-link.metric-link,
  .term-link.book-link {
    color: inherit;
  }
  .grid { display: grid; grid-template-columns: 330px 1fr 1fr; gap: 16px; }
  article { background: #161d23; border: 1px solid #29343d; border-radius: 8px; padding: 18px; min-height: 210px; }
  .ladder { grid-row: span 2; }
  .book-header { display: grid; grid-template-columns: 1fr 1fr; padding: 0 8px 6px; color: #8fa0ab; font-size: 12px; font-weight: 700; text-transform: uppercase; }
  .book-header span:last-child { text-align: right; }
  .levels { display: grid; gap: 4px; }
  .levels div { display: grid; grid-template-columns: 1fr 1fr; padding: 6px 8px; border-radius: 4px; background: #1d252b; }
  .asks strong { color: #ff7b72; text-align: right; }
  .bids strong { color: #72e0a2; }
  .bids span { text-align: right; }
  .mid { margin: 12px 0; padding: 10px; text-align: center; background: #202a31; border-radius: 4px; font-weight: 700; }
  svg { width: 100%; height: 150px; background: #10161b; border-radius: 4px; }
  path { fill: none; stroke: #5cc8ff; stroke-width: 2.5; }
  table { width: 100%; border-collapse: collapse; font-size: 14px; }
  th, td { text-align: left; padding: 10px 8px; border-bottom: 1px solid #29343d; }
  th { color: #8fa0ab; font-weight: 600; }
  .controls { display: flex; gap: 8px; flex-wrap: wrap; }
  button { background: #24313a; color: #e8eef2; border: 1px solid #40505c; border-radius: 6px; padding: 8px 12px; }
  dl { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 18px; }
  dt { color: #8fa0ab; } dd { margin: 0; text-align: right; }
  .timeline { display: grid; gap: 10px; }
  .timeline div { min-width: 8%; background: #5cc8ff; color: #071116; border-radius: 4px; padding: 8px; white-space: nowrap; }
  @media (max-width: 980px) {
    main { padding: 16px; }
    header { align-items: start; flex-direction: column; }
    .header-actions { width: 100%; justify-content: space-between; }
    .grid { grid-template-columns: 1fr; }
  }
</style>
