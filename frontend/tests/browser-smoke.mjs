import { chromium } from '@playwright/test';
import { readFileSync } from 'node:fs';

const base = process.env.DEVCARD_E2E_URL || 'http://127.0.0.1:18183';
const passwordFile = process.env.DEVCARD_E2E_PASSWORD_FILE;
const initial = process.env.DEVCARD_E2E_INITIAL_PASSWORD || process.env.DEVCARD_E2E_PASSWORD || 'unused-after-first-run';
const password = process.env.DEVCARD_E2E_PASSWORD || 'DevCard-E2E-2026!';
let initialPassword = initial;
if (!initialPassword && passwordFile) {
  const text = readFileSync(passwordFile, 'utf8');
  initialPassword = text.match(/root：(\S+)/)?.[1];
}
if (!initialPassword) throw new Error('missing initial password');

const browser = await chromium.launch({ headless: true, channel: 'chromium' });
const page = await browser.newPage({ viewport: { width: 1440, height: 1000 } });
const errors = [];
page.on('pageerror', (error) => errors.push(error.message));
page.on('console', (message) => {
  if (message.type() === 'error') errors.push(message.text());
});
const runId = Date.now().toString(36);
const nameA = `E2E A ${runId}`;
const nameB = `E2E B ${runId}`;
const checks = [];
function ok(name, detail = '') {
  checks.push({ name, detail });
  console.log(`PASS ${name}${detail ? `: ${detail}` : ''}`);
}

try {
  await page.goto(base, { waitUntil: 'networkidle' });
  await page.getByRole('button', { name: '登录', exact: true }).waitFor();
  await page.getByLabel('用户名').fill('root');
  await page.getByLabel('密码', { exact: true }).fill(initialPassword);
  await page.getByRole('button', { name: '登录', exact: true }).click();

  const changeRequired = page.getByText('首次登录必须修改密码');
  const devicesHeading = page.getByRole('heading', { name: '设备台账' });
  await changeRequired.or(devicesHeading).first().waitFor();
  if (await changeRequired.isVisible()) {
    await page.getByLabel('新密码', { exact: true }).fill(password);
    await page.getByLabel('确认新密码').fill(password);
    await page.getByRole('button', { name: '更新密码' }).click();
    await devicesHeading.waitFor();
    ok('initial password change and session');
  } else {
    ok('existing password session');
  }

  await page.getByRole('button', { name: '新增设备', exact: true }).click();
  await page.getByLabel('设备名称').fill(nameA);
  await page.getByLabel('位置', { exact: true }).fill('测试楼栋 1');
  await page.getByLabel('控制范围').fill('E2E 范围');
  await page.getByLabel('维护电话').fill('13800000000');
  await page.getByRole('button', { name: '保存' }).click();
  await page.locator('tbody tr', { hasText: nameA }).waitFor();
  ok('device create');

  await page.getByRole('button', { name: '新增设备', exact: true }).click();
  await page.getByLabel('设备名称').fill(nameB);
  await page.getByLabel('位置', { exact: true }).fill('测试楼栋 2');
  await page.getByLabel('控制范围').fill('E2E 范围');
  await page.getByLabel('维护电话').fill('13800000000');
  await page.getByRole('button', { name: '保存' }).click();
  await page.locator('tbody tr', { hasText: nameB }).waitFor();
  ok('second device create');

  const row = page.locator('tr', { hasText: nameA });
  await row.getByRole('button', { name: '编辑' }).click();
  await page.getByLabel('位置', { exact: true }).fill('测试楼栋 1-改');
  await page.getByRole('button', { name: '保存' }).click();
  await row.getByText('测试楼栋 1-改', { exact: true }).waitFor();
  ok('device edit');

  await page.getByRole('button', { name: '打印', exact: true }).click();
  await page.getByRole('heading', { name: '卡片打印' }).waitFor();
  await page.locator('.card, .print-card').first().waitFor({ timeout: 15000 });
  const fontStatus = await page.locator('body').innerText();
  if (fontStatus.includes('字体加载失败')) throw new Error('font failed');
  ok('print cards and fonts', `${await page.locator('.card, .print-card').count()} cards`);
  await page.screenshot({ path: '/tmp/devcard2-e2e-print.png', fullPage: false });

  await page.getByRole('button', { name: '返回台账' }).click();
  await page.getByRole('button', { name: '用户与系统' }).click();
  await page.getByRole('heading', { name: '账号', exact: true }).waitFor();
  await page.getByRole('heading', { name: '打印设置', exact: true }).waitFor();
  await page.getByRole('heading', { name: '数据维护', exact: true }).waitFor();
  ok('users and system settings pages');

  await page.screenshot({ path: '/tmp/devcard2-e2e-system.png', fullPage: true });
  if (errors.length) throw new Error(`browser errors: ${errors.join(' | ')}`);
  console.log(`E2E_OK ${checks.length} checks`);
} catch (error) {
  await page.screenshot({ path: '/tmp/devcard2-e2e-failure.png', fullPage: true }).catch(() => {});
  console.error('E2E_FAIL', error.stack || error);
  console.error('PAGE_TEXT', (await page.locator('body').innerText().catch(() => '')).slice(0, 3000));
  process.exitCode = 1;
} finally {
  await browser.close();
}
