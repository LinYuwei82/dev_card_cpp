<script lang="ts">
  import type { Device } from '../lib/types';
  import { formatPhone } from '../lib/format';

  interface Props {
    device: Device;
    company: string;
  }
  let { device, company }: Props = $props();
</script>

<article class="card" data-device-id={device.id}>
  <span class="card-logo"><img src="/company-logo" alt=""></span>
  <div class="card-company"><span>{company}</span></div>
  <div class="card-title">设备管理卡</div>
  {#each [
    ['设备名称：', device.dev_name, 1],
    ['位　　置：', device.location, 2],
    ['控制范围：', device.control_range, 3],
    ['维护电话：', formatPhone(device.phone), 4],
  ] as [label, value, row] (row)}
    <div class="card-field r{row}">
      <span class="card-label">{label}</span><span class="card-value">{value}</span>
    </div>
  {/each}
  <span class="card-sep s1"></span><span class="card-sep s2"></span>
  <span class="card-sep s3"></span><span class="card-sep s4"></span>
</article>
