<script lang="ts">
  import { devicesApi } from '../lib/api/devices';
  import { ApiError } from '../lib/api/client';
  import { errorText } from '../lib/format';
  import type { Device, DeviceInput } from '../lib/types';
  import { closeEditor, loadDevices, loadOptions, devices } from '../lib/state/devices.svelte';
  import { session } from '../lib/state/session.svelte';
  import { toast } from '../lib/state/toast.svelte';
  import Modal from '../lib/components/Modal.svelte';

  const editing = $derived(devices.editing);
  const isEdit = $derived(editing !== null);
  let form = $state<DeviceInput>({ dev_name: '', location: '', control_range: '', phone: '' });
  let error = $state('');
  let busy = $state(false);

  $effect(() => {
    error = '';
    if (devices.editing === undefined) return;
    const device = devices.editing;
    form = device
      ? {
          dev_name: device.dev_name, location: device.location,
          control_range: device.control_range, phone: device.phone,
          version: device.version,
        }
      : { dev_name: '', location: '', control_range: '', phone: '' };
    error = '';
  });

  function payload(): DeviceInput {
    const next: DeviceInput = {
      dev_name: form.dev_name.trim(),
      location: form.location.trim(),
      control_range: form.control_range.trim(),
      phone: form.phone.trim(),
    };
    if (editing) next.version = editing.version;
    return next;
  }

  async function save(request: Promise<Device>, wasEditing: boolean): Promise<void> {
    await request;
    closeEditor();
    toast(wasEditing ? '已保存修改' : '已新增设备');
    await loadOptions();
    if (!wasEditing) devices.page = 0;
    await loadDevices();
  }

  async function forceConflict(id: number, input: DeviceInput): Promise<void> {
    if (!window.confirm(
      '数据已被他人修改。强制覆盖会用当前内容覆盖别人刚保存的修改，并写入审计。确定继续？',
    )) {
      closeEditor();
      await loadDevices();
      return;
    }
    await devicesApi.force(id, input);
    closeEditor();
    toast('已强制覆盖（已写入审计）');
    await loadOptions();
    await loadDevices();
  }

  async function submit(event: SubmitEvent): Promise<void> {
    event.preventDefault();
    error = '';
    busy = true;
    const input = payload();
    const current = editing;
    try {
      if (current) {
        await save(devicesApi.update(current.id, input), true);
      } else {
        await save(devicesApi.create(input), false);
      }
    } catch (reason) {
      if (reason instanceof ApiError && reason.conflict && current && session.isAdmin) {
        try {
          await forceConflict(current.id, input);
        } catch (forceError) {
          error = errorText(forceError);
        }
      } else if (reason instanceof ApiError && reason.conflict) {
        closeEditor();
        toast('数据已被他人修改，请刷新后重试', 'error');
        await loadDevices();
      } else {
        error = errorText(reason);
      }
    } finally {
      busy = false;
    }
  }
</script>

<Modal
  open={devices.editing !== undefined}
  title={isEdit ? '编辑设备' : '新增设备'}
  onClose={closeEditor}
  wide
>
  <p class="hint">四个字段均必填，单字段不超过 20 个字符。</p>
  <form class="modal-form" onsubmit={submit}>
    <label>设备名称<input maxlength="20" required bind:value={form.dev_name}></label>
    <label>位置<input maxlength="20" required bind:value={form.location}></label>
    <label>控制范围<input maxlength="20" required bind:value={form.control_range}></label>
    <label>维护电话<input maxlength="20" required bind:value={form.phone}></label>
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
    <div class="modal-actions">
      <button class="btn btn-ghost" type="button" onclick={closeEditor}>取消</button>
      <button class="btn btn-primary" type="submit" disabled={busy}>{busy ? '保存中…' : '保存'}</button>
    </div>
  </form>
</Modal>
