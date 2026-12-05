# DevCard 2.0 重构 - 实施计划

## Task 1: 规模门禁与契约盘点
- **Status**: `in_progress`
- **Priority**: high
- **Depends On**: None
- **Description**:
  - 新增纯标准库代码规模检查与存量基线，阻止未登记超限和基线增长。
  - 生成 API/action 对照，识别隐藏契约和旧更新删除范围。
- **Acceptance Criteria Addressed**: AC-1, AC-4
- **Test Requirements**:
  - `rule` TR-1.1: 构造临时超限/增长/销账样例时检查结果正确；真实仓库扫描输出 10 个初始基线项且退出码 0。
  - `rule` TR-1.2: API 清单覆盖所有 `/api/*` 路由及旧前端动作，标注保留、重写或删除。
  - `rubric` TR-1.3: 模块职责；scale 1-5；anchors 1=单脚本堆叠，3=可运行但职责混杂，5=扫描/判定/基线/CLI 独立且可测试；threshold >=4；evidence 代码与评审。

## Task 2: 2.x 身份与隔离基础
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 1
- **Description**:
  - 改用 `DEVCARD2_*`、独立配置/数据默认值、Cookie/存储键、实例标识和备份 application id。
  - 桌面服务支持绑定 loopback 端口 0 并回读实际端口；保持网络版配置能力。
- **Acceptance Criteria Addressed**: AC-2, AC-8
- **Test Requirements**:
  - `rule` TR-2.1: 旧环境变量不会覆盖 2.x 默认值，显式新变量和 CLI 优先级有测试。
  - `rule` TR-2.2: Cookie 名、备份身份和端口回读有自动化测试；旧备份恢复在写库前拒绝。

## Task 3: Svelte 工程与通用资源管线
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 1, Task 2
- **Description**:
  - 初始化 Svelte 5、TypeScript、Vite、ESLint/Vitest 和锁定依赖。
  - 将 CMake 资源嵌入、C++ 资源查询和 HTTP 路由改为通用 dist manifest。
  - 拆分资源测试，验证 MIME、缓存、哈希、缺失和路径安全。
- **Acceptance Criteria Addressed**: AC-1, AC-3, AC-8
- **Test Requirements**:
  - `rule` TR-3.1: `npm ci`、`npm run check`、`npm run build`、Vitest 通过。
  - `rule` TR-3.2: 内嵌和 `--web-dir` 模式均可加载 index 及全部构建产物；index 仅本地模式注入令牌。
  - `rule` TR-3.3: 资源篡改、截断、哈希不符、缺失和路径穿越测试有效，保留测试文件均 ≤500 行。

## Task 4: 应用骨架、会话和通用组件
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 3
- **Description**:
  - 实现 API client、错误分流、session store、登录/强制改密/修改密码、主框架、导航、Toast、对话框和按钮状态。
  - 接入桌面退出适配器，保留“退出应用而非仅注销”。
- **Acceptance Criteria Addressed**: AC-4, AC-6
- **Test Requirements**:
  - `rule` TR-4.1: 401、403 `must_change_password`、网络错误、CSRF 和会话过期分流有单元测试。
  - `rule` TR-4.2: 登录、bootstrap、强制改密、退出和权限菜单有真实 API 或组件测试。
  - `rubric` TR-4.3: 组件按容器/业务/展示/API/store 分离；threshold >=4。

## Task 5: 用户、备份与系统设置迁移
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 4
- **Description**:
  - 迁移用户 CRUD、密码重置、备份列表/创建/恢复、公司名、Logo、健康/schema、数据目录和外链。
  - 拆分 `test_core.cpp` 中对应用例与公共 fixture。
- **Acceptance Criteria Addressed**: AC-2, AC-4
- **Test Requirements**:
  - `rule` TR-5.1: 用户权限、重置密码、备份确认/恢复、公司名与 Logo 校验均有契约或服务测试。
  - `rule` TR-5.2: 旧备份拒绝和 2.x 备份恢复通过；相关拆分文件 ≤500 行。

## Task 6: 设备台账、导入导出与选择状态
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 4
- **Description**:
  - 迁移筛选、分页、跨页选择、CRUD、409/force、去重、导入报告、模板和导出。
  - 原生保存/打开通过 Fenestra 适配器，浏览器保留下载/上传。
- **Acceptance Criteria Addressed**: AC-4, AC-6
- **Test Requirements**:
  - `rule` TR-6.1: page 从 0 开始、20 条分页、删除末页回退、409 字段和 force 权限有测试。
  - `rule` TR-6.2: 跨页选择、全选/半选、筛选后选中快照和导入报告有组件/store 测试。
  - `rule` TR-6.3: 设备域 core 测试拆分完成且无 >500 行文件。

