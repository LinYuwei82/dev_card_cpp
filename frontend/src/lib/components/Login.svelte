<script lang="ts">
  import { login } from '../state/session.svelte';
  import { errorText } from '../format';
  import PasswordInput from './PasswordInput.svelte';

  let username = $state('');
  let password = $state('');
  let error = $state('');
  let busy = $state(false);

  async function submit(event: SubmitEvent): Promise<void> {
    event.preventDefault();
    error = '';
    busy = true;
    try {
      await login(username.trim(), password);
      password = '';
    } catch (reason) {
      error = errorText(reason);
    } finally {
      busy = false;
    }
  }
</script>

<div class="login">
  <form class="login-card" onsubmit={submit}>
    <div class="login-brand">
      <span class="brand-mark">DC</span>
      <div><h2>DevCard 2</h2><p>设备管理卡 · 请登录</p></div>
    </div>
    <label for="login-user">用户名
      <input id="login-user" autocomplete="username" required bind:value={username}>
    </label>
    <PasswordInput id="login-password" bind:value={password} autocomplete="current-password" />
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
    <button class="btn btn-primary login-submit" type="submit" disabled={busy}>
      {busy ? '登录中…' : '登录'}
    </button>
  </form>
</div>
