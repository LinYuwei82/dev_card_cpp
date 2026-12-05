import { chromium } from '@playwright/test';

const browser = await chromium.launch({ headless: true, channel: 'chromium' });
const page = await browser.newPage({ viewport: { width: 1440, height: 1000 } });
const base = process.env.DEVCARD_E2E_URL || 'http://127.0.0.1:18184';
const password = process.env.DEVCARD_E2E_PASSWORD || 'DevCard-E2E-2026!';
const errors = [];
page.on('pageerror', (e) => errors.push(e.message));
try {
  await page.goto(base);
  await page.getByLabel('用户名').fill('root');
  await page.getByLabel('密码', { exact: true }).fill(password);
  await page.getByRole('button', { name: '登录', exact: true }).click();
  await page.getByRole('heading', { name: '设备台账' }).waitFor();
  await page.getByRole('button', { name: '打印', exact: true }).click();
  await page.locator('.card').first().waitFor();
  await page.evaluate(() => document.fonts.ready);
  const metrics = await page.locator('.card').first().evaluate((card) => {
    const rect = (selector) => {
      const element = card.querySelector(selector);
      if (!element) throw new Error(`missing ${selector}`);
      const r = element.getBoundingClientRect();
      return { x: r.x, y: r.y, width: r.width, height: r.height };
    };
    return {
      card: { x: card.getBoundingClientRect().x, y: card.getBoundingClientRect().y,
              width: card.getBoundingClientRect().width, height: card.getBoundingClientRect().height },
      logo: rect('.card-logo img'),
      company: rect('.card-company'), title: rect('.card-title'),
      field: rect('.card-field'), fontSize: getComputedStyle(card).fontSize,
    };
  });
  const pxPerMm = 96 / 25.4;
  const widthMm = metrics.card.width / pxPerMm;
  const heightMm = metrics.card.height / pxPerMm;
  if (Math.abs(widthMm - 62) > 0.6 || Math.abs(heightMm - 65) > 0.6) {
    throw new Error(`card size ${widthMm}x${heightMm}mm`);
  }
  if (metrics.logo.width > 100 || metrics.logo.height > 100) {
    throw new Error(`logo unexpectedly large: ${JSON.stringify(metrics.logo)}`);
  }
  if (Math.abs(metrics.title.y - metrics.logo.y) < 5) {
    throw new Error('title overlaps logo/header');
  }
  await page.screenshot({ path: '/tmp/devcard2-print-fixed.png' });
  await page.emulateMedia({ media: 'print' });
  const printMetrics = await page.evaluate(() => ({
    sheets: document.querySelectorAll('.sheet').length,
    sidebar: getComputedStyle(document.querySelector('.sidebar')).display,
    toolbar: getComputedStyle(document.querySelector('.print-toolbar')).display,
    stage: getComputedStyle(document.querySelector('.print-stage')).display,
  }));
  if (printMetrics.sidebar !== 'none' || printMetrics.toolbar !== 'none') {
    throw new Error(`print chrome visible: ${JSON.stringify(printMetrics)}`);
  }
  await page.pdf({ path: '/tmp/devcard2-print.pdf', format: 'A4', printBackground: true });
  console.log(JSON.stringify({ metrics, widthMm, heightMm, printMetrics, errors }));
  if (errors.length) throw new Error(errors.join(' | '));
} finally {
  await browser.close();
}
