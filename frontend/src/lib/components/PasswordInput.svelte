<script lang="ts">
  interface Props {
    id: string;
    value: string;
    label?: string;
    required?: boolean;
    autocomplete?: string;
    oninput?: (value: string) => void;
  }

  let { id, value = $bindable(), label = '密码', required = false, autocomplete = 'current-password' }: Props = $props();
  const autocompleteValue = $derived(autocomplete as 'current-password' | 'new-password');
  let visible = $state(false);
</script>

<div class="field-label">
  <label for={id}>{label}</label>
  <span class="password-field">
    <input
      {id}
      aria-label={label}
      type={visible ? 'text' : 'password'}
      {value}
      {required}
      autocomplete={autocompleteValue}
      oninput={(event) => { value = event.currentTarget.value; }}
    >
    <button
      class="password-eye"
      class:is-visible={visible}
      type="button"
      aria-label={visible ? '隐藏密码' : '显示密码'}
      onclick={() => { visible = !visible; }}
    >{visible ? '隐藏' : '显示'}</button>
  </span>
</div>
