import { describe, expect, it, vi } from 'vitest';
import { usersApi, systemApi } from '../src/lib/api/devices';
import { errorText, formatBytes, roleLabel } from '../src/lib/format';
import {
  companyNameWidth, fontCovers, formatCompanyWidth, loadBackups, loadUsers,
  system, truncateCompanyName, uncoveredChars, validateLogoFile, withCacheBust,
} from '../src/lib/state/system.svelte';
import type { User } from '../src/lib/types';

describe('company name width and truncation', () => {
  it('counts CJK as 1 and ASCII as 0.5', () => {
    expect(companyNameWidth('深圳市安业物业管理有限公司')).toBe(13);
    expect(companyNameWidth('ABC 123')).toBe(3.5);
    expect(companyNameWidth('A中B')).toBe(2);
    expect(companyNameWidth('😀')).toBe(1);
    expect(companyNameWidth('')).toBe(0);
  });

  it('truncates at the first character that exceeds the width', () => {
    expect(truncateCompanyName('深圳市安业物业管理有限公司', 13))
      .toBe('深圳市安业物业管理有限公司');
    expect(truncateCompanyName('深圳市安业物业管理有限公司名称', 13))
      .toBe('深圳市安业物业管理有限公司');
    expect(truncateCompanyName('a中b', 1)).toBe('a');
    expect(truncateCompanyName('ab中c', 2)).toBe('ab中');
    expect(truncateCompanyName('abcdef', 2)).toBe('abcd');
  });

  it('accepts exact widths within floating point epsilon', () => {
    expect(truncateCompanyName('abcdefghijklmnopqrstuvwxyz', 13)).toHaveLength(26);
    expect(truncateCompanyName('abcdefghijklmnopqrstuvwxyz0', 13)).toHaveLength(26);
  });

  it('formats widths without noisy floating point tails', () => {
    expect(formatCompanyWidth(2.5)).toBe('2.5');
    expect(formatCompanyWidth(0.30000000000000004)).toBe('0.3');
    expect(formatCompanyWidth(13)).toBe('13');
  });
});

describe('font coverage binary search', () => {
  const ranges: Array<[number, number]> = [[0x61, 0x7a], [0x4e00, 0x4e02]];

  it('finds boundary codepoints and rejects gaps', () => {
    expect(fontCovers(0x4e00, ranges)).toBe(true);
    expect(fontCovers(0x4e02, ranges)).toBe(true);
    expect(fontCovers(0x4e03, ranges)).toBe(false);
    expect(fontCovers(0x61, ranges)).toBe(true);
    expect(fontCovers(0x7a, ranges)).toBe(true);
    expect(fontCovers(0x7b, ranges)).toBe(false);
    expect(fontCovers(0x4e00, null)).toBe(true);
  });

  it('lists each missing visible character once', () => {
    expect(uncoveredChars('a中中b😀\n', ranges)).toEqual(['中', '😀']);
    expect(uncoveredChars('abc', ranges)).toEqual([]);
    expect(uncoveredChars('未知', null)).toEqual([]);
  });
});

describe('shared formatting helpers', () => {
  it('formats byte sizes', () => {
    expect(formatBytes(0)).toBe('0 B');
    expect(formatBytes(512)).toBe('512 B');
    expect(formatBytes(1024)).toBe('1.0 KiB');
    expect(formatBytes(1536)).toBe('1.5 KiB');
    expect(formatBytes(2 * 1024 * 1024)).toBe('2.00 MiB');
  });

  it('labels roles and extracts error messages', () => {
    expect(roleLabel('admin')).toBe('管理员');
    expect(roleLabel('user')).toBe('普通用户');
    expect(errorText(new Error('保存失败'))).toBe('保存失败');
    expect(errorText('invalid')).toBe('操作失败，请稍后重试');
  });
});

describe('logo validation and cache busting', () => {
  it('accepts PNG and JPEG up to 2 MB', () => {
    const png = new File([new Uint8Array(10)], 'logo.png', { type: 'image/png' });
    const jpeg = new File([new Uint8Array(10)], 'logo.jpg', { type: 'image/jpeg' });
    expect(validateLogoFile(png)).toBeNull();
    expect(validateLogoFile(jpeg)).toBeNull();
  });

  it('rejects oversized and unsupported images', () => {
    const oversized = new File(
      [new Uint8Array(2 * 1024 * 1024 + 1)], 'large.png', { type: 'image/png' },
    );
    const svg = new File(['<svg />'], 'logo.svg', { type: 'image/svg+xml' });
    expect(validateLogoFile(oversized)).toBe('图标不能超过 2 MB');
    expect(validateLogoFile(svg)).toBe('只接受 PNG 或 JPEG 图片（不支持 SVG）');
  });

  it('adds a timestamp without discarding existing query parameters', () => {
    expect(withCacheBust('/company-logo', 123)).toBe('/company-logo?t=123');
    expect(withCacheBust('/company-logo?v=2', 123)).toBe('/company-logo?v=2&t=123');
  });
});

describe('system store loading actions', () => {
  const user: User = {
    user_name: 'alice',
    display_name: 'Alice',
    role: 'admin',
    must_change_password: false,
  };

  it('loads users and backups through the existing API wrappers', async () => {
    vi.spyOn(usersApi, 'list').mockResolvedValue({ items: [user] });
    vi.spyOn(systemApi, 'backups').mockResolvedValue({
      items: [{ name: 'backup.db', bytes: 1024, created_at: '2026-12-05 10:00' }],
    });

    await loadUsers();
    await loadBackups();

    expect(usersApi.list).toHaveBeenCalledOnce();
    expect(system.users).toEqual([user]);
    expect(system.backups).toHaveLength(1);
    expect(system.backups[0]?.name).toBe('backup.db');
  });

  it('clears loading state and rethrows request errors', async () => {
    vi.spyOn(usersApi, 'list').mockRejectedValue(new Error('无法加载账号'));

    await expect(loadUsers()).rejects.toThrow('无法加载账号');
    expect(usersApi.list).toHaveBeenCalledOnce();
  });
});
