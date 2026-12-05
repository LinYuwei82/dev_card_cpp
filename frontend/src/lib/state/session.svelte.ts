import { getJson, postJson } from '../api/client';
import type { Bootstrap, User, ViewName } from '../types';

interface SessionState {
  user: User | null;
  bootstrap: Bootstrap | null;
  ready: boolean;
  loginVisible: boolean;
  forcedPassword: boolean;
  passwordVisible: boolean;
  view: ViewName;
  busy: boolean;
}

const state = $state<SessionState>({
  user: null,
  bootstrap: null,
  ready: false,
  loginVisible: false,
  forcedPassword: false,
  passwordVisible: false,
  view: 'devices',
  busy: false,
});

export const session = {
  get user() { return state.user; },
  get bootstrap() { return state.bootstrap; },
  get ready() { return state.ready; },
  get loginVisible() { return state.loginVisible; },
  get forcedPassword() { return state.forcedPassword; },
  get passwordVisible() { return state.passwordVisible; },
  get view() { return state.view; },
  get busy() { return state.busy; },
  get isAdmin() { return state.user?.role === 'admin'; },
};

export function showLogin(): void {
  state.user = null;
  state.ready = true;
  state.loginVisible = true;
  state.passwordVisible = false;
}

export function openPassword(forced: boolean): void {
  state.forcedPassword = forced;
  state.passwordVisible = true;
}

export function closePassword(): void {
  if (!state.forcedPassword) state.passwordVisible = false;
}

export function setView(view: ViewName): void {
  state.view = view;
}

export async function applyBootstrap(data: Bootstrap): Promise<void> {
  state.bootstrap = data;
  state.user = data.user;
  state.ready = true;
  state.loginVisible = false;
  if (data.user.must_change_password) openPassword(true);
}

export async function loadBootstrap(): Promise<Bootstrap> {
  const data = await getJson<Bootstrap>('/api/bootstrap');
  await applyBootstrap(data);
  return data;
}

export function hasLocalToken(): boolean {
  const meta = document.querySelector('meta[name="devcard2-local-token"]');
  return !!meta?.getAttribute('content');
}

export async function tryLocalSession(): Promise<boolean> {
  const meta = document.querySelector('meta[name="devcard2-local-token"]');
  const token = meta?.getAttribute('content') ?? '';
  if (!token) {
    showLogin();
    return false;
  }
  try {
    await postJson('/api/session/local', { token });
    await loadBootstrap();
    return true;
  } catch {
    showLogin();
    return false;
  }
}

export async function login(username: string, password: string): Promise<void> {
  state.busy = true;
  try {
    await postJson('/api/session/login', { username, password });
    await loadBootstrap();
  } finally {
    state.busy = false;
  }
}

export async function logout(): Promise<void> {
  await postJson('/api/session/logout');
  showLogin();
}

export async function passwordChanged(): Promise<void> {
  state.passwordVisible = false;
  state.forcedPassword = false;
  if (state.user) state.user.must_change_password = false;
  await loadBootstrap();
}
