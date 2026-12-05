<script lang="ts">
  import { onMount } from 'svelte';
  import { usersApi } from '../lib/api/devices';
  import { errorText, roleLabel } from '../lib/format';
  import { session } from '../lib/state/session.svelte';
  import { toast } from '../lib/state/toast.svelte';
  import { loadUsers, system } from '../lib/state/system.svelte';
  import type { Role, User } from '../lib/types';
  import Modal from '../lib/components/Modal.svelte';
  import PasswordInput from '../lib/components/PasswordInput.svelte';

  type Editor = { mode: 'create' } | { mode: 'edit'; user: User } | null;

  let editor = $state<Editor>(null);
  let resetTarget = $state<User | null>(null);
  let deleteTarget = $state<User | null>(null);
  let userName = $state('');
  let displayName = $state('');
  let role = $state<Role>('user');
  let password = $state('');
  let newPassword = $state('');
  let formError = $state('');
  let resetError = $state('');
  let busy = $state(false);

  const editingUser = $derived(editor?.mode === 'edit' ? editor.user : null);
  const currentName = $derived(session.user?.user_name ?? '');

  onMount(() => {
    if (session.isAdmin) {
      void loadUsers().catch((error) => toast(errorText(error), 'error'));
    }
  });

  function openCreate(): void {
    editor = { mode: 'create' };
    userName = '';
    displayName = '';
    role = 'user';
    password = '';
    formError = '';
  }

  function openEdit(user: User): void {
    editor = { mode: 'edit', user };
    userName = user.user_name;
    displayName = user.display_name;
    role = user.role;
    password = '';
    formError = '';
  }

  function closeEditor(): void {
    if (!busy) editor = null;
  }

  function openReset(user: User): void {
    resetTarget = user;
    newPassword = '';
    resetError = '';
  }

  function closeReset(): void {
    if (!busy) resetTarget = null;
  }

  function userStatus(user: User): string {
    const status: string[] = [];
    if (user.must_change_password) status.push('需改密');
    if (user.locked_until) status.push(`锁定至 ${user.locked_until}`);
    return status.length ? status.join(' / ') : '正常';
  }

  function validPassword(value: string): string | null {
    if (value.length < 8 || value.length > 128) return '密码长度必须为 8–128 个字符';
    return null;
  }

  async function refreshAfterChange(success: string): Promise<void> {
    toast(success);
    try {
      await loadUsers();
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function submitUser(event: SubmitEvent): Promise<void> {
    event.preventDefault();
    if (busy || !editor) return;
    formError = '';
    const editing = editor.mode === 'edit' ? editor.user : null;
    if (!editing) {
      const passwordError = validPassword(password);
      if (passwordError) {
        formError = passwordError;
        return;
      }
    }
    busy = true;
    try {
      if (editing) {
        await usersApi.update({
          user_name: editing.user_name,
          display_name: displayName.trim(),
          role,
        });
      } else {
        await usersApi.create({
          user_name: userName.trim(),
          display_name: displayName.trim(),
          role,
          password,
        });
      }
      editor = null;
      await refreshAfterChange(editing ? '账号已更新' : '账号已创建');
    } catch (error) {
      formError = errorText(error);
    } finally {
      busy = false;
    }
  }

  async function submitReset(event: SubmitEvent): Promise<void> {
    event.preventDefault();
    if (busy || !resetTarget) return;
    resetError = validPassword(newPassword) ?? '';
    if (resetError) return;
    const target = resetTarget;
    busy = true;
    try {
      await usersApi.changePassword({ user_name: target.user_name, new_password: newPassword });
      resetTarget = null;
      await refreshAfterChange('密码已重置');
    } catch (error) {
      resetError = errorText(error);
    } finally {
      busy = false;
    }
  }

  async function removeUser(): Promise<void> {
    const target = deleteTarget;
    if (busy || !target || target.user_name === currentName) return;
    busy = true;
    try {
      await usersApi.remove(target.user_name);
      deleteTarget = null;
      await refreshAfterChange('账号已删除');
    } catch (error) {
      toast(errorText(error), 'error');
    } finally {
      busy = false;
    }
  }
</script>

{#if session.isAdmin}
  <section class="page users-page" aria-labelledby="users-title">
    <div class="section-head">
      <div>
        <h2 id="users-title">账号</h2>
        <p>首次登录的账号必须改密；删除账号后不会再被自动重建。</p>
      </div>
      <button class="btn btn-primary" type="button" onclick={openCreate}>新增账号</button>
    </div>

    <div class="table-wrap">
      <table>
        <thead><tr>
          <th>用户名</th><th>显示名</th><th>角色</th><th>状态</th><th class="col-actions">操作</th>
        </tr></thead>
        <tbody>
          {#each system.users as user (user.user_name)}
            <tr>
              <td>{user.user_name}</td>
              <td>{user.display_name}</td>
              <td>{roleLabel(user.role)}</td>
              <td class="muted">{userStatus(user)}</td>
              <td class="col-actions">
                <button class="row-btn" type="button" onclick={() => openEdit(user)}>编辑</button>
                <button class="row-btn" type="button" onclick={() => openReset(user)}>重置密码</button>
                {#if user.user_name !== currentName}
                  <button class="row-btn danger" type="button" onclick={() => deleteTarget = user}>删除</button>
                {/if}
              </td>
            </tr>
          {/each}
        </tbody>
      </table>
      {#if !system.users.length}
        <div class="empty">{system.loadingUsers ? '加载中…' : '还没有账号。'}</div>
      {/if}
    </div>
  </section>
{/if}

<Modal
  open={editor !== null}
  title={editingUser ? '编辑账号' : '新增账号'}
  onClose={closeEditor}
  closable={!busy}
>
  <form class="modal-form" onsubmit={submitUser}>
    <label>用户名
      <input maxlength="20" required bind:value={userName} disabled={!!editingUser}>
    </label>
    <label>显示名
      <input maxlength="20" bind:value={displayName}>
    </label>
    <label>角色
      <select bind:value={role}>
        <option value="user">普通用户</option>
        <option value="admin">管理员</option>
      </select>
    </label>
    {#if !editingUser}
      <PasswordInput id="new-user-password" label="初始密码（8–128 个字符）" required
        autocomplete="new-password" bind:value={password} />
    {/if}
    {#if formError}<p class="form-error" role="alert">{formError}</p>{/if}
    <div class="modal-actions">
      <button class="btn btn-ghost" type="button" disabled={busy} onclick={closeEditor}>取消</button>
      <button class="btn btn-primary" type="submit" disabled={busy}>{busy ? '保存中…' : '保存'}</button>
    </div>
  </form>
</Modal>

<Modal open={resetTarget !== null} title="重置密码" onClose={closeReset} closable={!busy}>
  <p>为「{resetTarget?.user_name ?? ''}」设置新密码，重置后下次登录必须修改。</p>
  <form class="modal-form" onsubmit={submitReset}>
    <PasswordInput id="reset-user-password" label="新密码（8–128 个字符）" required
      autocomplete="new-password" bind:value={newPassword} />
    {#if resetError}<p class="form-error" role="alert">{resetError}</p>{/if}
    <div class="modal-actions">
      <button class="btn btn-ghost" type="button" disabled={busy} onclick={closeReset}>取消</button>
      <button class="btn btn-primary" type="submit" disabled={busy}>{busy ? '提交中…' : '重置密码'}</button>
    </div>
  </form>
</Modal>

<Modal open={deleteTarget !== null} title="删除账号" closable={!busy}
  onClose={() => { if (!busy) deleteTarget = null; }}>
  <p>确定删除账号「{deleteTarget?.user_name ?? ''}」？删除后不可恢复，也不会自动重建。</p>
  {#snippet actions()}
    <button class="btn btn-ghost" type="button" disabled={busy} onclick={() => deleteTarget = null}>取消</button>
    <button class="btn btn-danger" type="button" disabled={busy} onclick={() => void removeUser()}>
      {busy ? '删除中…' : '确认删除'}
    </button>
  {/snippet}
</Modal>

<style>
  .users-page { padding-bottom: 8px; }
</style>
