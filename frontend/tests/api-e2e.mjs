import assert from 'node:assert/strict';

const base = process.env.DEVCARD_E2E_URL || 'http://127.0.0.1:18184';
const password = process.env.DEVCARD_E2E_PASSWORD || 'DevCard-E2E-2026!';
const cookieJar = new Map();
let csrf = '';

async function api(path, { method = 'GET', body, expected = 200 } = {}) {
  const headers = { 'X-Requested-With': 'DevCard' };
  if (csrf) headers['X-CSRF-Token'] = csrf;
  if (body !== undefined) headers['Content-Type'] = 'application/json';
  const cookie = [...cookieJar].map(([k, v]) => `${k}=${v}`).join('; ');
  if (cookie) headers.Cookie = cookie;
  const response = await fetch(base + path, {
    method, headers, body: body === undefined ? undefined : JSON.stringify(body),
    redirect: 'manual',
  });
  const setCookie = response.headers.getSetCookie?.() || [];
  for (const value of setCookie) {
    const pair = value.split(';')[0];
    const index = pair.indexOf('=');
    if (index > 0) cookieJar.set(pair.slice(0, index), pair.slice(index + 1));
  }
  const text = await response.text();
  const data = text ? JSON.parse(text) : {};
  assert.equal(response.status, expected, `${method} ${path}: ${text}`);
  csrf = data.csrf_token || csrf;
  return data;
}

const suffix = Date.now().toString(36);
const input = (name) => ({
  dev_name: name, location: 'API 验收', control_range: '范围', phone: '13800000000',
});

await api('/api/session/login', {
  method: 'POST', body: { username: 'root', password },
});
console.log('PASS cookie login');

const created = await api('/api/devices', {
  method: 'POST', body: input(`API-${suffix}`), expected: 201,
});
const id = created.id;
assert.ok(id > 0);
const stale = { ...input(`API-${suffix}`), version: 1 };
await api(`/api/devices/${id}`, { method: 'PUT', body: stale });
await api(`/api/devices/${id}`, {
  method: 'PUT', body: { ...input(`conflict-${suffix}`), version: 1 }, expected: 409,
});
await api(`/api/devices/${id}/force`, {
  method: 'POST', body: { ...input(`forced-${suffix}`), version: 1 },
});
console.log('PASS optimistic lock 409 and admin force');

const backup = await api('/api/system/backup', { method: 'POST', expected: 201 });
assert.ok(backup.name.endsWith('.db'));
const backups = await api('/api/system/backups');
assert.ok(backups.items.some((item) => item.name === backup.name));
console.log('PASS SQLite snapshot backup');

// Restore invalid names must never escape the backup directory.
await api('/api/system/restore', {
  method: 'POST', body: { confirm: 'RESTORE', name: '../../etc/passwd' }, expected: 400,
});
console.log('PASS restore path traversal rejected');

await api('/api/session/logout', { method: 'POST' });
console.log('API_E2E_OK');
