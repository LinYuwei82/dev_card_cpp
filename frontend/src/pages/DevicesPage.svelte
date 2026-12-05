<script lang="ts">
  import { onMount } from 'svelte';
  import { devicesApi } from '../lib/api/devices';
  import { errorText } from '../lib/format';
  import {
    devices, applyFilters, cancelDelete, changePage, confirmDelete,
    loadDevices, loadOptions, openEditor, removeSelected, resetFilters,
    togglePage, toggleSelected,
  } from '../lib/state/devices.svelte';
  import { beginPrintSelection } from '../lib/state/print.svelte';
  import { session, setView } from '../lib/state/session.svelte';
  import { toast } from '../lib/state/toast.svelte';
  import { pickExcel, saveBlob } from '../lib/desktop';
  import Modal from '../lib/components/Modal.svelte';
  import DeviceForm from './DeviceForm.svelte';

  let busy = $state(false);
  let fileInput = $state<HTMLInputElement | null>(null);
  const allChecked = $derived(devices.items.length > 0 &&
    devices.items.every((item) => devices.selectedIds.includes(item.id)));
  const someChecked = $derived(devices.items.some((item) => devices.selectedIds.includes(item.id)));

  onMount(() => {
    void loadOptions().catch((error) => toast(errorText(error), 'error'));
    void loadDevices().catch((error) => toast(errorText(error), 'error'));
  });

  async function run(action: () => Promise<void>, success?: string): Promise<void> {
    busy = true;
    try {
      await action();
      if (success) toast(success);
    } catch (error) {
      toast(errorText(error), 'error');
    } finally {
      busy = false;
    }
  }

  async function importFile(file: File): Promise<void> {
    await run(async () => {
      const report = await devicesApi.import(file);
      const parts = [`导入成功 ${report.imported} 条`];
      if (report.skipped_empty) parts.push(`跳过空行 ${report.skipped_empty}`);
      if (report.skipped_invalid) parts.push(`跳过无效行 ${report.skipped_invalid}（第 ${report.invalid_rows.join('、')} 行）`);
      if (report.duplicates) parts.push(`重复 ${report.duplicates} 条（已保留）`);
      if (report.truncated) parts.push(`截断 ${report.truncated} 行`);
      toast(parts.join('，'));
      await loadOptions();
      await loadDevices();
    });
  }

  async function chooseImport(): Promise<void> {
    try {
      const native = await pickExcel();
      if (native) await importFile(native);
      else if (native === undefined) fileInput?.click();
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function download(kind: 'export' | 'template'): Promise<void> {
    await run(async () => {
      const response = kind === 'export'
        ? await devicesApi.exportFile() : await devicesApi.template();
      const filename = kind === 'export' ? '设备台账.xlsx' : '设备导入模板.xlsx';
      const saved = await saveBlob(await response.blob(), filename, filename);
      if (saved) toast(`${filename} 已保存`);
    });
  }

  function printSelected(): void {
    if (!devices.selectedIds.length) return;
    beginPrintSelection(devices.selectedIds);
    setView('print');
  }

  function printAll(): void {
    beginPrintSelection([]);
    setView('print');
  }

  async function remove(): Promise<void> {
    const device = devices.deleting;
    if (!device) return;
    await run(async () => {
      await devicesApi.remove(device);
      removeSelected(device.id);
      cancelDelete();
      toast('已删除设备');
      await loadOptions();
      await loadDevices();
    });
  }

  async function dedupe(): Promise<void> {
    if (!window.confirm('将合并名称、位置、控制范围完全相同的重复记录，每组保留最早一条；此操作不可撤销。建议先备份。')) return;
    await run(async () => {
      const report = await devicesApi.dedupe();
      toast(`已删除 ${report.removed} 条重复，剩余 ${report.remaining} 条`);
      await loadOptions();
      await loadDevices();
    });
  }
</script>

<section class="page">
  <div class="toolbar">
    <form class="filters" onsubmit={(event) => { event.preventDefault(); void applyFilters(); }}>
      <label class="search">
        <input type="search" placeholder="搜索名称、位置、电话" bind:value={devices.draftFilters.keyword}>
      </label>
      <select aria-label="搜索字段" bind:value={devices.draftFilters.field}>
        <option value="">全部字段</option>
        <option value="dev_name">设备名称</option>
        <option value="location">位置</option>
        <option value="control_range">控制范围</option>
        <option value="phone">维护电话</option>
      </select>
      <select aria-label="按名称筛选" bind:value={devices.draftFilters.name}>
        <option value="">全部名称</option>
        {#each devices.options.names as name (name)}<option value={name}>{name}</option>{/each}
      </select>
      <select aria-label="按位置筛选" bind:value={devices.draftFilters.location}>
        <option value="">全部位置</option>
        {#each devices.options.locations as location (location)}<option value={location}>{location}</option>{/each}
      </select>
      <button class="btn btn-primary" type="submit">查询</button>
      <button class="btn btn-ghost" type="button" onclick={() => void resetFilters()}>重置</button>
    </form>
    <div class="toolbar">
      <button class="btn btn-ghost" disabled={busy} onclick={() => void download('template')}>模板</button>
      <button class="btn btn-ghost" disabled={busy} onclick={() => void chooseImport()}>导入</button>
      <button class="btn btn-ghost" disabled={busy} onclick={() => void download('export')}>导出</button>
      <button class="btn btn-ghost" onclick={printAll}>打印</button>
      <button class="btn btn-ghost" disabled={!devices.selectedIds.length} onclick={printSelected}>
        打印选中{devices.selectedIds.length ? `（${devices.selectedIds.length}）` : ''}
      </button>
      <input bind:this={fileInput} type="file" accept=".xlsx" hidden onchange={(event) => {
        const file = event.currentTarget.files?.[0];
        event.currentTarget.value = '';
        if (file) void importFile(file);
      }}>
      {#if session.isAdmin}<button class="btn btn-ghost" disabled={busy} onclick={() => void dedupe()}>合并重复</button>{/if}
      <button class="btn btn-primary" onclick={() => openEditor(null)}>新增设备</button>
    </div>
  </div>

  <div class="table-wrap">
    <table>
      <thead><tr>
        <th class="col-select"><input type="checkbox" aria-label="全选本页" checked={allChecked}
          indeterminate={someChecked && !allChecked} onchange={(event) => togglePage(event.currentTarget.checked)}></th>
        <th class="col-id">编号</th><th>设备名称</th><th>位置</th><th>控制范围</th><th>维护电话</th><th class="col-actions">操作</th>
      </tr></thead>
      <tbody>
        {#each devices.items as item (item.id)}
          <tr>
            <td class="col-select"><input type="checkbox" aria-label={`选择设备 ${item.id}`}
              checked={devices.selectedIds.includes(item.id)}
              onchange={(event) => toggleSelected(item.id, event.currentTarget.checked)}></td>
            <td class="col-id">{item.id}</td><td>{item.dev_name}</td><td>{item.location}</td>
            <td>{item.control_range}</td><td>{item.phone}</td>
            <td class="col-actions">
              <button class="row-btn" onclick={() => openEditor(item)}>编辑</button>
              <button class="row-btn danger" onclick={() => confirmDelete(item)}>删除</button>
            </td>
          </tr>
        {/each}
      </tbody>
    </table>
    {#if !devices.items.length}<div class="empty">{devices.loading ? '加载中…' : '没有匹配的设备。'}</div>{/if}
  </div>
  <footer class="pager">
    <span>共 <strong>{devices.total}</strong> 条（全部 {devices.totalAll}）</span>
    <span>第 {devices.page + 1} / {devices.pageCount} 页</span>
    <div class="pager-buttons">
      <button class="btn btn-ghost" disabled={devices.page <= 0} onclick={() => void changePage(-1)}>上一页</button>
      <button class="btn btn-ghost" disabled={devices.page + 1 >= devices.pageCount} onclick={() => void changePage(1)}>下一页</button>
    </div>
  </footer>
</section>

<DeviceForm />
<Modal open={devices.deleting !== null} title="删除设备" onClose={cancelDelete}>
  <p>确定删除「{devices.deleting?.dev_name}」·{devices.deleting?.location}？删除后不可恢复。</p>
  {#snippet actions()}
    <button class="btn btn-ghost" onclick={cancelDelete}>取消</button>
    <button class="btn btn-danger" disabled={busy} onclick={() => void remove()}>确认删除</button>
  {/snippet}
</Modal>
