<script lang="ts">
  import { toastState, dismissToast } from '../state/toast.svelte';
</script>

{#if toastState.current}
  <div
    class="toast"
    class:is-error={toastState.current.kind === 'error'}
    role={toastState.current.kind === 'error' ? 'alert' : 'status'}
  >
    <span>{toastState.current.text}</span>
    <button type="button" aria-label="关闭提示" onclick={dismissToast}>×</button>
  </div>
{/if}

<style>
  .toast { display: flex; gap: 12px; align-items: center; max-width: min(680px, 90vw); }
  .toast button { border: 0; background: transparent; color: inherit; font-size: 18px; }
</style>