## Task 7: 打印前端与 PDF 对照
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 6
- **Description**:
  - 拆分卡片展示、打印页面、打印 store/API，保留 12/6/1 张版式和选中 ID 快照。
  - 等待 DOM、字体和图片就绪，接入原生打印/导出及测试就绪接口。
- **Acceptance Criteria Addressed**: AC-5
- **Test Requirements**:
  - `rule` TR-7.1: 打印 API limit、字体覆盖、快照不重新取交集和就绪条件有测试。
  - `rule` TR-7.2: 固定样本 PDF 文本/页数/尺寸对照通过；视觉和真机结果按实际平台记录。

## Task 8: Fenestra 壳与本地 IPC
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 3, Task 4
- **Description**:
  - 固定 Fenestra 版本接入，新增按 files/print/shell/about/update 分文件的命令注册。
  - 实现 loopback origin、实际端口、本地 token、fns-ipc、单实例、文件和窗口策略。
- **Acceptance Criteria Addressed**: AC-2, AC-6, AC-8
- **Test Requirements**:
  - `rule` TR-8.1: macOS 配置、编译和可自动执行测试通过；命令参数校验和错误码有测试。
  - `rule` TR-8.2: 依赖固定信息和本地覆盖机制可复现，不依赖未声明的浮动工作树。
  - `rubric` TR-8.3: 壳模块无上帝类，窗口/HTTP/文件/打印/更新职责分离；threshold >=4。

## Task 9: About 与统一更新状态
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 8
- **Description**:
  - 配置 Fenestra About 品牌、版本/build、诊断路径、链接和动作。
  - 实现唯一 UpdateService、semver 发现判定、三 product 配置、检查/下载/安装状态和 relaunch。
- **Acceptance Criteria Addressed**: AC-6, AC-7
- **Test Requirements**:
  - `rule` TR-9.1: 同 semver 高 release_seq 不提示新版，低 seq/降级/篡改被拒绝。
  - `rule` TR-9.2: About 与主界面共享状态；重复打开、关闭重开和动作接线有测试或明确平台阻塞记录。

## Task 10: 三平台更新策略与打包
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 9
- **Description**:
  - macOS App Bundle zip、Windows NSIS、绿色 zip 安全解压/数据保护/锁处理/回滚/relaunch。
  - 重写打包脚本、NSIS 配置和产物 guard，移除旧 Sparkle/v2 发布链。
- **Acceptance Criteria Addressed**: AC-7, AC-8
- **Test Requirements**:
  - `rule` TR-10.1: Zip Slip、顶层布局、EXE/版本校验、data 排除和恢复、哈希不符有自动化测试。
  - `rule` TR-10.2: 产物文件名、身份、签名配置入口和三 product/release_seq 校验一致；无私钥或凭据入库。
  - `rule` TR-10.3: Windows/macOS 真实安装更新与签名公证证据按环境执行；不可执行项标 BLOCKED，不伪报。

## Task 11: 删除旧实现并完成文档/CI
- **Status**: `pending`
- **Priority**: medium
- **Depends On**: Task 5, Task 6, Task 7, Task 10
- **Description**:
  - 删除旧 web、旧 shell、Sparkle、旧 updater、旧 update_engine/manifest 和旧测试入口。
  - 更新 CMake、presets、CI、README、部署文档、经验索引和验收状态。
- **Acceptance Criteria Addressed**: AC-1, AC-8
- **Test Requirements**:
  - `rule` TR-11.1: 干净构建、全量 CTest、npm、Python 和规模检查通过；基线清零。
  - `rule` TR-11.2: 2.0 产物扫描无旧 feed/action/Sparkle/旧更新协议；文档命令与实际 target 一致。

## Task 12: 全量验证与独立评审
- **Status**: `pending`
- **Priority**: high
- **Depends On**: Task 11
- **Description**:
  - 重新运行全部本地自动化，记录实际数量、提交/工作区、平台和未验证边界。
  - 独立评审需求覆盖、职责、安全和回归；修复所有可执行发现。
- **Acceptance Criteria Addressed**: AC-1–AC-8
- **Test Requirements**:
  - `rule` TR-12.1: 每条 rule 有命令/测试/产物证据，失败项已修复或明确归为外部阻塞。
  - `rubric` TR-12.2: 独立评审对功能等价、可维护性、安全性和证据可信度评分 >=4。
