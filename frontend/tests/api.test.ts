import { beforeEach, describe, expect, it, vi } from 'vitest';
import { ApiError, configureApi, postJson, request } from '../src/lib/api/client';

const hooks = {
  onUnauthorized: vi.fn(),
  onForcedPassword: vi.fn(),
  onServerError: vi.fn(),
  onSuccess: vi.fn(),
};

beforeEach(() => {
  vi.stubGlobal('fetch', vi.fn());
  configureApi(hooks);
});

function response(status: number, body: unknown = {}): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json' },
  });
}

describe('API error contract', () => {
  it('adds CSRF marker and JSON content type, and counts successful requests', async () => {
    vi.mocked(fetch).mockResolvedValue(response(200, { ok: true }));
    await postJson('/api/session/local', { token: 'test-token' });
    const [, init] = vi.mocked(fetch).mock.calls[0]!;
    const headers = new Headers(init?.headers);
    expect(headers.get('X-Requested-With')).toBe('DevCard');
    expect(headers.get('Content-Type')).toBe('application/json');
    expect(hooks.onSuccess).toHaveBeenCalledOnce();
  });

  it('routes 401 to session expiry', async () => {
    vi.mocked(fetch).mockResolvedValue(response(401, { error: 'unauthorized' }));
    const failure = await request('/api/devices').catch((error: unknown) => error);
    expect(failure).toBeInstanceOf(ApiError);
    expect(failure).toMatchObject({ status: 401, unauthorized: true });
    expect(hooks.onUnauthorized).toHaveBeenCalledWith('/api/devices');
  });

  it('retries a business request once after desktop session recovery', async () => {
    hooks.onUnauthorized.mockResolvedValue(true);
    vi.mocked(fetch)
      .mockResolvedValueOnce(response(401, { error: 'unauthorized' }))
      .mockResolvedValueOnce(response(200, { ok: true }));
    const result = await request('/api/devices');
    expect(result.status).toBe(200);
    expect(fetch).toHaveBeenCalledTimes(2);
    expect(hooks.onUnauthorized).toHaveBeenCalledWith('/api/devices');
  });

  it('does not retry when desktop recovery fails', async () => {
    hooks.onUnauthorized.mockResolvedValue(false);
    vi.mocked(fetch).mockResolvedValue(response(401, { error: 'unauthorized' }));
    await expect(request('/api/devices')).rejects.toMatchObject({ status: 401 });
    expect(fetch).toHaveBeenCalledOnce();
  });

  it('distinguishes forced password change from ordinary 403', async () => {
    vi.mocked(fetch).mockResolvedValue(response(403, {
      error: 'must_change_password', message: '请先修改初始密码',
    }));
    const failure = await request('/api/devices').catch((error: unknown) => error) as ApiError;
    expect(failure.mustChangePassword).toBe(true);
    expect(failure.message).toBe('请先修改初始密码');
    expect(hooks.onForcedPassword).toHaveBeenCalledOnce();
    expect(hooks.onUnauthorized).not.toHaveBeenCalled();
  });

  it('routes server errors and normal conflicts without server-error toast', async () => {
    vi.mocked(fetch).mockResolvedValue(response(500, { message: '磁盘失败' }));
    await expect(request('/api/backups')).rejects.toMatchObject({ status: 500 });
    expect(hooks.onServerError).toHaveBeenCalledWith('磁盘失败');

    vi.mocked(fetch).mockResolvedValue(response(409, { error: 'conflict' }));
    const conflict = await request('/api/devices/1').catch((error: unknown) => error) as ApiError;
    expect(conflict.conflict).toBe(true);
    expect(hooks.onServerError).toHaveBeenCalledOnce();
  });

  it('wraps network failures and tolerates non-JSON error pages', async () => {
    vi.mocked(fetch).mockRejectedValue(new TypeError('Failed to fetch'));
    await expect(request('/api/health')).rejects.toMatchObject({
      status: 0, code: 'network_error', message: 'Failed to fetch',
    });
    vi.mocked(fetch).mockResolvedValue(new Response('Bad gateway', { status: 502 }));
    await expect(request('/api/devices')).rejects.toMatchObject({
      message: 'Bad gateway', code: 'http_error',
    });
  });
});
