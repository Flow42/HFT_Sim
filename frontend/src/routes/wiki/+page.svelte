<script lang="ts">
  import WikiText from '$lib/WikiText.svelte';
  import { wikiGroups } from '$lib/wiki';
</script>

<svelte:head><title>Trading Terms Wiki - HFT Sim</title></svelte:head>

<main>
  <header>
    <div>
      <a href="/">Cockpit</a>
      <h1>Trading Terms Wiki</h1>
      <p>Definitions for the market microstructure, simulation, and benchmark terms used in the dashboard.</p>
    </div>
  </header>

  <section class="layout">
    <nav aria-label="Wiki terms">
      {#each wikiGroups as group}
        <section>
          <h2>{group.title}</h2>
          {#each group.terms as term}
            <a href={`#${term.id}`}>{term.term}</a>
          {/each}
        </section>
      {/each}
    </nav>

    <div class="terms">
      {#each wikiGroups as group}
        <section class="term-group" aria-labelledby={group.id}>
          <div class="group-heading">
            <h2 id={group.id}>{group.title}</h2>
            <p>{group.description}</p>
          </div>

          {#each group.terms as term}
            <article id={term.id}>
              <h3>{term.term}</h3>
              <strong><WikiText text={term.summary} current={term.id} /></strong>
              <p><WikiText text={term.explanation} current={term.id} /></p>
            </article>
          {/each}
        </section>
      {/each}
    </div>
  </section>
</main>

<style>
  :global(body) {
    margin: 0;
    font-family: Inter, ui-sans-serif, system-ui, sans-serif;
    background: #101418;
    color: #e8eef2;
  }

  main {
    max-width: 1180px;
    margin: 0 auto;
    padding: 28px;
  }

  header {
    margin-bottom: 22px;
  }

  header a {
    display: inline-block;
    margin-bottom: 14px;
    border: 1px solid #40505c;
    border-radius: 6px;
    padding: 8px 12px;
    background: #202a31;
    color: #e8eef2;
    text-decoration: none;
  }

  h1,
  h2,
  p {
    margin: 0;
    letter-spacing: 0;
  }

  h1 {
    font-size: 34px;
  }

  header p {
    margin-top: 8px;
    color: #8fa0ab;
  }

  .layout {
    display: grid;
    grid-template-columns: 260px 1fr;
    gap: 22px;
    align-items: start;
  }

  nav {
    position: sticky;
    top: 20px;
    display: grid;
    gap: 18px;
    padding: 12px;
    background: #161d23;
    border: 1px solid #29343d;
    border-radius: 8px;
  }

  nav section {
    display: grid;
    gap: 6px;
  }

  nav h2 {
    margin: 0;
    padding: 0 8px 3px;
    color: #8fa0ab;
    font-size: 12px;
    text-transform: uppercase;
  }

  nav a {
    color: #cfe7f8;
    text-decoration: none;
    padding: 8px;
    border-radius: 4px;
  }

  nav a:hover {
    background: #202a31;
  }

  .terms {
    display: grid;
    gap: 24px;
  }

  .term-group {
    display: grid;
    gap: 14px;
  }

  .group-heading {
    padding: 4px 2px 0;
  }

  .group-heading h2 {
    font-size: 24px;
  }

  .group-heading p {
    margin-top: 6px;
    color: #8fa0ab;
  }

  article {
    scroll-margin-top: 18px;
    background: #161d23;
    border: 1px solid #29343d;
    border-radius: 8px;
    padding: 20px;
  }

  article:target {
    border-color: #5cc8ff;
    box-shadow: 0 0 0 1px #5cc8ff inset;
  }

  h3 {
    margin: 0;
    font-size: 22px;
  }

  strong {
    display: block;
    margin-top: 10px;
    color: #bfe6ff;
    line-height: 1.4;
  }

  article p {
    margin-top: 10px;
    color: #c5d0d7;
    line-height: 1.55;
  }

  @media (max-width: 820px) {
    main {
      padding: 16px;
    }

    .layout {
      grid-template-columns: 1fr;
    }

    nav {
      position: static;
    }
  }
</style>
