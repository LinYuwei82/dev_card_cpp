<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { devices } from '../lib/state/devices.svelte';
  import {
    clearPrintSelection, ensurePrintFonts, loadCoverage, loadPrintCards,
    printState, setLayout, uncoveredChars,
  } from '../lib/state/print.svelte';
  import { session, setView } from '../lib/state/session.svelte';
  import { toast } from '../lib/state/toast.svelte';
  import { errorText } from '../lib/format';
  import { invokeDesktop, isDesktop, onDesktopEvent } from '../lib/desktop';
  import PrintCard from './PrintCard.svelte';

  let stage = $state<HTMLElement | null>(null);
  let scale = $state(1);
  let exporting = $state(false);
  const sheets = $derived.by(() => {
    const result = [];
    for (let start = 0; start < printState.items.length; start += printState.layout) {
      result.push(printState.items.slice(start, start + printState.layout));
    }
    return result;
  });
  const missing = $derived(uncoveredChars(printState.company + printState.items
    .map((item) => item.dev_name + item.location + item.control_range).join('')));

  function resize(): void {
    if (!stage) return;
    const width = stage.clientWidth;
    scale = width ? Math.max(0.2, Math.min(1, Math.round((width - 8) / (210 * 96 / 25.4) * 1000) / 1000)) : 1;
  }

  onMount(() => {
    const observer = new ResizeObserver(resize);
    if (stage) observer.observe(stage);
    void load();
    window.addEventListener('resize', resize);
    const stopEvents = onDesktopEvent('devcard.print.result', (raw) => {
      const result = raw as { ok?: boolean; canceled?: boolean; error?: string };
      exportDone();
      exporting = false;
      if (result.canceled) return;
      if (result.ok) toast('PDF 已导出');
      else toast(result.error || 'PDF 导出失败', 'error');
    });
    return () => {
      stopEvents();
      observer.disconnect();
      window.removeEventListener('resize', resize);
    };
  });

  async function load(): Promise<void> {
    try {
      await loadCoverage();
      await loadPrintCards(devices.filters);
      await tick();
      resize();
      if (!await ensurePrintFonts()) toast(printState.fontError, 'error');
    } catch (error) {
      toast(errorText(error), 'error');
    }
  }

  async function print(action: 'print' | 'exportPdf'): Promise<void> {
    if (!printState.items.length || exporting) return;
    if (!printState.fontsReady) {
      toast(printState.fontError || '字体尚未就绪，已中止', 'error');
      return;
    }
    if (!isDesktop()) {
      window.print();
      return;
    }
    exporting = true;
    try {
      if (action === 'print') {
        await invokeDesktop('devcard.print.start');
      } else {
        const accepted = await invokeDesktop('devcard.print.export_pdf', {
          filename: '设备管理卡.pdf',
        });
        if (!accepted) exporting = false;
        // 成功/取消/失败由 devcard.print.result 事件结束等待并恢复布局。
      }
    } catch (error) {
      toast(errorText(error), 'error');
      exporting = false;
    }
  }

  function exportLayout(): { pages: number; rects: unknown[] } | { error: string } {
    if (session.view !== 'print') return { error: '请先进入卡片打印页' };
    if (!printState.fontsReady) return { error: printState.fontError || '字体未就绪' };
    document.body.classList.add('is-export');
    window.scrollTo(0, 0);
    const rects = Array.from(document.querySelectorAll('.sheet')).map((sheet) => {
      const rect = sheet.getBoundingClientRect();
      return { x: rect.left + window.scrollX, y: rect.top + window.scrollY, width: rect.width, height: rect.height };
    });
    return { pages: rects.length, rects };
  }

  function exportDone(): void {
    document.body.classList.remove('is-export');
    resize();
  }

  $effect(() => {
    window.__devcardPrint = {
      ready: () => JSON.stringify(exportLayout()),
      done: () => { exportDone(); return 'true'; },
    };
    return () => {
      exportDone();
      window.__devcardPrint = undefined;
    };
  });
</script>

<section class="page print-page">
  <div class="print-toolbar">
    <div class="print-head">
      <h2>卡片打印</h2>
      <p>{printState.ids.length ? `已选 ${printState.ids.length} 台` : '当前筛选结果'} · {printState.items.length} 条 · 每页 {printState.layout} 张 · {printState.pages} 页
        {#if printState.truncated}（超过 {printState.limit} 条，已截断）{/if}</p>
    </div>
    <div class="print-controls">
      <label class="inline">版式
        <select value={printState.layout} onchange={(event) => setLayout(Number(event.currentTarget.value) as 1 | 6 | 12)}>
          <option value="12">一页 12 张（3 × 4）</option>
          <option value="6">一页 6 张（3 × 2）</option>
          <option value="1">一页 1 张</option>
        </select>
      </label>
      <button class="btn btn-ghost" onclick={() => setView('devices')}>返回台账</button>
      {#if printState.ids.length}
        <button class="btn btn-ghost" onclick={() => { clearPrintSelection(); void load(); }}>恢复全部筛选结果</button>
      {/if}
      <button class="btn btn-ghost" disabled={!printState.items.length || exporting} onclick={() => void print('exportPdf')}>导出 PDF</button>
      <button class="btn btn-primary" disabled={!printState.items.length || exporting} onclick={() => void print('print')}>直接打印</button>
    </div>
  </div>
  <p class="print-hint">{isDesktop() ? '导出和打印共用当前快照与版式。' : '浏览器模式：打印对话框中选择“另存为 PDF”。'}</p>
  {#if missing.length}<p class="print-hint is-over">以下字符不在打印子集内：{missing.join('、')}。公司名超宽时服务端/原生导出会中止。</p>{/if}
  {#if printState.busy}<p class="print-hint">正在读取打印数据…</p>{/if}
  <div class="print-stage" bind:this={stage} style={`--sheet-scale: ${scale}`}>
    {#each sheets as pageItems, index (index)}
      <div class="sheet-wrap">
        <div class="sheet" data-layout={printState.layout}>
          {#each pageItems as device (device.id)}
            <PrintCard {device} company={printState.company} />
          {/each}
        </div>
      </div>
    {/each}
  </div>
  {#if !printState.items.length && !printState.busy}<div class="empty">当前范围没有可打印设备。</div>{/if}
</section>
