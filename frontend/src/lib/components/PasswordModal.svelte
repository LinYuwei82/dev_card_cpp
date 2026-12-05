<script lang="ts">
  import { usersApi } from '../api/devices';
  import { errorText } from '../format';
  import { passwordChanged, session, closePassword } from '../state/session.svelte';
  import { toast } from '../state/toast.svelte';
  import Modal from './Modal.svelte';
  import PasswordInput from './PasswordInput.svelte';

  let oldPassword = $state('');
  let newPassword = $state('');
  let confirmation = $state('');
  let error = $state('');
  let busy = $state(false);

  $effect(() => {
    if (session.passwordVisible) {
      oldPassword = '';
      newPassword = '';
      confirmation = '';
      error = '';
    }
  });

  async function submit(event: SubmitEvent): Promise<void> {
    event.preventDefault();
    error = '';
    if (newPassword !== confirmation) {
      error = '两次输入的新密码不一致';
      return;
    }
    busy = true;
    try {
      await usersApi.changePassword(session.forcedPassword
        ? { new_password: newPassword }
        : { old_password: oldPassword, new_password: newPassword });
      await passwordChanged();
      toast('密码已更新');
    } catch (reason) {
      error = errorText(reason);
    } finally {
      busy = false;
    }
  }
</script>

<Modal
  open={session.passwordVisible}
  title={session.forcedPassword ? '首次登录必须修改密码' : '修改密码'}
  closable={!session.forcedPassword}
  onClose={closePassword}
>
  <p class="hint">
    {session.forcedPassword
      ? '当前账号仍使用初始或重置密码，直接设置新密码即可进入业务页。'
      : '修改当前账号的密码，需要先输入原密码。'}
  </p>
  <form class="modal-form" onsubmit={submit}>
    {#if !session.forcedPassword}
      <PasswordInput id="old-password" label="原密码" bind:value={oldPassword} required />
    {/if}
    <PasswordInput id="new-password" label="新密码" bind:value={newPassword} required autocomplete="new-password" />
    <PasswordInput id="new-password-2" label="确认新密码" bind:value={confirmation} required autocomplete="new-password" />
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
    <div class="modal-actions">
      {#if !session.forcedPassword}
        <button class="btn btn-ghost" type="button" onclick={closePassword}>取消</button>
      {/if}
      <button class="btn btn-primary" type="submit" disabled={busy}>{busy ? '保存中…' : '更新密码'}</button>
    </div>
  </form>
</Modal>
