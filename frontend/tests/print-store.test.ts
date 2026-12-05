import { beforeEach, describe, expect, it, vi } from 'vitest';
import { getJson } from '../src/lib/api/client';
import {
  beginPrintSelection, loadPrintCards, printQuery, resetPrintForTest,
} from '../src/lib/state/print.svelte';
import type { DeviceFilters } from '../src/lib/types';

vi.mock('../src/lib/api/client', () => ({ getJson: vi.fn() }));

const filters: DeviceFilters = {
  keyword: 'filtered', field: 'location', name: 'ignored', location: 'A',
};

beforeEach(() => {
  resetPrintForTest();
  vi.mocked(getJson).mockReset();
});

describe('print query snapshots', () => {
  it('uses selected IDs alone and never intersects them with current filters', () => {
    beginPrintSelection([4, 9, 12]);
    expect(printQuery(filters)).toBe('ids=4%2C9%2C12');
    expect(printQuery(filters)).not.toContain('keyword');
  });

  it('uses all active filters only for the print-all path', () => {
    expect(printQuery(filters)).toBe(
      'keyword=filtered&field=location&name=ignored&location=A',
    );
  });

  it('drops missing selected IDs after the server response but preserves order', async () => {
    beginPrintSelection([4, 9, 12]);
    vi.mocked(getJson).mockResolvedValue({
      items: [{ id: 12 }, { id: 4 }], total: 2, truncated: false,
      print_limit: 10000, company_name: '测试公司',
    });
    await loadPrintCards(filters);
    expect(getJson).toHaveBeenCalledWith('/api/print/cards?ids=4%2C9%2C12');
  });
});
