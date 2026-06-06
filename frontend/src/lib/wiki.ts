export type WikiTermId =
  | 'benchmark'
  | 'deterministic-replay'
  | 'execution-simulation'
  | 'strategy-telemetry'
  | 'order-book'
  | 'bid'
  | 'ask'
  | 'bid-quote'
  | 'ask-quote'
  | 'fill'
  | 'budget'
  | 'equity'
  | 'spread'
  | 'mid-price'
  | 'pnl'
  | 'inventory'
  | 'liquidity'
  | 'strategy'
  | 'trader'
  | 'order-flow-imbalance'
  | 'volatility'
  | 'trade-intensity'
  | 'sharpe-ratio'
  | 'fill-ratio'
  | 'inventory-risk'
  | 'replay-throughput'
  | 'decision-latency'
  | 'order-latency'
  | 'strategy-timeline';

export type WikiGroupId = 'trading-finance' | 'simulator-analysis';

export type WikiTerm = {
  id: WikiTermId;
  term: string;
  group: WikiGroupId;
  aliases?: string[];
  summary: string;
  explanation: string;
};

export type WikiGroup = {
  id: WikiGroupId;
  title: string;
  description: string;
  terms: WikiTerm[];
};

const rawWikiTerms: WikiTerm[] = [
  {
    id: 'deterministic-replay',
    term: 'Deterministic replay',
    group: 'simulator-analysis',
    aliases: ['deterministic replay engine', 'replay engine'],
    summary: 'Replaying the same market events in the same order to get the same result every run.',
    explanation:
      'A deterministic replay engine sorts and processes historical events with stable rules. This makes strategy behavior reproducible, which is essential when debugging order book state, fills, PnL, or latency changes.'
  },
  {
    id: 'execution-simulation',
    term: 'Execution simulation',
    group: 'simulator-analysis',
    aliases: ['simulator'],
    summary: 'A model of how strategy orders become fills inside the simulated market.',
    explanation:
      'The simulator applies assumptions such as latency, fees, slippage, max fill size, and partial fills. It is not broker integration; it is a research model for testing how a strategy might have traded against replayed liquidity.'
  },
  {
    id: 'strategy-telemetry',
    term: 'Strategy telemetry',
    group: 'simulator-analysis',
    aliases: ['telemetry'],
    summary: 'Runtime measurements and state emitted by a strategy and simulator.',
    explanation:
      'Telemetry includes orders, fills, inventory, PnL, signals, and latency metrics. The dashboard uses it to show what each strategy decided and how those decisions affected performance.'
  },
  {
    id: 'benchmark',
    term: 'Benchmark',
    group: 'simulator-analysis',
    aliases: ['benchmarks'],
    summary: 'A repeatable evaluation of strategy quality and simulator performance.',
    explanation:
      'Benchmarks compare strategies with metrics such as net PnL, Sharpe ratio, drawdown, fill ratio, inventory risk, decision latency, order processing latency, and replay throughput.'
  },
  {
    id: 'order-book',
    term: 'Order book',
    group: 'trading-finance',
    aliases: ['L2 order book', 'book', 'top of book'],
    summary: 'The current visible buy and sell liquidity at different prices.',
    explanation:
      'An L2 order book groups resting buy orders as bids and resting sell orders as asks by price level. The best bid and best ask define the top of book and are used to compute spread and mid price.'
  },
  {
    id: 'bid',
    term: 'Bid',
    group: 'trading-finance',
    aliases: ['bids', 'best bid'],
    summary: 'A buy price and quantity resting in the order book.',
    explanation:
      'Bids represent demand. The best bid is the highest price buyers are currently willing to pay. Market sell orders typically execute against bids.'
  },
  {
    id: 'ask',
    term: 'Ask',
    group: 'trading-finance',
    aliases: ['asks', 'best ask'],
    summary: 'A sell price and quantity resting in the order book.',
    explanation:
      'Asks represent supply. The best ask is the lowest price sellers are currently willing to accept. Market buy orders typically execute against asks.'
  },
  {
    id: 'bid-quote',
    term: 'Bid quote',
    group: 'trading-finance',
    aliases: ['market maker bid quote'],
    summary: 'A market maker order to buy, usually posted below the mid price.',
    explanation:
      'A bid quote is the buy side of a market maker quote pair. If sellers trade into it, the strategy receives a fill, increases inventory, and pays cash plus fees. Bid quotes are usually placed near the best bid or below the mid price.'
  },
  {
    id: 'ask-quote',
    term: 'Ask quote',
    group: 'trading-finance',
    aliases: ['market maker ask quote'],
    summary: 'A market maker order to sell, usually posted above the mid price.',
    explanation:
      'An ask quote is the sell side of a market maker quote pair. If buyers trade into it, the strategy receives a fill, reduces inventory or goes short, and receives cash minus fees. Ask quotes are usually placed near the best ask or above the mid price.'
  },
  {
    id: 'fill',
    term: 'Fill',
    group: 'trading-finance',
    aliases: ['fills', 'execution fill', 'passive fill'],
    summary: 'An executed order quantity at a specific price.',
    explanation:
      'A fill is the part of an order that actually trades. In this simulator, fills update inventory, cash, fees, and PnL. A passive market making fill happens when later market activity crosses a resting bid quote or ask quote.'
  },
  {
    id: 'budget',
    term: 'Budget',
    group: 'trading-finance',
    aliases: ['trader budget', 'capital'],
    summary: 'The starting cash available to a trader account in the simulation.',
    explanation:
      'Budget limits which orders a trader can submit. If an algorithm tries to buy more than the available cash or exceed configured exposure limits, the simulator rejects that order before it reaches execution simulation.'
  },
  {
    id: 'equity',
    term: 'Equity',
    group: 'trading-finance',
    aliases: ['account equity', 'ending equity'],
    summary: 'The marked value of trader cash plus open inventory.',
    explanation:
      'Equity is cash plus the mark-to-market value of inventory. Benchmarks compare ending equity with the starting budget to calculate PnL and return.'
  },
  {
    id: 'spread',
    term: 'Spread',
    group: 'trading-finance',
    summary: 'The distance between the best ask and the best bid.',
    explanation:
      'A tighter spread usually means lower immediate trading cost. Market makers often quote both sides of the book and try to capture spread while managing inventory risk.'
  },
  {
    id: 'mid-price',
    term: 'Mid price',
    group: 'trading-finance',
    aliases: ['mid', 'mark price'],
    summary: 'The midpoint between the best bid and best ask.',
    explanation:
      'Mid price is commonly used as a compact mark price for charts and mark-to-market PnL. It is not necessarily a tradable price because immediate buys hit the ask and immediate sells hit the bid.'
  },
  {
    id: 'pnl',
    term: 'PnL',
    group: 'trading-finance',
    summary: 'Profit and loss from cash, fees, and marked inventory.',
    explanation:
      'PnL combines realized cash from fills with the mark-to-market value of open inventory. In simulation, the chosen mark price affects unrealized PnL.'
  },
  {
    id: 'inventory',
    term: 'Inventory',
    group: 'trading-finance',
    aliases: ['position'],
    summary: 'The current position held by a strategy after its fills.',
    explanation:
      'Inventory is the accumulated quantity bought minus the quantity sold. A market making strategy can earn spread while accumulating inventory, so inventory and inventory risk must be watched together with PnL.'
  },
  {
    id: 'liquidity',
    term: 'Liquidity',
    group: 'trading-finance',
    aliases: ['depth', 'book depth', 'visible liquidity'],
    summary: 'Available quantity resting in the order book at or near current prices.',
    explanation:
      'Liquidity describes how much quantity is available to trade without moving price very far. In this dashboard it is visualized as visible bid and ask depth from the reconstructed order book. Higher liquidity usually means larger orders can be absorbed more easily.'
  },
  {
    id: 'order-flow-imbalance',
    term: 'Order-flow imbalance',
    group: 'trading-finance',
    aliases: ['imbalance'],
    summary: 'A measure of whether recent trading pressure is stronger on the buy or sell side.',
    explanation:
      'Order-flow imbalance compares buy pressure with sell pressure. Positive values indicate stronger buyer pressure; negative values indicate stronger seller pressure. HFT strategies often use it as a short-horizon signal for adverse selection or price pressure.'
  },
  {
    id: 'volatility',
    term: 'Volatility',
    group: 'trading-finance',
    summary: 'How strongly prices are moving over a time window.',
    explanation:
      'Volatility estimates the size of recent price changes. Higher volatility usually means wider spreads, higher inventory risk, and more uncertainty around fills and mark-to-market PnL.'
  },
  {
    id: 'trade-intensity',
    term: 'Trade intensity',
    group: 'trading-finance',
    aliases: ['activity'],
    summary: 'How active simulated trading flow is at a timestamp.',
    explanation:
      'Trade intensity is a compact activity score for the simulated exchange. Higher values mean other simulated traders are more active, which can increase fills, price movement, and short-term latency-sensitive opportunities.'
  },
  {
    id: 'strategy',
    term: 'Strategy',
    group: 'trading-finance',
    aliases: ['strategies'],
    summary: 'A deterministic decision rule that turns market state into orders or signals.',
    explanation:
      'Strategies in this project include market making and order book imbalance. They read replayed book state and emit simulated order intents without connecting to a real broker or exchange.'
  },
  {
    id: 'trader',
    term: 'Trader',
    group: 'trading-finance',
    aliases: ['trader account'],
    summary: 'The simulated owner of capital who selects algorithms and receives fills.',
    explanation:
      'A trader account provides the budget and risk limits for one or more strategies. Strategies generate orders, the simulated exchange produces fills, and benchmark results are reported as changes to the trader account equity.'
  },
  {
    id: 'sharpe-ratio',
    term: 'Sharpe ratio',
    group: 'trading-finance',
    aliases: ['Sharpe'],
    summary: 'A risk-adjusted return metric based on average return divided by return volatility.',
    explanation:
      'Higher Sharpe generally means smoother returns per unit of volatility. In small simulations it is only a rough indicator because short samples and synthetic data can distort it.'
  },
  {
    id: 'fill-ratio',
    term: 'Fill ratio',
    group: 'trading-finance',
    aliases: ['fill activity'],
    summary: 'The share of submitted orders that received fills.',
    explanation:
      'Fill ratio helps diagnose whether a strategy is trading passively without execution, crossing the spread too often, or using prices that are unlikely to trade under the simulator rules.'
  },
  {
    id: 'inventory-risk',
    term: 'Inventory risk',
    group: 'trading-finance',
    summary: 'Exposure from holding a non-zero position while prices move.',
    explanation:
      'Market making strategies often earn spread but accumulate inventory. Inventory risk captures how much position exposure the strategy carries while waiting for offsetting trades.'
  },
  {
    id: 'replay-throughput',
    term: 'Replay throughput',
    group: 'simulator-analysis',
    aliases: ['throughput'],
    summary: 'How many market events the replay loop processes per second.',
    explanation:
      'Throughput is an engineering benchmark. Higher throughput makes research faster, but correctness and deterministic results matter more than raw speed in this project.'
  },
  {
    id: 'decision-latency',
    term: 'Decision latency',
    group: 'simulator-analysis',
    summary: 'Time spent computing strategy decisions from current market state.',
    explanation:
      'Decision latency measures the strategy decision path. It helps identify slow signal calculations or avoidable allocations before they become bottlenecks in larger replays.'
  },
  {
    id: 'order-latency',
    term: 'Order latency',
    group: 'simulator-analysis',
    aliases: ['order processing latency'],
    summary: 'Time spent processing order intents and simulated execution.',
    explanation:
      'Order latency is separate from configured exchange/network latency. It measures simulator processing overhead for matching orders, fees, slippage, and fill accounting.'
  },
  {
    id: 'strategy-timeline',
    term: 'Strategy timeline',
    group: 'simulator-analysis',
    summary: 'A compact visual history of strategy activity or state over the replay.',
    explanation:
      'The timeline helps correlate strategy behavior with market movement, fills, and performance. In this minimal cockpit it summarizes relative fill activity by strategy.'
  }
];

