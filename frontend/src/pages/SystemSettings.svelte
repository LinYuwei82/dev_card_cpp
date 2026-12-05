<script lang="ts">
  import { onMount } from 'svelte';
  import { errorText, formatBytes } from '../lib/format';
  import { openDataDirectory } from '../lib/desktop';
  import { session } from '../lib/state/session.svelte';
  import { toast } from '../lib/state/toast.svelte';
  import {
    DEFAULT_COMPANY_MAX_WIDTH, DEFAULT_COMPANY_NAME, companyNameWidth, createBackup, formatCompanyWidth,
    initSystemFromBootstrap, loadBackups, loadFontCoverage, resetLogo,
    restoreBackup, saveCompany, system, truncateCompanyName, uncoveredChars,
    uploadLogo,
  } from '../lib/state/system.svelte';
  import type { BackupEntry } from '../lib/types';
  import Modal from '../lib/components/Modal.svelte';

  // 可编辑草稿：既要跟随服务端值同步，又允许用户输入，因此保留 $state + $effect。
  // eslint-disable-next-line svelte/prefer-writable-derived
  let companyName = $state('');
  let backupBusy = $state(false);
  let openingDataDir = $state(false);
  let restoreTarget = $state<BackupEntry | null>(null);
  let restoreConfirm = $state('');
  let restoring = $state(false);
  let restoreError = $state('');
  let fileInput = $state<HTMLInputElement | null>(null);

  const maxWidth = $derived(system.company.company_name_max_width || DEFAULT_COMPANY_MAX_WIDTH);
  const trimmedName = $derived(companyName.trim());
  const nameWidth = $derived(companyNameWidth(trimmedName));
  const overWidth = $derived(nameWidth > maxWidth + 1e-9);
  const printedName = $derived(truncateCompanyName(trimmedName, maxWidth));
  const missingChars = $derived(trimmedName ? uncoveredChars(printedName) : []);
  const logoHint = $derived(system.logoUpdatedAt
    ? `图标更新时间：${system.logoUpdatedAt}`
    : '当前使用内置默认图标');

  $effect(() => {
    if (session.bootstrap) initSystemFromBootstrap(session.bootstrap);
  });

  $effect(() => {
    companyName = system.company.company_name;
  });

  onMount(() => {
    void loadBackups().catch((error) => toast(errorText(error), 'error'));
    // 字体清单失败时保持“未知”，不把全部字符误报为缺字。
    void loadFontCoverage().catch(() => undefined);
  });

  async function save(): Promise<void> {
    if (system.savingCompany) return;
    try {
      const company = await saveCompany(companyName);
      companyName = company.company_name;
      toast(company.company_name_width > company.company_name_max_width
        ? `已保存；卡面只打印前 ${company.company_name_max_width} 字宽，实际内容见预览`
        : '公司名已保存');
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function handleLogoFile(file: File): Promise<void> {
    if (system.logoUploading) {
      toast('正在上传图标，请稍候', 'error');
      return;
    }
    try {
      const result = await uploadLogo(file);
      toast(result.message || '图标已更新');
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function restoreDefaultLogo(): Promise<void> {
    try {
      await resetLogo();
      toast('已恢复默认图标');
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function backupNow(): Promise<void> {
    if (backupBusy) return;
    backupBusy = true;
    try {
      const entry = await createBackup();
      toast(`备份完成：${entry.name}`);
      await loadBackups();
    } catch (error) {
      toast(errorText(error), 'error');
    } finally {
      backupBusy = false;
    }
  }

  async function openData(): Promise<void> {
    if (openingDataDir) return;
    openingDataDir = true;
    const path = session.bootstrap?.data_dir ?? '';
    try {
      await openDataDirectory(path);
      toast(path ? `数据目录：${path}` : '已请求打开数据目录');
    } catch (error) {
      toast(errorText(error), 'error');
    } finally {
      openingDataDir = false;
    }
  }

  function openRestore(entry: BackupEntry): void {
    restoreTarget = entry;
    restoreConfirm = '';
    restoreError = '';
  }

  function closeRestore(): void {
    if (!restoring) restoreTarget = null;
  }

  async function submitRestore(): Promise<void> {
    const target = restoreTarget;
    if (!target || restoring || restoreConfirm !== 'RESTORE') return;
    restoring = true;
    restoreError = '';
    try {
      await restoreBackup(target.name);
      window.alert('恢复完成，页面将重新加载。恢复后需要重新登录。');
      window.location.reload();
    } catch (error) {
      restoreError = errorText(error);
    } finally {
      restoring = false;
    }
  }
</script>

<section class="page settings-page" aria-label="打印设置与数据维护">
  <div class="section-head">
    <div>
      <h2>打印设置</h2>
      <p>卡片头部的公司名与图标；只影响之后打印或导出的卡片。公司名留空保存即恢复默认。</p>
    </div>
    <button class="btn btn-primary" type="button" disabled={system.savingCompany}
      onclick={() => void save()}>
      {system.savingCompany ? '保存中…' : '保存公司名'}
    </button>
  </div>

  <div class="settings-box">
    <label>公司名称
      <input type="text" autocomplete="off" maxlength="16"
        placeholder={DEFAULT_COMPANY_NAME} bind:value={companyName}>
    </label>
    <p class="hint">
      {#if trimmedName}
        将打印为：「{printedName}」
      {:else}
        将打印为：默认公司名「{DEFAULT_COMPANY_NAME}」
      {/if}
    </p>
    <p class="hint" class:is-over={overWidth}>
      已用 {formatCompanyWidth(nameWidth)} / {formatCompanyWidth(maxWidth)}（汉字算 1，字母数字算 0.5），最多录入 16 个字符
    </p>
    {#if overWidth}
      <p class="hint is-over">超出 {formatCompanyWidth(maxWidth)} 字宽的部分不会打印，请看上方预览</p>
    {/if}
    {#if missingChars.length}
      <p class="hint is-over" role="alert">
        这些字不在打印字体范围内：{missingChars.join('、')}。它们会由系统字体渲染，请确认打印预览；若超出公司名框，导出会被阻止。可换字或扩展字体子集。
      </p>
    {/if}

    <div class="logo-row">
      <img id="company-logo-preview" src={system.logoUrl} alt="当前图标">
      <div class="logo-actions">
        <button class="btn btn-ghost" type="button" disabled={system.logoUploading}
          onclick={() => fileInput?.click()}>
          {system.logoUploading ? '处理中…' : '更换图标'}
        </button>
        <button class="btn btn-ghost" type="button" disabled={system.logoUploading}
          onclick={() => void restoreDefaultLogo()}>恢复默认图标</button>
        <span class="hint">PNG / JPEG，≤ 2 MB，接近方形；建议 ≥ 104×104 像素（8.8mm @ 300dpi）</span>
        <span class="hint">{logoHint}</span>
      </div>
    </div>
    <input bind:this={fileInput} type="file" accept="image/png,image/jpeg" hidden
      onchange={(event) => {
        const file = event.currentTarget.files?.[0];
        event.currentTarget.value = '';
        if (file) void handleLogoFile(file);
      }}>
  </div>

  <div class="section-head">
    <div>
      <h2>数据维护</h2>
      <p>备份使用 SQLite 一致性快照；恢复前会自动再备份一次当前库。</p>
    </div>
    <div class="toolbar">
      <button class="btn btn-primary" type="button" disabled={backupBusy}
        onclick={() => void backupNow()}>{backupBusy ? '备份中…' : '立即备份'}</button>
      <button class="btn btn-ghost" type="button" disabled={openingDataDir}
        onclick={() => void openData()}>{openingDataDir ? '打开中…' : '打开数据目录'}</button>
    </div>
  </div>

  <div class="table-wrap">
    <table>
      <thead><tr><th>备份文件</th><th>时间</th><th>大小</th><th class="col-actions">操作</th></tr></thead>
      <tbody>
        {#each system.backups as backup (backup.name)}
          <tr>
            <td>{backup.name}</td>
            <td class="muted">{backup.created_at}</td>
            <td class="muted">{formatBytes(backup.bytes)}</td>
            <td class="col-actions">
              <button class="row-btn danger" type="button" onclick={() => openRestore(backup)}>恢复</button>
            </td>
          </tr>
        {/each}
      </tbody>
    </table>
    {#if !system.backups.length}
      <div class="empty">{system.loadingBackups ? '加载中…' : '还没有备份。'}</div>
    {/if}
  </div>
</section>

<Modal open={restoreTarget !== null} title="恢复备份" closable={!restoring} onClose={closeRestore}>
  <p>确定用「{restoreTarget?.name ?? ''}」覆盖当前数据库？恢复前会自动备份当前库。</p>
  <div class="modal-form">
    <label>请输入 <strong>RESTORE</strong> 以确认恢复
      <input autocomplete="off" spellcheck="false" bind:value={restoreConfirm}
        onkeydown={(event) => {
          if (event.key === 'Enter') void submitRestore();
        }}>
    </label>
    {#if restoreError}<p class="form-error" role="alert">{restoreError}</p>{/if}
  </div>
  {#snippet actions()}
    <button class="btn btn-ghost" type="button" disabled={restoring} onclick={closeRestore}>取消</button>
    <button class="btn btn-danger" type="button" disabled={restoring || restoreConfirm !== 'RESTORE'}
      onclick={() => void submitRestore()}>{restoring ? '恢复中…' : '确认恢复'}</button>
  {/snippet}
</Modal>

<style>
  .settings-page { padding-top: 0; }
  .settings-box .hint[role='alert'] { color: var(--danger); }
</style>
