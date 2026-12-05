# DevCard 2.0 重构 - 产品需求文档

## Overview
- **Summary**: 在当前工作区把 DevCard 1.x 的原生 JavaScript 前端和旧桌面壳迁移为 Svelte 5 + TypeScript + Vite 与 Fenestra，保留 C++ core、SQLite、备份、Excel 和 `/api/*` 业务能力，并建立独立的 2.x 身份与更新链。
- **Purpose**: 在不牺牲设备台账、打印、备份和权限等既有行为的前提下，消除旧前端/壳的规模与维护问题；新仓待代码改造完成后另行创建。
- **Target Users**: 物业卡片管理人员、网络版/局域网用户、Windows x64 NSIS 与绿色版用户、macOS arm64 用户。

## Goals
- 用同一套 Svelte 前端覆盖浏览器、局域网和桌面 WebView。
- 用 Fenestra 替代 macOS/Windows 旧壳、About 和更新执行链。
- 保持既有 API 契约、打印版式、权限顺序、备份恢复和 Excel 行为。
- 切断 2.0 与 1.x 的数据、Cookie、配置、实例和更新身份，支持共存。
- 所有手写源码、测试、脚本和 Svelte 文件不超过 500 行；函数和类职责单一。
- 构建、CTest、前端检查、Python 测试和规模门禁可重复执行。

## Non-Goals
- 本轮不创建新 Git 仓、不修改 remote、不打 tag、不提交或推送、不签名、不公证、不上传、不发布。
- 不迁移或兼容 1.x 数据库、配置、备份、更新状态和旧更新协议。
- 不做视觉重设计、SvelteKit、服务端渲染、新路由库或重型 UI 组件库。
- 不发布 macOS Intel/Rosetta、Linux 或其他架构包。
- 不用浏览器打印成功替代 macOS/Windows 真机打印或安装更新验收。

## Background & Context
- 既定需求来自 `docs/重构方案-Fenestra-Svelte-Vite.md` v2.1；用户补充“新仓暂时不管，等改好之后再建新仓”。
- 当前代码基线为 1.4.7，存在 10 个超过 500 行的手写文件；旧前端约 3,300 行。
- 当前 macOS 已有构建目录，但本轮必须重新配置、构建和验证。Windows、交互桌面、真实打印机、签名公证和线上 feed 在当前 macOS 环境无法直接验证。
- 本机有 Fenestra 工作树可供调研；正式构建仍需固定可复现版本，不能长期依赖未固定的兄弟目录。

## Functional Requirements
- **FR-1**: 提供 Vite 开发、类型检查、单元测试、生产构建和通用资源嵌入；hash 资源、MIME、缓存、缺失 404 和 index 本地令牌注入正确。
- **FR-2**: 迁移登录、bootstrap、强制改密、修改密码、会话过期、权限菜单、退出、设备、用户、备份、设置、Logo、导入导出和打印全部保留动作。
- **FR-3**: 桌面端通过 Fenestra IPC 完成原生文件对话框/读写、打印/PDF、外链、数据目录、退出和 About；浏览器使用明确的能力降级。
- **FR-4**: 使用 `DEVCARD2_*` 环境变量、独立默认数据/配置、Cookie/存储键、实例标识和备份 application id；桌面 loopback 端口由实际绑定结果回读。
- **FR-5**: 使用 Fenestra 原生 `schema=1` 更新清单、验签、防重放、下载校验、ApplyStrategy 和 relaunch；macOS arm64、Windows NSIS、Windows 绿色版使用独立 product、feed 和状态。
- **FR-6**: 绿色版更新必须安全解压、校验布局、保护 EXE 旁 `data/`、处理运行中文件锁、失败回滚和 relaunch；无可行方案时不得宣称完成。
- **FR-7**: 删除旧前端、旧壳、Sparkle、旧 Windows 更新器及旧更新引擎的构建入口和死代码，不保留新旧 UI/壳/更新链运行开关。
- **FR-8**: 打印保留 12/6/1 张版式、筛选与选中 ID 快照、服务端上限、字体覆盖、就绪等待、取消和双平台原生路径。

