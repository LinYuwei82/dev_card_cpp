import { base64Bytes, requestFile } from './file-transfer';

export interface SaveFileResult {
  canceled: boolean;
  path?: string;
}

interface FenestraBridge {
  invoke?: (command: string, payload?: unknown) => Promise<unknown>;
  onEvent?: (handler: (method: string, payload: string) => void) => unknown;
}

function parseReply(value: unknown): unknown {
  if (typeof value !== 'string') return value;
  try { return JSON.parse(value) as unknown; } catch { return value; }
}

export function fenestra(): FenestraBridge | null {
  const candidate = (window as unknown as { __fns?: FenestraBridge }).__fns;
  return candidate && typeof candidate.invoke === 'function' ? candidate : null;
}

export function isDesktop(): boolean {
  return fenestra() !== null;
}

export async function invokeDesktop<T>(command: string, payload: unknown = {}): Promise<T | null> {
  const bridge = fenestra();
  if (!bridge?.invoke) return null;
  return parseReply(await bridge.invoke(command, payload)) as T;
}

export function onDesktopEvent(topic: string, handler: (payload: unknown) => void): () => void {
  const bridge = fenestra();
  if (!bridge?.onEvent) return () => undefined;
  bridge.onEvent((method, payload) => {
    if (method !== topic) return;
    if (typeof payload !== 'string') {
      handler(payload);
      return;
    }
    try {
      handler(JSON.parse(payload) as unknown);
    } catch {
      handler(payload);
    }
  });
  // 当前固定的 Fenestra 客户端没有退订 API；监听器随页面生命周期存在。
  return () => undefined;
}

export function downloadBlob(blob: Blob, filename: string): void {
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = filename;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

async function blobBase64(blob: Blob): Promise<string> {
  const bytes = new Uint8Array(await blob.arrayBuffer());
  let binary = '';
  for (let offset = 0; offset < bytes.length; offset += 0x8000) {
    binary += String.fromCharCode(...bytes.subarray(offset, offset + 0x8000));
  }
  return btoa(binary);
}

export async function saveBlob(blob: Blob, filename: string, title: string): Promise<boolean> {
  if (!isDesktop()) {
    downloadBlob(blob, filename);
    return true;
  }
  const result = await requestFile('devcard.files.save', {
    filename, title, content_base64: await blobBase64(blob),
  });
  return !result?.canceled;
}

export async function pickExcel(): Promise<File | null | undefined> {
  if (!isDesktop()) return undefined;
  const result = await requestFile('devcard.files.open_excel', {});
  if (!result || result.canceled || !result.content_base64 || !result.name) return null;
  const bytes = base64Bytes(result.content_base64);
  const copy = new Uint8Array(bytes.byteLength);
  copy.set(bytes);
  return new File([copy.buffer], result.name, {
    type: 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet',
  });
}

export async function openDataDirectory(path: string): Promise<void> {
  const native = await invokeDesktop('devcard.shell.open_data_dir', { path });
  if (native !== null) return;
  if (navigator.clipboard) await navigator.clipboard.writeText(path);
}

export async function quitDesktop(): Promise<boolean> {
  const native = await invokeDesktop('devcard.app.quit');
  return native !== null;
}

export function showAbout(): Promise<unknown> {
  return invokeDesktop('devcard.app.about');
}

export function checkUpdates(): Promise<unknown> {
  return invokeDesktop('devcard.updates.check');
}
