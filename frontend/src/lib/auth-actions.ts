import { configureApi } from './api/client';
import { showLogin, openPassword, hasLocalToken, tryLocalSession } from './state/session.svelte';
import { toast } from './state/toast.svelte';

let restoring = false;

export function installAuthHooks(): void {
  configureApi({
    onUnauthorized: async (path) => {
      // 登录接口的 401 是密码错误；恢复过程自身的 401 也不能再次递归恢复。
      const isSessionEndpoint = ['/api/session/local', '/api/session/login',
        '/api/session/logout'].some((prefix) => path.startsWith(prefix));
      if (!restoring && !isSessionEndpoint && hasLocalToken()) {
        restoring = true;
        try {
          return await tryLocalSession();
        } finally {
          restoring = false;
        }
      }
      showLogin();
      return false;
    },
    onForcedPassword: () => openPassword(true),
    onServerError: (message) => toast(message, 'error'),
    onSuccess: () => undefined,
  });
}