## Non-Functional Requirements
- **NFR-1**: 所有手写文件物理行数 ≤500；新文件从首次提交起执行，存量文件登记基线且不得增长，保留项触碰时拆分，删除项销账，最终无豁免。
- **NFR-2**: 函数目标 ≤80 行、圈复杂度 ≤15；超过 120 行或圈复杂度 >20 阻断。类/模块目标 ≤200 行、≤10 个公开方法、≤5 个主要协作者，禁止跨域上帝类。
- **NFR-3**: TypeScript 严格检查；不得使用 `{@html}` 渲染未信任内容，不得出现未处理 Promise。
- **NFR-4**: 不放宽现有 CSP、Host、CSRF、权限和限流策略；不为 Vite 开发服务器新增令牌签发接口。
- **NFR-5**: 发布脚本和构建逻辑零私有凭据；测试密钥与正式密钥隔离，正式包不得关闭验签。
- **NFR-6**: 验证结论绑定命令、提交/工作区、平台和实际测试数；无法执行的平台记录 BLOCKED/NOT_RUN，不能以 L0/L1 冒充 L2/L3/L4。

## Constraints
- **Technical**: C++ core 可保持 C++20；Fenestra 壳按框架要求使用 C++23、CMake ≥3.28。Node LTS 版本由实际 Vite 版本确定并固定。
- **Business**: 保留 `/api/*` 路径、请求/响应字段、状态码、CSRF 和权限顺序；仅允许身份隔离所需的 Cookie/存储键变化。
- **Dependencies**: SQLite amalgamation、nlohmann/json、httplib、Fenestra 固定版本及 Svelte/npm 锁定依赖。
- **Scope**: 当前目录继续作为工作区；所有修改限定在仓库内，临时验证文件放在构建目录或系统临时目录。

## Assumptions
- 2.0 使用内部身份 `DevCard 2` / `devcard2`，bundle id、AppId、数据目录和 feed 路径在阶段 0 以代码常量固定；后续建新仓时可统一替换命名空间。
- 绿色版默认保留 EXE 旁 `data/`；NSIS 使用独立每用户数据根。
- 桌面端继续由 Fenestra 主进程在进程内运行 HTTP 服务，不新增常驻服务子进程。
- 用户“开始干活，直到完成”视为对既有方案和本实施计划的执行批准，不再重复等待审批；范围变化仍记录在本文件。

## Acceptance Criteria

### AC-1: 规模与职责门禁
- **Type**: `rule`
- **Given**: 仓库源码、测试、脚本和 Svelte 文件
- **When**: 运行 `python3 tools/verify/check_code_size.py`
- **Then**: 未登记超限为零、存量不超基线、删除项已销账；最终基线无超限记录，复杂度检查无阻断
- **Pass Condition**: 检查退出码为 0，且输出扫描文件数、基线数和违规数；无上帝函数/类评审阻断
- **Evidence**: 命令输出、基线 JSON、复杂度报告和独立代码评审

### AC-2: 独立身份与共存
- **Type**: `rule`
- **Given**: 旧 `DEVCARD_*` 环境变量、旧配置和 1.x 数据目录存在
- **When**: 启动 2.0 桌面/网络进程并检查配置、Cookie、端口、锁和备份元数据
- **Then**: 默认不读取旧数据；实际端口交给 WebView；同浏览器不串会话；旧备份在覆盖数据库前被拒绝
- **Pass Condition**: 自动化身份/配置/Cookie/备份测试通过；双实例交互项在对应平台留证或明确 BLOCKED
- **Evidence**: CTest、配置测试、HTTP 断言及 `docs/evidence/` 验收记录

