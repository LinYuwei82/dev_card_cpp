export interface ToastMessage {
  text: string;
  kind: 'info' | 'error';
  id: number;
}

let current = $state<ToastMessage | null>(null);
let sequence = 0;
let timer: ReturnType<typeof setTimeout> | undefined;

export const toastState = {
  get current() { return current; },
};

export function toast(text: string, kind: 'info' | 'error' = 'info'): void {
  if (timer) clearTimeout(timer);
  current = { text, kind, id: ++sequence };
  timer = setTimeout(() => { current = null; }, 3600);
}

export function dismissToast(): void {
  if (timer) clearTimeout(timer);
  current = null;
}
