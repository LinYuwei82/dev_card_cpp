import { invokeDesktop, onDesktopEvent } from './desktop';

export interface FileResult {
  request_id: string;
  ok: boolean;
  canceled?: boolean;
  path?: string;
  name?: string;
  content_base64?: string;
  code?: string;
  detail?: string;
}

const pending = new Map<string, {
  resolve: (result: FileResult) => void;
  reject: (error: Error) => void;
}>();

let listening = false;

function ensureListener(): void {
  if (listening) return;
  listening = true;
  onDesktopEvent('devcard.file.result', (raw) => {
    const result = typeof raw === 'string' ? JSON.parse(raw) as FileResult : raw as FileResult;
    const request = pending.get(result.request_id);
    if (!request) return;
    pending.delete(result.request_id);
    if (result.ok) request.resolve(result);
    else request.reject(new Error(result.detail || result.code || '文件操作失败'));
  });
}

export async function requestFile(
  command: string,
  payload: unknown,
): Promise<FileResult | null> {
  ensureListener();
  const accepted = await invokeDesktop<{ request_id: string }>(command, payload);
  if (!accepted) return null;
  return await new Promise<FileResult>((resolve, reject) => {
    pending.set(accepted.request_id, { resolve, reject });
  });
}

export function base64Bytes(base64: string): Uint8Array {
  return Uint8Array.from(atob(base64), (char) => char.charCodeAt(0));
}
