<script lang="ts">
  import type { Snippet } from 'svelte';

  interface Props {
    open: boolean;
    title: string;
    onClose?: () => void;
    children: Snippet;
    actions?: Snippet;
    closable?: boolean;
    wide?: boolean;
  }

  let { open, title, onClose, children, actions, closable = true, wide = false }: Props = $props();

  function backdrop(event: MouseEvent): void {
    if (event.target === event.currentTarget && closable) onClose?.();
  }

  function keydown(event: KeyboardEvent): void {
    if (event.key === 'Escape' && closable) onClose?.();
  }
</script>

<svelte:window onkeydown={keydown} />

{#if open}
  <div class="modal" role="presentation" onclick={backdrop}>
    <div class="modal-card" class:wide role="dialog" aria-modal="true" aria-label={title}>
      <header class="modal-head">
        <h2>{title}</h2>
        {#if closable && onClose}
          <button class="icon-btn" type="button" aria-label="关闭" onclick={onClose}>×</button>
        {/if}
      </header>
      <div class="modal-body">{@render children()}</div>
      {#if actions}<footer class="modal-actions">{@render actions()}</footer>{/if}
    </div>
  </div>
{/if}

<style>
  .modal-head { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
  .modal-head h2 { margin: 0; font-size: 17px; }
  .modal-body { margin-top: 14px; color: var(--text-2); font-size: 13px; }
  .modal-card.wide { width: min(520px, calc(100% - 40px)); }
</style>
