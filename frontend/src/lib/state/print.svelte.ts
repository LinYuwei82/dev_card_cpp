import { SvelteSet, SvelteURLSearchParams } from 'svelte/reactivity';
import { getJson } from '../api/client';
import type { Device, FontCoverage, FontSpec, PrintCards } from '../types';
import type { DeviceFilters } from '../types';

interface PrintState {
  items: Device[];
  ids: number[];
  truncated: boolean;
  limit: number;
  company: string;
  layout: 1 | 6 | 12;
  busy: boolean;
  fontsReady: boolean;
  fontError: string;
  coverage: FontCoverage | null;
  requestSequence: number;
}

const state = $state<PrintState>({
  items: [], ids: [], truncated: false, limit: 10000,
  company: '', layout: 12, busy: false, fontsReady: false,
  fontError: '', coverage: null, requestSequence: 0,
});

export const printState = {
  get items() { return state.items; },
  get ids() { return state.ids; },
  get truncated() { return state.truncated; },
  get limit() { return state.limit; },
  get company() { return state.company; },
  get layout() { return state.layout; },
  get busy() { return state.busy; },
  get fontsReady() { return state.fontsReady; },
  get fontError() { return state.fontError; },
  get coverage() { return state.coverage; },
  get pages() { return Math.ceil(state.items.length / state.layout); },
};

export function setLayout(layout: 1 | 6 | 12): void { state.layout = layout; }

export function beginPrintSelection(ids: number[]): void {
  state.ids = [...ids];
}

export function clearPrintSelection(): void {
  state.ids = [];
}

export function printQuery(filters: DeviceFilters): string {
  const params = new SvelteURLSearchParams();
  if (state.ids.length > 0) {
    params.set('ids', state.ids.join(','));
    return params.toString();
  }
  if (filters.keyword) params.set('keyword', filters.keyword);
  if (filters.field) params.set('field', filters.field);
  if (filters.name) params.set('name', filters.name);
  if (filters.location) params.set('location', filters.location);
  return params.toString();
}

export async function loadPrintCards(filters: DeviceFilters): Promise<void> {
  const sequence = ++state.requestSequence;
  state.busy = true;
  try {
    const data = await getJson<PrintCards>(`/api/print/cards?${printQuery(filters)}`);
    if (sequence !== state.requestSequence) return;
    state.items = data.items;
    state.truncated = data.truncated;
    state.limit = data.print_limit;
    state.company = data.company_name;
    if (state.ids.length) {
      const present = new SvelteSet(data.items.map((item) => item.id));
      state.ids = state.ids.filter((id) => present.has(id));
    }
  } finally {
    if (sequence === state.requestSequence) state.busy = false;
  }
}

export async function loadCoverage(): Promise<FontCoverage> {
  const coverage = await getJson<FontCoverage>('/api/fonts/coverage');
  state.coverage = coverage;
  return coverage;
}

export function fontCovers(codepoint: number): boolean {
  const ranges = state.coverage?.ranges;
  if (!ranges) return true;
  let low = 0;
  let high = ranges.length;
  while (low < high) {
    const mid = (low + high) >> 1;
    const range = ranges[mid];
    if (!range) return true;
    if (codepoint < range[0]) high = mid;
    else if (codepoint > range[1]) low = mid + 1;
    else return true;
  }
  return false;
}

export function uncoveredChars(text: string): string[] {
  const missing: string[] = [];
  for (const char of text) {
    const cp = char.codePointAt(0) ?? 0;
    if (cp >= 0x20 && !fontCovers(cp) && !missing.includes(char)) missing.push(char);
  }
  return missing;
}

async function sha256(buffer: ArrayBuffer): Promise<string> {
  const digest = await crypto.subtle.digest('SHA-256', buffer);
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, '0')).join('');
}

async function verifyFont(spec: FontSpec): Promise<boolean> {
  const response = await fetch(spec.url, { cache: 'no-store' });
  if (!response.ok) return false;
  const buffer = await response.arrayBuffer();
  return buffer.byteLength === spec.bytes && await sha256(buffer) === spec.sha256;
}

export async function ensurePrintFonts(): Promise<boolean> {
  state.fontError = '';
  if (!window.isSecureContext || !crypto.subtle) {
    state.fontsReady = false;
    state.fontError = '当前安全上下文不支持字体完整性校验，打印/导出已中止';
    return false;
  }
  try {
    const coverage = state.coverage ?? await loadCoverage();
    const verified = await Promise.all(coverage.fonts.map(verifyFont));
    const loaded = await Promise.all([
      document.fonts.load('700 11pt "DevCard Sans"', '设备管理卡 0123456789'),
      document.fonts.load('400 11pt "DevCard Sans"', '设备管理卡 0123456789'),
    ]);
    await document.fonts.ready;
    const usable = loaded.every((faces) => faces.length > 0) && verified.every(Boolean);
    state.fontsReady = usable;
    if (!usable) state.fontError = '子集字体未通过完整性或加载校验，打印/导出已中止';
    return usable;
  } catch (reason) {
    state.fontsReady = false;
    state.fontError = reason instanceof Error ? reason.message : '字体校验失败';
    return false;
  }
}

export function resetPrintForTest(): void {
  state.items = [];
  state.ids = [];
  state.coverage = null;
  state.fontsReady = false;
  state.fontError = '';
}
