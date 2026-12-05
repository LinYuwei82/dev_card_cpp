# 2026-12-05 NSIS 脚本与 ARCH 门禁实测

- 测试运行 ID：`20261205-nsis-arch`
- 仓库 HEAD：`857567f7aec286d7c280042af28b7f61962b86e9`（`main`，未提交工作区）
- 工作区保全：`refs/archive/devcard-workspace/20261205T044711Z-857567f7aec2/worktree`（提交 `284523b04b2fabae10cc4dfbfb4e45a42e4990f3`）
- 环境：macOS 15.8.3（24H241），arm64；`makensis v3.13`
- 执行范围：只做安装器编译级验证、脚本静态检查、ARCH 本地扫描；**没有在 Windows 上执行安装/卸载/静默覆盖**。

## 结论

| 项目 | 结果 | 说明 |
| --- | --- | --- |
| NSIS 脚本编译（L0） | PASS | `packaging/windows/devcard2.nsi` 在 macOS 编译成功，产物 3,846,455 字节，SHA256 `d1bfbecbeb350e04b3502d8e3d552139911419458ca9db1b11ee15427a592382` |
| 安装器结构 | PASS（静态） | 日志确认写入 `DevCard.exe`、`devcard-server.exe`、`VERSION.txt`、`fonts/*.ttf` 和 `uninstall.exe`；注册项为 `HKCU\...\Uninstall\DevCard2.YuweiLin`，DisplayName 为 `DevCard 2` |
| Windows 安装/卸载/静默覆盖（L2） | BLOCKED | 本机为 macOS 且无 Wine；未伪造执行结果。Windows 执行脚本已就绪：`packaging/windows/test_nsis_install.ps1` |
| ARCH-01A 行数/CI | PASS | CI `code-size` 任务首跑通过（run 47529592588）：248 文件、0 超限、0 错误，7 个单元测试通过；基线 0 项 |
| ARCH-01B 复杂度 | PASS | 本地 lint/check/test 通过；CI `frontend-lint`、`cpp-tidy` 首跑全绿（run 47528156855）。clang-tidy 采用 62 条存量基线棘轮，新增超阈值函数直接阻断 |
| ARCH-01C 人工职责评审 | BLOCKED | 只做了抽样：最大源文件 485 行；`shell/fenestra/update_service.cpp` 仍在持锁期间做同步网络 I/O。覆盖面和整改未完成 |

## NSIS 编译证据

- 负载来源：`dist/DevCard-1.4.7-win64-portable.zip`（**仅用于验证安装器机制，不是 2.0 发布产物**）
- 版本参数：`-DAPP_VERSION=1.4.7`（来自 `VERSION.txt`），脚本会拒绝缺少该参数
- 复现命令：

```sh
packaging/windows/build_nsis.sh /tmp/devcard-nsis/payload /tmp/devcard-nsis/out2
```

- 关键日志：

```
File: "DevCard.exe" 3225600 bytes
File: "VERSION.txt" 7 bytes
File: "devcard-server.exe" 2973184 bytes
File: "NotoSansSC-Bold.subset.ttf" 2278984 bytes
File: "NotoSansSC-Regular.subset.ttf" 2281488 bytes
WriteUninstaller: "$INSTDIR\uninstall.exe"
WriteRegStr: HKCU\...\Uninstall\DevCard2.YuweiLin\DisplayName=DevCard 2
```

- 产物：`/tmp/devcard-nsis/out2/DevCard2-1.4.7-setup.exe`（未入库，避免把 1.4.7 负载当作 2.0 交付物）

### 环境坑（已固化进脚本）

macOS 上 locale 不是 UTF-8 时，`makensis` 会把中文源文件判为 `Bad text encoding`；只加 `-INPUTCHARSET UTF8` 不够，必须同时设置 `LANG`/`LC_ALL`。`build_nsis.sh` 已固定这两个条件。

## 未执行项与原因

`packaging/windows/test_nsis_install.ps1` 覆盖：静默安装 → 文件/注册表断言 → 写数据标记 → 静默覆盖 → 版本/数据断言 → 静默卸载 → 数据保留断言，并输出 JSON。

未执行原因：当前主机无 Windows，也没有 Wine。该脚本必须在 Windows 交互桌面或 Windows VM 上运行；执行时不得启动应用，避免 1.x 负载写入真实数据。

