export function formatBytes(bytes: number): string {
  if (!bytes) return '0 B';
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KiB`;
  return `${(bytes / 1024 / 1024).toFixed(2)} MiB`;
}

export function formatPhone(value: string): string {
  const phone = String(value ?? '');
  if (phone.length <= 3) return phone;
  if (phone.length <= 7) return `${phone.slice(0, 3)} ${phone.slice(3)}`;
  return `${phone.slice(0, 3)} ${phone.slice(3, 7)} ${phone.slice(7)}`;
}

export function roleLabel(role: string): string {
  return role === 'admin' ? '管理员' : '普通用户';
}

export function errorText(error: unknown): string {
  return error instanceof Error ? error.message : '操作失败，请稍后重试';
}
