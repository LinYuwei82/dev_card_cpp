<script lang="ts">
  import { session } from '../state/session.svelte';
  import { devices } from '../state/devices.svelte';
  import { openDataDirectory, isDesktop } from '../desktop';
  import { toast } from '../state/toast.svelte';
  import { errorText } from '../format';

  async function openDirectory(): Promise<void> {
    const path = session.bootstrap?.data_dir;
    if (!path) return;
    try {
      await openDataDirectory(path);
      if (!isDesktop()) toast(`数据目录路径已复制：${path}`);
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }
</script>

<footer class="statusbar">
  <span class="status-left">
    <span>{session.user?.display_name || session.user?.user_name || '—'}</span>
    <span class="status-dot">·</span><span>{isDesktop() ? '单机版' : '网络版'}</span>
  </span>
  <span class="status-count">共 {devices.total} 条</span>
  <span class="status-right">
    <span>v{session.bootstrap?.version || '—'}</span>
    <span>schema {session.bootstrap?.schema_version ?? '—'}</span>
    <button class="status-link" title="打开数据目录" onclick={() => void openDirectory()}>
      {session.bootstrap?.data_dir || '—'}
    </button>
  </span>
</footer>
