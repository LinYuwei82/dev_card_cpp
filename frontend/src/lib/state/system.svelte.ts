import { SvelteSet } from 'svelte/reactivity';
import { getJson } from '../api/client';
import { systemApi, usersApi } from '../api/devices';
import type {
  BackupEntry, Bootstrap, CompanySettings, FontCoverage,
  LogoUploadResult, User,
} from '../types';

export const DEFAULT_COMPANY_NAME = '深圳市安业物业管理有限公司';
export const DEFAULT_COMPANY_MAX_WIDTH = 13;
export const LOGO_MAX_BYTES = 2 * 1024 * 1024;
const WIDTH_EPSILON = 1e-9;

export type CodepointRange = [number, number];

interface SystemState {
  users: User[];
  backups: BackupEntry[];
  company: CompanySettings;
  logoUrl: string;
  logoUpdatedAt: string;
  coverage: FontCoverage | null;
  loadingUsers: boolean;
  loadingBackups: boolean;
  savingCompany: boolean;
  logoUploading: boolean;
}

const state = $state<SystemState>({
  users: [],
  backups: [],
  company: {
    company_name: '',
    company_name_print: DEFAULT_COMPANY_NAME,
    company_name_width: 0,
    company_name_max_width: DEFAULT_COMPANY_MAX_WIDTH,
    is_default: true,
  },
  logoUrl: '/company-logo',
  logoUpdatedAt: '',
  coverage: null,
  loadingUsers: false,
  loadingBackups: false,
  savingCompany: false,
  logoUploading: false,
});

export const system = {
  get users() { return state.users; },
  get backups() { return state.backups; },
  get company() { return state.company; },
  get logoUrl() { return state.logoUrl; },
  get logoUpdatedAt() { return state.logoUpdatedAt; },
  get coverage() { return state.coverage; },
  get loadingUsers() { return state.loadingUsers; },
  get loadingBackups() { return state.loadingBackups; },
  get savingCompany() { return state.savingCompany; },
  get logoUploading() { return state.logoUploading; },
};

export async function loadUsers(): Promise<void> {
  state.loadingUsers = true;
  try {
    const data = await usersApi.list();
    state.users = data.items;
  } finally {
    state.loadingUsers = false;
  }
}

export async function loadBackups(): Promise<void> {
  state.loadingBackups = true;
  try {
    const data = await systemApi.backups();
    state.backups = data.items;
  } finally {
    state.loadingBackups = false;
  }
}

export async function createBackup(): Promise<BackupEntry> {
  return await systemApi.backupNow();
}

export async function restoreBackup(name: string): Promise<void> {
  await systemApi.restore(name);
}

export function initSystemFromBootstrap(data: Bootstrap): void {
  const maxWidth = data.company_name_max_width || DEFAULT_COMPANY_MAX_WIDTH;
  state.company = {
    company_name: data.company_name,
    company_name_print: data.company_name_print,
    company_name_width: companyNameWidth(data.company_name),
    company_name_max_width: maxWidth,
    is_default: data.company_name_is_default,
  };
  state.logoUrl = data.company_logo_url || '/company-logo';
  state.logoUpdatedAt = data.company_logo_updated_at;
}

export async function saveCompany(companyName: string): Promise<CompanySettings> {
  state.savingCompany = true;
  try {
    const company = await systemApi.saveCompany(companyName);
    state.company = company;
    return company;
  } finally {
    state.savingCompany = false;
  }
}

export function validateLogoFile(file: File): string | null {
  if (file.size > LOGO_MAX_BYTES) return '图标不能超过 2 MB';
  if (file.type !== 'image/png' && file.type !== 'image/jpeg') {
    return '只接受 PNG 或 JPEG 图片（不支持 SVG）';
  }
  return null;
}

export function withCacheBust(url: string, timestamp = Date.now()): string {
  const separator = url.includes('?') ? '&' : '?';
  return `${url}${separator}t=${timestamp}`;
}

export async function uploadLogo(file: File): Promise<LogoUploadResult> {
  if (state.logoUploading) throw new Error('正在处理图标，请稍候');
  const invalid = validateLogoFile(file);
  if (invalid) throw new Error(invalid);
  state.logoUploading = true;
  try {
    const result = await systemApi.uploadLogo(file);
    state.logoUrl = withCacheBust(result.logo_url);
    state.logoUpdatedAt = result.updated_at;
    return result;
  } finally {
    state.logoUploading = false;
  }
}

export async function resetLogo(): Promise<void> {
  if (state.logoUploading) throw new Error('正在处理图标，请稍候');
  state.logoUploading = true;
  try {
    const result = await systemApi.resetLogo();
    state.logoUrl = withCacheBust(result.logo_url || '/company-logo');
    state.logoUpdatedAt = result.updated_at;
  } finally {
    state.logoUploading = false;
  }
}

export async function loadFontCoverage(): Promise<FontCoverage> {
  try {
    const coverage = await getJson<FontCoverage>('/api/fonts/coverage');
    state.coverage = coverage;
    return coverage;
  } catch (error) {
    // 清单不可用时按“未知”处理，不能误报所有字都缺。
    state.coverage = null;
    throw error;
  }
}

export function knownFontRanges(coverage: FontCoverage | null): CodepointRange[] | null {
  return coverage?.available ? coverage.ranges : null;
}

export function fontCovers(
  codepoint: number,
  ranges: readonly CodepointRange[] | null = knownFontRanges(state.coverage),
): boolean {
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

export function uncoveredChars(
  text: string,
  ranges: readonly CodepointRange[] | null = knownFontRanges(state.coverage),
): string[] {
  const missing: string[] = [];
  const seen = new SvelteSet<string>();
  for (const char of text) {
    const codepoint = char.codePointAt(0) ?? 0;
    if (codepoint < 0x20 || seen.has(char)) continue;
    if (!fontCovers(codepoint, ranges)) {
      seen.add(char);
      missing.push(char);
    }
  }
  return missing;
}

// 与服务端一致：非 ASCII 按 1 字宽，ASCII 字母、数字和符号按 0.5 字宽。
export function companyNameWidth(value: string): number {
  let width = 0;
  for (const char of value) {
    width += (char.codePointAt(0) ?? 0) < 0x80 ? 0.5 : 1;
  }
  return width;
}

// 遇到第一个超宽字符即停止，不跳过它继续拼接后面的窄字符。
export function truncateCompanyName(
  value: string,
  maxWidth = DEFAULT_COMPANY_MAX_WIDTH,
): string {
  let width = 0;
  let result = '';
  for (const char of value) {
    const charWidth = (char.codePointAt(0) ?? 0) < 0x80 ? 0.5 : 1;
    if (width + charWidth > maxWidth + WIDTH_EPSILON) break;
    width += charWidth;
    result += char;
  }
  return result;
}

export function formatCompanyWidth(width: number): string {
  return String(Math.round(width * 100) / 100);
}
