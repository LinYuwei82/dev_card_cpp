<script lang="ts">
  import { onMount } from 'svelte';
  import { installAuthHooks } from './lib/auth-actions';
  import {
    session, tryLocalSession, setView, logout,
  } from './lib/state/session.svelte';
  import { toast } from './lib/state/toast.svelte';
  import { errorText } from './lib/format';
  import { checkUpdates, isDesktop, quitDesktop, showAbout } from './lib/desktop';
  import Login from './lib/components/Login.svelte';
  import PasswordModal from './lib/components/PasswordModal.svelte';
  import Toast from './lib/components/Toast.svelte';
  import StatusBar from './lib/components/StatusBar.svelte';
  import DevicesPage from './pages/DevicesPage.svelte';
  import UsersPage from './pages/UsersPage.svelte';
  import SystemSettings from './pages/SystemSettings.svelte';
  import PrintPage from './pages/PrintPage.svelte';
  import type { ViewName } from './lib/types';

  const titles: Record<ViewName, [string, string]> = {
    devices: ['设备台账', '维护设备名称、位置、控制范围与维护电话'],
    users: ['用户与系统', '账号、打印设置、备份与恢复'],
    print: ['卡片打印', 'A4 版式预览、导出 PDF 与直接打印'],
  };
  const canEnter = $derived(!!session.user && !session.user.must_change_password);

  onMount(() => {
    installAuthHooks();
    void tryLocalSession();
    // PrintPage 挂载时注册真实布局函数；离开打印页后返回明确错误。
    window.__devcardPrint = undefined;
  });

  async function quit(): Promise<void> {
    try {
      if (await quitDesktop()) return;
      await logout();
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function about(): Promise<void> {
    try { await showAbout(); }
    catch (error) { toast(errorText(error), 'error'); }
  }

  async function update(): Promise<void> {
    try {
      const result = await checkUpdates() as {
        enabled?: boolean; available?: boolean; ok?: boolean;
        error?: string; message?: string;
      };
      if (result.enabled === false) toast(result.message || '更新通道未配置');
      else if (result.available) toast('发现新版本');
      else if (result.ok === false) toast(`检查更新失败：${result.error || '未知错误'}`, 'error');
      else toast('当前已是最新版本');
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }
</script>

{#if !session.ready}
  <div class="login"><p class="hint">正在连接服务…</p></div>
{:else if session.loginVisible || !session.user}
  <Login />
{:else if canEnter}
  <div class="app" class:is-print={session.view === 'print'}>
    <aside class="sidebar">
      <div class="brand">
        <span class="brand-mark">D2</span>
        <span class="brand-text"><strong>设备管理卡</strong><small>DevCard 2</small></span>
      </div>
      <nav class="nav" aria-label="主导航">
        <button class="nav-item" class:is-active={session.view === 'devices'} onclick={() => setView('devices')}>设备台账</button>
        <button class="nav-item" class:is-active={session.view === 'print'} onclick={() => setView('print')}>卡片打印</button>
        {#if session.isAdmin}
          <button class="nav-item" class:is-active={session.view === 'users'} onclick={() => setView('users')}>用户与系统</button>
        {/if}
      </nav>
      <div class="sidebar-foot">DevCard 2.0<br><span id="health">服务正常 · schema {session.bootstrap?.schema_version}</span></div>
    </aside>

    <main class="main">
      {#if session.view !== 'print'}
        <header class="topbar">
          <div><h1>{titles[session.view][0]}</h1><p>{titles[session.view][1]}</p></div>
          <div class="topbar-actions">
            {#if isDesktop()}
              <button class="btn btn-ghost" onclick={() => void update()}>检查更新</button>
              <button class="btn btn-ghost" onclick={() => void about()}>关于</button>
            {/if}
            <span class="pill">v{session.bootstrap?.version}</span>
            <span class="user-chip">{session.user.user_name} · {session.isAdmin ? '管理员' : '用户'}</span>
            <button class="btn btn-ghost" onclick={() => void quit()}>退出</button>
          </div>
        </header>
      {/if}

      {#if session.view === 'devices'}<DevicesPage />{/if}
      {#if session.view === 'users' && session.isAdmin}
        <UsersPage />
        <SystemSettings />
      {/if}
      {#if session.view === 'print'}<PrintPage />{/if}
    </main>
    <StatusBar />
  </div>
{/if}

<PasswordModal />
<Toast />
