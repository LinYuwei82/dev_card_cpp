import { devicesApi, PAGE_SIZE } from '../api/devices';
import { ApiError } from '../api/client';
import type { Device, DeviceFilters, DeviceOptions } from '../types';

const emptyFilters = (): DeviceFilters => ({
  keyword: '', field: '', name: '', location: '',
});

interface DevicesState {
  items: Device[];
  total: number;
  totalAll: number;
  page: number;
  filters: DeviceFilters;
  draftFilters: DeviceFilters;
  options: DeviceOptions;
  selectedIds: number[];
  loading: boolean;
  editing: Device | null | undefined;
  deleting: Device | null;
}

const state = $state<DevicesState>({
  items: [], total: 0, totalAll: 0, page: 0,
  filters: emptyFilters(), draftFilters: emptyFilters(),
  options: { names: [], locations: [] }, selectedIds: [],
  loading: false, editing: undefined, deleting: null,
});

export const devices = {
  get items() { return state.items; },
  get total() { return state.total; },
  get totalAll() { return state.totalAll; },
  get page() { return state.page; },
  get filters() { return state.filters; },
  get draftFilters() { return state.draftFilters; },
  get options() { return state.options; },
  get selectedIds() { return state.selectedIds; },
  get loading() { return state.loading; },
  set items(value: Device[]) { state.items = value; },
  set page(value: number) { state.page = value; },
  get editing() { return state.editing; },
  get deleting() { return state.deleting; },
  get pageCount() { return Math.max(1, Math.ceil(state.total / PAGE_SIZE)); },
};

export function updateDraftFilter<K extends keyof DeviceFilters>(key: K, value: DeviceFilters[K]): void {
  state.draftFilters[key] = value;
}

export async function loadDevices(): Promise<void> {
  state.loading = true;
  try {
    let result = await devicesApi.list(state.filters, state.page);
    if (result.items.length === 0 && state.page > 0) {
      // 删除末页最后一条后，响应可能仍回显旧 page；total=0 时回第 0 页。
      state.page = result.total > 0
        ? Math.max(0, Math.ceil(result.total / PAGE_SIZE) - 1)
        : 0;
      result = await devicesApi.list(state.filters, state.page);
    }
    state.items = result.items;
    state.total = result.total;
    state.totalAll = result.total_all;
    state.page = result.page;
    pruneSelection();
  } finally {
    state.loading = false;
  }
}

export async function loadOptions(): Promise<void> {
  state.options = await devicesApi.options();
}

export function applyFilters(): Promise<void> {
  state.filters = { ...state.draftFilters };
  state.page = 0;
  return loadDevices();
}

export function resetFilters(): Promise<void> {
  state.filters = emptyFilters();
  state.draftFilters = emptyFilters();
  state.page = 0;
  return loadDevices();
}

export function changePage(delta: number): Promise<void> {
  const next = state.page + delta;
  if (next < 0 || next >= devices.pageCount) return Promise.resolve();
  state.page = next;
  return loadDevices();
}

export function openEditor(device: Device | null): void { state.editing = device; }
export function closeEditor(): void { state.editing = undefined; }
export function confirmDelete(device: Device): void { state.deleting = device; }
export function cancelDelete(): void { state.deleting = null; }

export function toggleSelected(id: number, checked: boolean): void {
  const index = state.selectedIds.indexOf(id);
  if (checked && index < 0) state.selectedIds.push(id);
  if (!checked && index >= 0) state.selectedIds.splice(index, 1);
}

export function togglePage(checked: boolean): void {
  for (const item of state.items) toggleSelected(item.id, checked);
}

export function clearSelection(): void { state.selectedIds = []; }

function pruneSelection(): void {
  const visible = new Set(state.items.map((item) => item.id));
  if (visible.size === 0) return;
  // 只清理当前页已确认不存在的 id；跨页选择不能因翻页被误删。
  const knownDeleted = state.items.length === 0;
  if (knownDeleted) state.selectedIds = [];
}

export function removeSelected(id: number): void {
  toggleSelected(id, false);
}

export function isConflict(error: unknown): boolean {
  return error instanceof ApiError && error.conflict;
}

export function resetForTest(): void {
  state.items = [];
  state.total = 0;
  state.totalAll = 0;
  state.page = 0;
  state.filters = emptyFilters();
  state.draftFilters = emptyFilters();
  state.selectedIds = [];
  state.loading = false;
  state.editing = undefined;
  state.deleting = null;
}
