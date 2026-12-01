// web/js/native_io.js 的 Promise 封装回归：request_id 匹配、乱序结果、
// 用户取消、AbortSignal、超时、错误码透传，以及 Windows / macOS 两条传输路径。
//
// 运行：node --test web/tests/native_io_bridge.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';

let importSeq = 0;
async function loadBridge() {
  importSeq += 1;
  return import(`../js/native_io.js?case=${importSeq}`);
}

function tick() {
  return new Promise((resolve) => setTimeout(resolve, 0));
}

function installWinMock() {
  const calls = [];
  const listeners = [];
  globalThis.window = {
    __devcardNativeIo: true,
    chrome: {
      webview: {
        postMessage(message) {
          calls.push(message);
        },
        addEventListener(name, handler) {
          listeners.push(handler);
        },
      },
    },
  };
  return {
    calls,
    emit(frame) {
      for (const handler of listeners) handler({ data: frame });
    },
  };
}

function installMacMock() {
  const calls = [];
  globalThis.window = {
    __devcardNativeIo: true,
    webkit: {
      messageHandlers: {
        devcard: {
          postMessage(message) {
            calls.push(message);
          },
        },
      },
    },
  };
  return {
    calls,
    emit(frame) {
      globalThis.window.__devcardNativeResult(frame);
    },
  };
}

function cleanup() {
  delete globalThis.window;
}

test('Windows：openFile 按 request_id 回推结果并解析 payload', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const promise = bridge.openFile('Excel 文件', '*.xlsx');
    await tick();
    assert.equal(mock.calls.length, 1);
    const call = mock.calls[0];
    assert.equal(call.action, 'nativeIo');
    assert.equal(call.op, 'openFile');
    assert.deepEqual(call.payload, {
      filter_name: 'Excel 文件',
      filter_spec: '*.xlsx',
    });

    mock.emit({
      event: 'nativeIoResult',
      request_id: call.request_id,
      op: 'openFile',
      status: 'ok',
      code: 'ok',
      payload: { name: 'a.xlsx', base64: 'AQI=', size: 2 },
    });
    assert.deepEqual(await promise, { name: 'a.xlsx', base64: 'AQI=', size: 2 });
  } finally {
    cleanup();
  }
});

test('Windows：结果乱序到达时仍按 request_id 匹配各自 Promise', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const first = bridge.openFile('Excel', '*.xlsx');
    const second = bridge.saveFile('b.csv', 'AQI=');
    await tick();
    assert.equal(mock.calls.length, 2);
    const [openCall, saveCall] = mock.calls;
    assert.notEqual(openCall.request_id, saveCall.request_id);

    mock.emit({
      event: 'nativeIoResult',
      request_id: saveCall.request_id,
      op: 'saveFile',
      status: 'ok',
      code: 'ok',
      payload: { bytes: 2 },
    });
    assert.equal(await second, true);
    mock.emit({
      event: 'nativeIoResult',
      request_id: openCall.request_id,
      op: 'openFile',
      status: 'ok',
      code: 'ok',
      payload: { name: 'a.xlsx', base64: '', size: 0 },
    });
    assert.deepEqual(await first, { name: 'a.xlsx', base64: '', size: 0 });
  } finally {
    cleanup();
  }
});

test('错误帧保留原生错误码并 reject NativeIoError', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const promise = bridge.openFile('Excel', '*.xlsx');
    await tick();
    mock.emit({
      event: 'nativeIoResult',
      request_id: mock.calls[0].request_id,
      op: 'openFile',
      status: 'error',
      code: 'read_failed',
      message: '读取文件失败',
    });
    await assert.rejects(promise, (error) => {
      assert.equal(error.name, 'NativeIoError');
      assert.equal(error.code, 'read_failed');
      assert.equal(error.message, '读取文件失败');
      return true;
    });
  } finally {
    cleanup();
  }
});

