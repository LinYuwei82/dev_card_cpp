export class ApiError extends Error {
  readonly code: string;
  readonly status: number;
  readonly details: unknown;

  constructor(message: string, status = 0, code = 'network_error', details?: unknown) {
    super(message);
    this.name = 'ApiError';
    this.status = status;
    this.code = code;
    this.details = details;
  }

  get unauthorized(): boolean {
    return this.status === 401;
  }

  get mustChangePassword(): boolean {
    return this.status === 403 && this.code === 'must_change_password';
  }

  get conflict(): boolean {
    return this.status === 409 && this.code === 'conflict';
  }
}

export interface ApiHooks {
  // 返回 true 表示桌面本地会话已恢复，客户端可重试一次原请求。
  onUnauthorized: (path: string) => void | boolean | Promise<void | boolean>;
  onForcedPassword: () => void;
  onServerError: (message: string) => void;
  onSuccess: () => void;
}

let hooks: ApiHooks = {
  onUnauthorized: () => undefined,
  onForcedPassword: () => undefined,
  onServerError: () => undefined,
  onSuccess: () => undefined,
};

export function configureApi(next: ApiHooks): void {
  hooks = next;
}

function parseErrorBody(text: string): Record<string, unknown> {
  if (!text) return {};
  try {
    const value: unknown = JSON.parse(text);
    return value !== null && typeof value === 'object'
      ? value as Record<string, unknown>
      : { message: text };
  } catch {
    return { message: text };
  }
}

export async function request(path: string, init: RequestInit = {},
                              allowSessionRetry = true): Promise<Response> {
  const headers = new Headers(init.headers);
  headers.set('X-Requested-With', 'DevCard');
  if (init.body !== undefined && !(init.body instanceof Blob) &&
      !headers.has('Content-Type')) {
    headers.set('Content-Type', 'application/json');
  }
  let response: Response;
  try {
    response = await fetch(path, { ...init, headers });
  } catch (error) {
    throw new ApiError(error instanceof Error ? error.message : '无法连接本地服务');
  }
  if (response.ok) {
    hooks.onSuccess();
    return response;
  }

  const text = await response.text();
  const body = parseErrorBody(text);
  const message = typeof body.message === 'string' ? body.message : `请求失败（${response.status}）`;
  const code = typeof body.error === 'string' ? body.error : 'http_error';
  const failure = new ApiError(message, response.status, code, body);
  if (failure.unauthorized) {
    const recovered = await hooks.onUnauthorized(path);
    if (recovered === true && allowSessionRetry) {
      return request(path, init, false);
    }
  }
  if (failure.mustChangePassword) hooks.onForcedPassword();
  if (response.status >= 500) hooks.onServerError(message);
  throw failure;
}

export async function api<T>(method: string, path: string, body?: unknown): Promise<T> {
  const response = await request(path, {
    method,
    body: body === undefined ? undefined : JSON.stringify(body),
  });
  const text = await response.text();
  if (!text) return undefined as T;
  return JSON.parse(text) as T;
}

export function getJson<T>(path: string): Promise<T> {
  return api<T>('GET', path);
}

export function postJson<T>(path: string, body: unknown = {}): Promise<T> {
  return api<T>('POST', path, body);
}

export function putJson<T>(path: string, body: unknown): Promise<T> {
  return api<T>('PUT', path, body);
}

export async function upload<T>(path: string, body: Blob, contentType: string): Promise<T> {
  const response = await request(path, {
    method: 'POST',
    body,
    headers: { 'Content-Type': contentType },
  });
  return await response.json() as T;
}