## ARCH 实测明细

### ARCH-01A

```text
OK: 扫描 248 个文件，0 个超过 500 行，基线 0 项，错误 0 个
```

- `tools/verify/test_code_size.py`：7 个单元测试全部通过。
- CI 新增 `code-size` 任务（`check_code_size.py` + 单元测试），run `47529592588` 首跑绿。
- 发布前仍应使用 `--require-zero` 复核基线是否清零；当前基线本身为 0 项。

### ARCH-01B

首次实测：

```text
> eslint src --max-warnings=0
sh: eslint: command not found
EXIT=127
```

修复后：

```text
npm run lint   → 0 problems
npm run check  → svelte-check found 0 errors and 0 warnings
npm test       → 5 files / 29 tests passed
```

修复内容：

- 安装 `eslint@9`、`@eslint/js`、`typescript-eslint@8`、`eslint-plugin-svelte@3`、`globals`，新增 `frontend/eslint.config.js`（flat config，含 Svelte 5 + TS 解析）。
- 启用 `max-lines: 500`、`max-lines-per-function: 120`、`max-statements: 80`、`complexity: 20`，与方案 §3.5 的阻断阈值一致。
- 修复 9 个实际 lint 错误：
  - `print.svelte.ts`：`URLSearchParams`/`Set` → `SvelteURLSearchParams`/`SvelteSet`；
  - `system.svelte.ts`：`Set` → `SvelteSet`；
  - `DevicesPage.svelte`、`PrintCard.svelte`：each 块补 key；
  - `SystemSettings.svelte`：可编辑草稿保留 `$state + $effect`，对误报规则做带原因的单行豁免。

已完成：

- `.github/workflows/ci.yml` 新增 `frontend-lint` 任务（`npm ci` → `lint` → `check` → `test`），CI 首跑通过。
- 新增根目录 `.clang-tidy`（`readability-function-size`、`readability-function-cognitive-complexity`，阈值 120/80/20），并新增 `cpp-tidy` 任务实际执行。
- macOS runner 默认 Xcode 16.4 不暴露 `std::stop_token`；CI 已显式切换到 Xcode 26.x，macOS 构建通过。
- clang-tidy 存量 62 条记入 `tools/verify/tidy_baseline.json`，由 `tools/verify/tidy_gate.py` 做棘轮：新增违规失败，存量改善可销账。
- CI 首绿：<https://github.com/LinYuwei82/dev_card_cpp/actions/runs/47528156855>（run `47528156855`，PR #1）。

剩余：62 条存量复杂度问题属于 ARCH-01C/后续重构范围，不在 ARCH-01B 首绿中一次性清掉。

### ARCH-01C（抽样，不构成通过）

- 当前最大手写文件 485 行，未超过 500 行。
- `shell/fenestra/update_service.cpp`：约 120 行，`check_now()`/`start_download()` 在持锁期间做同步网络操作，会阻塞 About/状态查询；属于职责与并发边界问题，需在更新状态机改造中处理。
- 未完成对核心路由、DAO、Svelte stores、发布脚本的全量评审，因此记 `BLOCKED`。

## 工作区状态

- 备份时 `git status --porcelain` 为 244 条；本次新增 3 个文件（`devcard2.nsi`、`test_nsis_install.ps1`、`build_nsis.sh`），当前为 **252 条**。
- 期间观察到 `tools/verify/check_update_layering.py` 变为 ` D`，说明工作区仍可能被并行会话改动；本会话没有执行 `add`、`commit`、`reset`、`clean`、`checkout` 或清理。
- 结论：在并行会话提交或回退、HEAD 定账前，不做全量构建和新仓迁移。

## 下一步

1. 在 Windows VM 运行 `test_nsis_install.ps1`，至少覆盖同版本静默覆盖；有 2.0.0 与 2.0.1 两个包时补版本升级覆盖。
2. 用 2.0 真实 win64 负载重编译安装器，替换 1.4.7 机制测试负载。
3. ARCH-01A 已关闭；ARCH-01C 按 62 条 clang-tidy 基线逐项整改并更新基线。
4. 并行会话完成提交/回退后，再跑全量构建与 CTest。
