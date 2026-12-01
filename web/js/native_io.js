/* 桌面壳 native_io 异步桥的前端 Promise 封装。
 *
 * 设计：
 *   - 每次调用生成唯一 request_id，原生结果帧必须带回同一个 ID；
 *   - Windows WebView2 与 macOS WKWebView 共用同一套帧与错误码逻辑：
 *       请求：{action:"nativeIo", request_id, op, payload}
 *       结果：{event:"nativeIoResult", request_id, op, status, code, ...}
 *   - 支持 AbortSignal 与可选 timeoutMs：前端先 reject 并停止等待，再通知原生作废；
 *   - 结果按 ID 匹配 pending，迟到帧直接丢弃，不会误改已结束的 Promise。
 *
 * 只有可能长时间等待的操作（整文件读写 + base64 编解码）走这条通道；
 * 窗口尺寸、状态查询、打开外链这类内存级触发仍保持同步/一次性消息。
 */

export class NativeIoError extends Error {
  constructor(code, message, detail) {
    super(message || '原生文件操作失败');
    this.name = 'NativeIoError';
    this.code = code || 'internal_error';
    this.detail = detail || null;
  }
}

const CODE_MESSAGES = {
  bridge_unavailable: '当前环境没有原生文件桥',
  invalid_request: '原生文件请求参数不合法',
  unknown_op: '未知的原生文件操作',
  read_failed: '读取文件失败',
  write_failed: '写入文件失败',
  decode_failed: '文件内容不是合法的 base64',
  encode_failed: 'base64 编码失败',
  file_too_large: '文件超过 100MB 上限',
  timeout: '原生文件操作超时',
  internal_error: '原生文件操作失败',
};

let installed = false;
let requestSeq = 0;
let requestPrefix = '';
const pending = new Map();

function currentWindow() {
  return typeof window === 'undefined' ? null : window;
}

function winWebview() {
  const w = currentWindow();
  if (!w || !w.chrome || !w.chrome.webview) return null;
  return w.chrome.webview;
}

function shellHandler() {
  const w = currentWindow();
  if (!w || !w.webkit || !w.webkit.messageHandlers) return null;
  return w.webkit.messageHandlers.devcard || null;
}

export function isNativeIoBridgeAvailable() {
  const w = currentWindow();
  if (!w || w.__devcardNativeIo !== true) return false;
  const webview = winWebview();
  if (webview && typeof webview.postMessage === 'function') return true;
  const handler = shellHandler();
  return !!(handler && typeof handler.postMessage === 'function');
}

function nextRequestId() {
  requestSeq += 1;
  if (!requestPrefix) {
    requestPrefix =
      'nio-' + Date.now().toString(36) + '-' + Math.random().toString(36).slice(2, 8);
  }
  return requestPrefix + '-' + requestSeq;
}

function normalizeFrame(data) {
  if (typeof data === 'string') {
    try {
      return JSON.parse(data);
    } catch (error) {
      return null;
    }
  }
  return data && typeof data === 'object' ? data : null;
}

function abortError() {
  const error = new Error('操作已取消');
  error.name = 'AbortError';
  error.code = 'aborted';
  return error;
}

function install() {
  if (installed) return;
  installed = true;
  const webview = winWebview();
  if (webview && typeof webview.addEventListener === 'function') {
    webview.addEventListener('message', (event) => handleFrame(normalizeFrame(event.data)));
  }
  const w = currentWindow();
  if (w) {
    // macOS 原生用 evaluateJavaScript 调这个函数；必须挂成全局。
    w.__devcardNativeResult = (frame) => handleFrame(normalizeFrame(frame));
  }
}

function settle(item) {
  pending.delete(item.id);
  if (item.timer !== null) {
    clearTimeout(item.timer);
    item.timer = null;
  }
  if (item.signal && item.onAbort) {
    item.signal.removeEventListener('abort', item.onAbort);
    item.onAbort = null;
  }
}

function frameError(frame) {
  const code = frame.code || 'internal_error';
  return new NativeIoError(
    code,
    frame.message || CODE_MESSAGES[code] || CODE_MESSAGES.internal_error,
    frame
  );
}

