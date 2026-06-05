<script lang="ts">
  import WikiText from './WikiText.svelte';
  import { wikiGroups, wikiTerm, type WikiTermId } from './wiki';

  type Props = {
    open: boolean;
    selected: WikiTermId;
    onClose: () => void;
    onSelect: (term: WikiTermId) => void;
  };

  let { open, selected, onClose, onSelect }: Props = $props();
  let active = $derived(wikiTerm(selected));
</script>

{#if open}
  <button class="scrim" type="button" aria-label="Close wiki" onclick={onClose}></button>

  <aside aria-label="Trading terms wiki">
    <div class="panel-header">
      <div>
        <p>Wiki</p>
        <h2>{active.term}</h2>
      </div>
      <div class="panel-actions">
        <a href={`/wiki#${active.id}`}>Fullscreen</a>
        <button type="button" aria-label="Close wiki" onclick={onClose}>x</button>
      </div>
    </div>

    <div class="selected">
      <strong><WikiText text={active.summary} current={active.id} onSelect={onSelect} /></strong>
      <p><WikiText text={active.explanation} current={active.id} onSelect={onSelect} /></p>
    </div>

    <nav aria-label="All wiki terms">
      {#each wikiGroups as group}
        <section>
          <h3>{group.title}</h3>
          {#each group.terms as term}
            <button class:active={term.id === active.id} type="button" onclick={() => onSelect(term.id)}>
              <span>{term.term}</span>
              <small>{term.summary}</small>
            </button>
          {/each}
        </section>
      {/each}
    </nav>
  </aside>
{/if}

<style>
  .scrim {
    position: fixed;
    inset: 0;
    z-index: 20;
    border: 0;
    background: rgb(0 0 0 / 0.35);
  }

  aside {
    position: fixed;
    top: 0;
    right: 0;
    bottom: 0;
    z-index: 21;
    width: min(440px, 100vw);
    background: #121a20;
    border-left: 1px solid #33424d;
    box-shadow: -20px 0 42px rgb(0 0 0 / 0.35);
    display: grid;
    grid-template-rows: auto auto 1fr;
  }

  .panel-header {
    display: flex;
    align-items: start;
    justify-content: space-between;
    gap: 16px;
    padding: 22px;
    border-bottom: 1px solid #29343d;
  }

  .panel-header p,
  .panel-header h2,
  .selected p {
    margin: 0;
  }

  .panel-header p {
    color: #8fa0ab;
    font-size: 13px;
  }

  .panel-header h2 {
    margin-top: 4px;
    color: #e8eef2;
    font-size: 22px;
  }

  .panel-actions {
    display: flex;
    gap: 8px;
    align-items: center;
  }

  .panel-actions a,
  .panel-actions button {
    border: 1px solid #40505c;
    background: #202a31;
    color: #e8eef2;
    border-radius: 6px;
    padding: 7px 10px;
    font: inherit;
    font-size: 13px;
    text-decoration: none;
    cursor: pointer;
  }

  .selected {
    padding: 18px 22px;
    border-bottom: 1px solid #29343d;
    background: #161f26;
  }

  .selected strong {
    display: block;
    color: #bfe6ff;
    line-height: 1.35;
  }

  .selected p {
    margin-top: 10px;
    color: #c5d0d7;
    line-height: 1.5;
  }

  nav {
    overflow: auto;
    padding: 12px;
    display: grid;
    gap: 16px;
  }

  nav section {
    display: grid;
    gap: 8px;
  }

  nav h3 {
    margin: 0;
    padding: 0 4px;
    color: #8fa0ab;
    font-size: 12px;
    letter-spacing: 0;
    text-transform: uppercase;
  }

  nav button {
    text-align: left;
    background: #161d23;
    border: 1px solid #29343d;
    border-radius: 6px;
    padding: 12px;
    color: #e8eef2;
    cursor: pointer;
  }

  nav button.active,
  nav button:hover {
    border-color: #5cc8ff;
    background: #1d2830;
  }

  nav span,
  nav small {
    display: block;
  }

  nav span {
    font-weight: 700;
  }

  nav small {
    margin-top: 4px;
    color: #8fa0ab;
    line-height: 1.35;
  }

  @media (max-width: 520px) {
    aside {
      width: 100vw;
    }
  }
</style>
