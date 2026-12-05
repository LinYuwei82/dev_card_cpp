import { api, getJson, postJson, putJson, request, upload } from './client';
import type {
  BackupEntry, CompanySettings, Device, DeviceFilters, DeviceInput,
  DeviceOptions, DevicePage, ImportReport, LogoUploadResult,
} from '../types';

export const PAGE_SIZE = 20;

export function deviceQuery(filters: DeviceFilters, page: number): string {
  const params = new URLSearchParams({ page: String(page), page_size: String(PAGE_SIZE) });
  if (filters.keyword) params.set('keyword', filters.keyword);
  if (filters.field) params.set('field', filters.field);
  if (filters.name) params.set('name', filters.name);
  if (filters.location) params.set('location', filters.location);
  return params.toString();
}

export const devicesApi = {
  list: (filters: DeviceFilters, page: number) =>
    getJson<DevicePage>(`/api/devices?${deviceQuery(filters, page)}`),
  options: () => getJson<DeviceOptions>('/api/devices/options'),
  create: (input: DeviceInput) => postJson<Device>('/api/devices', input),
  update: (id: number, input: DeviceInput) =>
    putJson<Device>(`/api/devices/${id}`, input),
  force: (id: number, input: DeviceInput) =>
    postJson<Device>(`/api/devices/${id}/force`, input),
  remove: (device: Device) =>
    api<{ ok: boolean }>('DELETE', `/api/devices/${device.id}?version=${device.version}`),
  dedupe: () => postJson<{ removed: number; remaining: number }>(
    '/api/devices/dedupe', { confirm: 'MERGE_DUPLICATES' },
  ),
  import: (file: File) => upload<ImportReport>(
    '/api/devices/import', file, 'application/octet-stream',
  ),
  exportFile: () => request('/api/devices/export'),
  template: () => request('/api/devices/template'),
};

export const usersApi = {
  list: () => getJson<{ items: import('../types').User[] }>('/api/users'),
  create: (input: { user_name: string; display_name: string; role: string; password: string }) =>
    postJson('/api/users', input),
  update: (input: { user_name: string; display_name: string; role: string }) =>
    putJson('/api/users', input),
  remove: (name: string) =>
    api<{ ok: boolean }>('DELETE', `/api/users?name=${encodeURIComponent(name)}`),
  changePassword: (input: { old_password?: string; new_password: string; user_name?: string }) =>
    postJson('/api/users/password', input),
};

export const systemApi = {
  backups: () => getJson<{ items: BackupEntry[] }>('/api/system/backups'),
  backupNow: () => postJson<BackupEntry>('/api/system/backup'),
  restore: (name: string) => postJson<{ ok: boolean; reload: boolean }>(
    '/api/system/restore', { name, confirm: 'RESTORE' },
  ),
  saveCompany: (company_name: string) => putJson<CompanySettings>(
    '/api/system/company', { company_name },
  ),
  uploadLogo: (file: File) => upload<LogoUploadResult>(
    '/api/system/company-logo', file, file.type,
  ),
  resetLogo: () => api<{ logo_url: string; updated_at: string }>(
    'DELETE', '/api/system/company-logo',
  ),
  openDataDir: () => postJson<{ path: string }>('/api/system/open-data-dir'),
};
