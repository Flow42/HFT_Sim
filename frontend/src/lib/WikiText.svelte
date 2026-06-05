<script lang="ts">
  import { wikiLinkTargets, type WikiTermId } from './wiki';

  type Segment = {
    text: string;
    term?: WikiTermId;
  };

  type Props = {
    text: string;
    current?: WikiTermId;
    onSelect?: (term: WikiTermId) => void;
  };

  let { text, current, onSelect }: Props = $props();

  function isWord(char: string | undefined) {
    return !!char && /[A-Za-z0-9]/.test(char);
  }

  function segmentText(value: string, active?: WikiTermId): Segment[] {
    const segments: Segment[] = [];
    let cursor = 0;

    while (cursor < value.length) {
      const rest = value.slice(cursor);
      const match = wikiLinkTargets.find((target) => {
        if (target.id === active) return false;
        if (!rest.toLowerCase().startsWith(target.label.toLowerCase())) return false;
        const before = value[cursor - 1];
        const after = value[cursor + target.label.length];
        return !isWord(before) && !isWord(after);
      });

      if (!match) {
        const previous = segments.at(-1);
        if (previous && !previous.term) {
          previous.text += value[cursor];
        } else {
          segments.push({ text: value[cursor] });
        }
        cursor += 1;
        continue;
      }

      segments.push({ text: value.slice(cursor, cursor + match.label.length), term: match.id });
      cursor += match.label.length;
    }

    return segments;
  }

  let segments = $derived(segmentText(text, current));

  function select(event: MouseEvent, term: WikiTermId) {
    if (!onSelect) return;
    event.preventDefault();
    onSelect(term);
  }
</script>

{#each segments as segment}
  {#if segment.term}
    <a href={`/wiki#${segment.term}`} onclick={(event) => select(event, segment.term!)}>
      {segment.text}
    </a>
  {:else}
    {segment.text}
  {/if}
{/each}

<style>
  a {
    color: #9bdcff;
    text-decoration: underline;
    text-underline-offset: 3px;
  }

  a:hover {
    color: #d8f3ff;
  }
</style>
