import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

type EventHandler = (method: string, payload: string) => void;
let handlers: EventHandler[] = [];
let invoke = vi.fn();

beforeEach(() => {
  vi.resetModules();
  handlers = [];
  invoke = vi.fn();
  Object.defineProperty(window, '__fns', {
    configurable: true,
    value: {
      invoke,
      onEvent(handler: EventHandler) { handlers.push(handler); },
    },
  });
});

afterEach(() => {
  delete (window as unknown as { __fns?: unknown }).__fns;
  vi.restoreAllMocks();
});

describe('Fenestra adapter', () => {
  it('parses command JSON and matches two-argument event frames', async () => {
    const { invokeDesktop, onDesktopEvent } = await import('../src/lib/desktop');
    invoke.mockResolvedValue('{"request_id":"41"}');
    expect(await invokeDesktop('devcard.files.open_excel', {})).toEqual({ request_id: '41' });

    const received = vi.fn();
    onDesktopEvent('devcard.file.result', received);
    handlers[0]?.('other.topic', '{"ok":true}');
    handlers[0]?.('devcard.file.result', '{"request_id":"41","ok":true}');
    expect(received).toHaveBeenCalledOnce();
    expect(received).toHaveBeenCalledWith({ request_id: '41', ok: true });
  });

  it('resolves the matching file request only after its directed result event', async () => {
    const { requestFile } = await import('../src/lib/file-transfer');
    invoke.mockResolvedValue({ request_id: '7' });
    const pending = requestFile('devcard.files.open_excel', {});
    await new Promise((resolve) => setTimeout(resolve, 0));
    handlers[0]?.('devcard.file.result', JSON.stringify({
      request_id: '8', ok: true, content_base64: 'b3RoZXI=',
    }));
    handlers[0]?.('devcard.file.result', JSON.stringify({
      request_id: '7', ok: true, canceled: false, name: 'devices.xlsx',
      content_base64: 'aGVsbG8=',
    }));
    await expect(pending).resolves.toMatchObject({ request_id: '7', name: 'devices.xlsx' });
  });

  it('distinguishes browser mode from a canceled native file dialog', async () => {
    const { pickExcel } = await import('../src/lib/desktop');
    invoke.mockResolvedValue({ request_id: 'cancel-1' });
    const canceled = pickExcel();
    await new Promise((resolve) => setTimeout(resolve, 0));
    handlers[0]?.('devcard.file.result', JSON.stringify({
      request_id: 'cancel-1', ok: true, canceled: true,
    }));
    expect(await canceled).toBeNull();
    delete (window as unknown as { __fns?: unknown }).__fns;
    expect(await pickExcel()).toBeUndefined();
  });
});