test('错误码逐项透传：decode_failed / write_failed / file_too_large', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const codes = ['decode_failed', 'write_failed', 'file_too_large'];
    for (const code of codes) {
      const promise = bridge.saveFile('a.csv', 'AQI=');
      await tick();
      mock.emit({
        event: 'nativeIoResult',
        request_id: mock.calls[mock.calls.length - 1].request_id,
        op: 'saveFile',
        status: 'error',
        code,
      });
      await assert.rejects(promise, (error) => error.code === code);
    }
  } finally {
    cleanup();
  }
});

test('用户在原生对话框取消：openFile 返回 null，saveFile 返回 false', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const open = bridge.openFile('Excel', '*.xlsx');
    await tick();
    mock.emit({
      event: 'nativeIoResult',
      request_id: mock.calls[0].request_id,
      op: 'openFile',
      status: 'canceled',
      code: 'user_cancel',
    });
    assert.equal(await open, null);

    const save = bridge.saveFile('a.csv', 'AQI=');
    await tick();
    mock.emit({
      event: 'nativeIoResult',
      request_id: mock.calls[1].request_id,
      op: 'saveFile',
      status: 'canceled',
      code: 'user_cancel',
    });
    assert.equal(await save, false);
  } finally {
    cleanup();
  }
});

test('AbortSignal：立即 reject 并通知原生 cancel，迟到结果被忽略', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const controller = new AbortController();
    const promise = bridge.openFile('Excel', '*.xlsx', { signal: controller.signal });
    await tick();
    const requestId = mock.calls[0].request_id;
    controller.abort();
    await assert.rejects(promise, (error) => error.name === 'AbortError');
    assert.ok(
      mock.calls.some(
        (call) => call.action === 'cancelNativeIo' && call.request_id === requestId
      )
    );

    // 原生工作线程可能仍在跑；迟到结果不得再次改变 Promise 状态。
    mock.emit({
      event: 'nativeIoResult',
      request_id: requestId,
      op: 'openFile',
      status: 'ok',
      code: 'ok',
      payload: { name: 'late.xlsx', base64: '', size: 0 },
    });
  } finally {
    cleanup();
  }
});

test('超时：按 timeoutMs reject timeout 并发送 cancel', async () => {
  const mock = installWinMock();
  try {
    const bridge = await loadBridge();
    const promise = bridge.saveFile('a.csv', 'AQI=', { timeoutMs: 10 });
    await tick();
    const requestId = mock.calls[0].request_id;
    await assert.rejects(promise, (error) => {
      assert.equal(error.name, 'NativeIoError');
      assert.equal(error.code, 'timeout');
      return true;
    });
    assert.ok(
      mock.calls.some(
        (call) => call.action === 'cancelNativeIo' && call.request_id === requestId
      )
    );
  } finally {
    cleanup();
  }
});

test('macOS：postMessage 发起请求，__devcardNativeResult 回推结果', async () => {
  const mock = installMacMock();
  try {
    const bridge = await loadBridge();
    const promise = bridge.openFile('Excel', '*.xlsx');
    await tick();
    assert.equal(mock.calls.length, 1);
    assert.equal(mock.calls[0].action, 'nativeIo');
    assert.equal(mock.calls[0].op, 'openFile');
    mock.emit({
      event: 'nativeIoResult',
      request_id: mock.calls[0].request_id,
      op: 'openFile',
      status: 'ok',
      code: 'ok',
      payload: { name: 'm.xlsx', base64: 'AQI=', size: 2 },
    });
    assert.deepEqual(await promise, { name: 'm.xlsx', base64: 'AQI=', size: 2 });
  } finally {
    cleanup();
  }
});

test('没有新桥标记时明确 reject bridge_unavailable', async () => {
  globalThis.window = { __devcardShell: true };
  try {
    const bridge = await loadBridge();
    assert.equal(bridge.isNativeIoBridgeAvailable(), false);
    await assert.rejects(bridge.openFile('Excel', '*.xlsx'), (error) => {
      assert.equal(error.code, 'bridge_unavailable');
      return true;
    });
  } finally {
    cleanup();
  }
});