const groupMeta: Omit<WikiGroup, 'terms'>[] = [
  {
    id: 'trading-finance',
    title: 'Trading and Finance',
    description: 'Market structure, trading, risk, and performance terms used in the cockpit.'
  },
  {
    id: 'simulator-analysis',
    title: 'Simulator and Analysis',
    description: 'Terms for replay, execution modeling, telemetry, and performance measurement.'
  }
];

function sortTerms(terms: WikiTerm[]) {
  return [...terms].sort((a, b) => a.term.localeCompare(b.term));
}

export const wikiGroups: WikiGroup[] = groupMeta.map((group) => ({
  ...group,
  terms: sortTerms(rawWikiTerms.filter((term) => term.group === group.id))
}));

export const wikiTerms: WikiTerm[] = wikiGroups.flatMap((group) => group.terms);
export const wikiById = new Map(wikiTerms.map((term) => [term.id, term]));

export const wikiLinkTargets = wikiTerms
  .flatMap((term) => [term.term, ...(term.aliases ?? [])].map((label) => ({ label, id: term.id })))
  .sort((a, b) => b.label.length - a.label.length);

export function wikiTerm(id: WikiTermId): WikiTerm {
  const term = wikiById.get(id);
  if (!term) throw new Error(`Unknown wiki term: ${id}`);
  return term;
}