function handleFrame(frame) {
  if (!frame || frame.event !== 'nativeIoResult') return;
  const item = pending.get(frame.request_id);
  if (!item) return; // 超时 / 取消后的迟到结果：直接丢弃
  settle(item);
  if (frame.status === 'ok') {
    item.resolve(frame.payload || {});
    return;
  }
  if (frame.status === 'canceled') {
    // 用户在原生对话框点取消：不是错误，沿用旧语义返回 null / false。
    item.resolve(item.op === 'saveFile' ? false : null);
    return;
  }
  if (frame.code === 'canceled') {
    item.reject(abortError());
    return;
  }
  item.reject(frameError(frame));
}

function sendMessage(message) {
  const webview = winWebview();
  if (webview && typeof webview.postMessage === 'function') {
    webview.postMessage(message);
    return true;
  }
  const handler = shellHandler();
  if (handler && typeof handler.postMessage === 'function') {
    handler.postMessage(message);
    return true;
  }
  return false;
}

function cancelNative(requestId) {
  try {
    sendMessage({ action: 'cancelNativeIo', request_id: requestId });
  } catch (error) {
    /* 壳正在退出：忽略 */
  }
}

function request(op, payload, options) {
  install();
  if (!isNativeIoBridgeAvailable()) {
    return Promise.reject(
      new NativeIoError('bridge_unavailable', CODE_MESSAGES.bridge_unavailable)
    );
  }

  const requestId = nextRequestId();
  return new Promise((resolve, reject) => {
    const item = {
      id: requestId,
      op,
      resolve,
      reject,
      timer: null,
      signal: options && options.signal ? options.signal : null,
      onAbort: null,
    };
    pending.set(requestId, item);

    if (item.signal) {
      if (item.signal.aborted) {
        settle(item);
        reject(abortError());
        cancelNative(requestId);
        return;
      }
      item.onAbort = () => {
        if (!pending.has(requestId)) return;
        settle(item);
        reject(abortError());
        cancelNative(requestId);
      };
      item.signal.addEventListener('abort', item.onAbort, { once: true });
    }

    const timeoutMs = Number(options && options.timeoutMs) || 0;
    if (timeoutMs > 0) {
      item.timer = setTimeout(() => {
        if (!pending.has(requestId)) return;
        settle(item);
        reject(new NativeIoError('timeout', CODE_MESSAGES.timeout));
        cancelNative(requestId);
      }, timeoutMs);
    }

    try {
      const sent = sendMessage({
        action: 'nativeIo',
        request_id: requestId,
        op,
        payload,
      });
      if (!sent) {
        settle(item);
        reject(
          new NativeIoError('bridge_unavailable', CODE_MESSAGES.bridge_unavailable)
        );
      }
    } catch (error) {
      settle(item);
      reject(
        new NativeIoError(
          'internal_error',
          error && error.message ? error.message : CODE_MESSAGES.internal_error
        )
      );
    }
  });
}

/** 打开文件。用户取消时 resolve(null)；失败时 reject(NativeIoError)。 */
export function openFile(filterName, filterSpec, options = {}) {
  return request(
    'openFile',
    { filter_name: String(filterName || ''), filter_spec: String(filterSpec || '') },
    options
  ).then((payload) => {
    if (!payload || typeof payload !== 'object') return null;
    return {
      name: String(payload.name || ''),
      base64: String(payload.base64 || ''),
      size: Number(payload.size) || 0,
    };
  });
}

/** 保存 base64 内容。成功 resolve(true)，用户取消 resolve(false)，失败 reject。 */
export function saveFile(filename, base64, options = {}) {
  return request(
    'saveFile',
    { filename: String(filename || ''), base64: String(base64 || '') },
    options
  ).then((result) => result !== false);
}

/** 保存文本（UTF-8，不加 BOM；需要 BOM 的调用方自行拼在 text 里）。 */
export function saveTextFile(filename, text, options = {}) {
  return saveFile(filename, textToBase64(text), options);
}

export function base64ToBytes(base64) {
  const binary = atob(base64 || '');
  const bytes = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i += 1) bytes[i] = binary.charCodeAt(i);
  return bytes;
}

function bytesToBase64(bytes) {
  let binary = '';
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    binary += String.fromCharCode.apply(null, bytes.subarray(i, i + chunk));
  }
  return btoa(binary);
}

function textToBase64(text) {
  return bytesToBase64(new TextEncoder().encode(String(text == null ? '' : text)));
}