### AC-3: 前端资源纵切面
- **Type**: `rule`
- **Given**: 已执行 `npm ci && npm run build`
- **When**: 分别以 `--web-dir` 和内嵌资源模式启动服务并请求页面及全部产物
- **Then**: 无 chunk 404、MIME 错误或刷新白屏；hash 资源长期缓存、index 不缓存；仅桌面 HTML 注入本地令牌
- **Pass Condition**: 前端检查/单测通过，C++ 资源测试通过，实际 HTML 引用全部可加载
- **Evidence**: npm 输出、CTest、HTTP 请求清单

### AC-4: 业务功能等价
- **Type**: `rubric`
- **Dimension**: 设备、用户、备份、设置和隐藏契约的行为完整性
- **Scale**: 1-5
- **Anchors**: 1 = 主要流程缺失或破坏 API；3 = 主要 CRUD 可用但部分边界遗漏；5 = 方案列出的筛选/分页/409/force/导入导出/权限/Logo/备份边界均有实现和测试
- **Pass Threshold**: >= 4，且不存在数据丢失、越权或备份不可恢复问题
- **Evidence**: API/action 对照表、Vitest、真实服务 E2E、CTest 和独立评审

### AC-5: 打印链路
- **Type**: `rule`
- **Given**: 固定脱敏种子与 12/6/1 张版式、多页、长文本、缺字、Logo 和选中快照样本
- **When**: 执行浏览器打印、PDF 导出和原生打印入口
- **Then**: 分页、截断、字体、图片和选中 ID 快照符合既有行为；就绪、取消和迟到回调有隔离
- **Pass Condition**: 自动文本/页数/尺寸检查通过，人工视觉无未解释差异；macOS/Windows 真机项分别记录实际结果
- **Evidence**: PDF 对比、前端测试、打印探针和真机证据或 BLOCKED 记录

### AC-6: Fenestra 壳与原生能力
- **Type**: `rule`
- **Given**: 固定 Fenestra 版本和新壳 target
- **When**: 在 macOS 构建并运行最小/正式壳，检查 IPC、文件、外链、About、退出和更新状态
- **Then**: 命令按域拆分、参数校验和错误码明确；About 与主界面共用更新状态；退出真正结束应用
- **Pass Condition**: macOS 可构建并通过可自动执行的壳层测试；Windows 交互项未执行时不得标记 PASS
- **Evidence**: 构建日志、IPC 测试、About/窗口测试及平台证据状态

### AC-7: 更新与发布产物
- **Type**: `rule`
- **Given**: 三个独立 product 的测试密钥、递增 semver 和 release_seq
- **When**: 执行清单验签、故障注入及 NSIS/绿色/macOS 更新策略测试
- **Then**: 三通道游标隔离，篡改/重放/降级被拒绝，下载大小和 SHA256 校验有效；真实安装/relaunch/数据保留按平台验收
- **Pass Condition**: 可自动运行的 Fenestra 适配与发布测试通过；真实平台更新未执行时 REL/UPD L2-L4 明确 BLOCKED
- **Evidence**: 测试输出、清单样本、产物布局检查、更新证据

### AC-8: 旧实现退场与工程可复现
- **Type**: `rule`
- **Given**: 完成新前端、壳和更新链接入
- **When**: 干净构建并扫描 target、脚本和产物
- **Then**: 旧前端/壳/Sparkle/旧更新引擎无构建入口、无旧 feed 或旧 action；README/部署/CI 与实际命令一致；Fenestra 固定版本可复现
- **Pass Condition**: 干净配置构建和全量测试通过，旧引用只存在于明确的历史文档或原仓对照说明
- **Evidence**: 干净构建日志、引用扫描、CI 配置和依赖固定信息

## Open Questions
- [x] 新仓位置与历史策略：用户决定改好后再建，本轮不处理。
- [ ] 正式 2.x 更新 URL、签名 key id、发布命名空间和新 bundle/AppId 的最终组织域名；不阻塞本地代码开发，发布前必须固定。
- [ ] Windows 交互桌面、真实打印机、Developer ID 签名/公证和生产更新演练环境；当前若不可用则登记 BLOCKED。
