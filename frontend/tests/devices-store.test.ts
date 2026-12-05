import { beforeEach, describe, expect, it, vi } from 'vitest';
import { devicesApi } from '../src/lib/api/devices';
import {
  applyFilters, changePage, clearSelection, devices, loadDevices, resetFilters,
  resetForTest, togglePage, toggleSelected,
} from '../src/lib/state/devices.svelte';
import type { Device, DevicePage } from '../src/lib/types';

function device(id: number): Device {
  return {
    id, dev_name: `设备${id}`, location: 'A', control_range: '', phone: '',
    updated_at: '2026-01-01', created_at: '2026-01-01',
    version: 1, updated_by: 'tester',
  };
}

function list(items: Device[], total = items.length, page = 0): DevicePage {
  return { items, total, total_all: total, page, page_size: 20 };
}

beforeEach(() => {
  resetForTest();
  vi.restoreAllMocks();
});

describe('device pagination and selection', () => {
  it('starts at page zero and falls back after deleting the last row on the last page', async () => {
    vi.spyOn(devicesApi, 'list')
      .mockResolvedValueOnce(list([], 20, 1))
      .mockResolvedValueOnce(list([device(20)], 20, 0));
    devices.page = 1;
    const firstFilters = devices.filters;
    await loadDevices();
    expect(devicesApi.list).toHaveBeenNthCalledWith(1, firstFilters, 1);
    expect(devicesApi.list).toHaveBeenNthCalledWith(2, firstFilters, 0);
    expect(devices.page).toBe(0);
    expect(devices.items).toHaveLength(1);
  });

  it('resets page when filters change and clamps page navigation', async () => {
    vi.spyOn(devicesApi, 'list').mockResolvedValue(list([device(1)], 1));
    devices.page = 3;
    await applyFilters();
    expect(devices.page).toBe(0);
    await changePage(-1);
    expect(devicesApi.list).toHaveBeenCalledOnce();
    await resetFilters();
    expect(devices.page).toBe(0);
  });

  it('keeps cross-page IDs and toggles the current page as a unit', () => {
    devices.items = [device(1), device(2)];
    toggleSelected(99, true);
    togglePage(true);
    expect(devices.selectedIds).toEqual([99, 1, 2]);
    toggleSelected(1, false);
    expect(devices.selectedIds).toEqual([99, 2]);
    togglePage(false);
    expect(devices.selectedIds).toEqual([99]);
    clearSelection();
    expect(devices.selectedIds).toEqual([]);
  });
});
