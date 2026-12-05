# DevCard 2.0：Fenestra + Svelte + Vite 独立新仓重构方案

> 版本：v2.2（2026-12-05 合并第二轮复核）。状态：待评审。1.x 体检基线为 `7ed8098`、1.4.7/build 22；2.0 目标版本从 **2.0.0** 开始，是没有存量用户的独立首版：重写前端、桌面壳和更新层，不继承 1.x 数据，不兼容旧更新协议。v2.2 增补同代多实例、网络版边界、在线备份恢复、性能预算、日志/崩溃脱敏和架构门禁拆分；其中标注“待决策/待冻结”的内容不是已确认产品承诺。
>
> **现状边界**：截至 2026-12-05，原仓 `main` HEAD 已变为 `857567f7aec286d7c280042af28b7f61962b86e9`，且工作区存在大规模未提交 2.0 实现。已完成独立归档保全，备份 ID 为 `20261205T044711Z-857567f7aec2`，完整工作树提交为 `284523b04b2fabae10cc4dfbfb4e45a42e4990f3`。本方案因此是目标架构、缺口清单和验收门禁，不表示这些现有实现已经构建、测试或验收通过；迁移新仓前不得用 1.x 基线快照覆盖或清理该工作区。Windows、真机、签名和真实更新用例仍未执行。

## 0. 决策摘要

**仓库决策：目标仍是复制/迁移到独立新仓，2.0.0 在新仓发布，原仓库继续维护 1.x；两仓各自更新，不建立持续双向合并或同步发版机制。但新仓创建/迁移时点需再次确认：后续记录中曾有“新仓暂时不管，等改好之后再建新仓”的决定。在用户明确确认前，不创建新仓、不修改任何 remote、不迁移或清理当前未提交工作区；已完成的保全快照可作为后续迁移来源。**

**产品决策：2.0 首版没有存量安装用户，因此不做 1.x→2.0 数据迁移、旧更新状态迁移、旧 feed/appcast 兼容或跨大版本自动升级。2.0 使用全新安装身份和独立数据目录，不主动读取、扫描或导入 1.x 数据库与备份。**

**技术路线：Svelte 5 + TypeScript + Vite 重写前端，Fenestra 重写桌面壳、About 和自动更新；保留经过验证的 C++ core、SQLite 基础能力、备份/Excel 实现和 HTTP API。不保留 legacy/New 双前端、双壳或双更新运行开关；原仓 1.x 只作为行为对照，不作为 2.0 的运行时回退。**

- `core / SQLite / 备份 / Excel`：保留可复用实现和 2.x 自身备份恢复；不承诺读取 1.x 数据库、配置或备份，不迁移旧更新状态。
- `server`、`/api/*`、会话、CSRF 与权限：保留；桌面端继续走 `127.0.0.1` 同源 HTTP，但使用新的实例/端口隔离策略。
- `web/`：由 Svelte 5 + TypeScript + Vite 整体替代，不保留旧页面运行分支；打印仍须独立验收。
- 桌面壳：Fenestra 是 2.0 唯一桌面壳；旧 macOS/Windows 壳、Sparkle 和旧 Windows 更新器不进入新产物。
- **About：直接使用 Fenestra AboutService/默认关于窗**，注入 2.0 品牌、版本/build、诊断路径、链接与更新状态；不另做 Svelte 关于页。
- **自动更新：直接使用 Fenestra 原生 `fns_updater` 清单/验签/状态、下载校验、`ApplyStrategy` 和 `relaunch`**；不移植 DevCard 旧 v2、灰度、强更、跳过窗口和 install ID 分桶。2.0.0 不是“永远不更新”，其后续 2.x 版本仍按新通道升级。
- 发布隔离：新仓建立自己的 2.x feed、签名密钥/key id、Release、CI 和上传路径；不向原仓 1.x feed/appcast 写任何 2.0 内容，也不要求旧客户端理解新清单。
- 安装与数据：使用新 AppId/bundle id、产品/EXE 内部名、数据目录、单实例锁和 loopback 端口策略；与 1.x 并存互不干扰，但不共享业务数据。
- **目标平台为 macOS arm64、Windows x64 NSIS 安装版和 Windows x64 绿色版。两种 Windows 形态都保留并分别验收；不发布 macOS Intel/Rosetta、Linux 或其他架构包。**
- 首要工程改动：通用化 Vite 资源嵌入与静态路由，并让 API 契约扫描识别 `.ts/.svelte`。
- 开工前先处理 3 条 `test_publish_release.py` 旧 tag 断言：仍适用的修正，只服务旧 v2/appcast 的随新协议替换，不得简单删除断言。
- 项目内长期经验库已建于 `experience-library/`；后续体检、迁移和验收结论同步更新其 `INDEX.md` 与 `projects/devcard/lessons.md`，细节进 `docs/`。

**实施原则：一次性替换，但按可验证顺序落地。** 不做长期双轨兼容，不通过开关在新旧 UI/壳之间切换；原仓 1.x 保留全部旧实现，供 PDF、截图和行为对照。新仓可以先保存基线，再删除旧 `web/`、旧壳和旧更新代码，避免把旧协议、旧资源和测试包袱带进 2.0。

**实施顺序（v2.1 调整，v2.2 增补当前工作区接管与决策门禁，不得倒置）：**

1. 保全并核对当前未提交实现，确认归属和迁移范围；经用户确认后创建/迁移或暂缓新仓，再固定新身份、版本/build/`release_seq`、Fenestra 固定版本、更新包形态、同代多实例/网络版边界和 CI/签名归属；
2. 先构建当前工作树并建立真实失败清单，再用最小 Fenestra 探针验证**打印与绿色更新**两个 go/no-go 风险，同时验证 NSIS、动态端口、本地登录、1.x 共存和 INST-01；
3. 打通 `Svelte → Vite build → 通用资源嵌入 → HTTP → 登录` 资源管线纵切面；
4. 重写应用骨架、设备、用户、设置等全部保留功能，再完成打印前端收口；
5. 产品化 Fenestra 唯一壳、About 和原生更新，删除旧壳/Sparkle/旧更新引擎；
6. 完成 NSIS + 绿色版、macOS arm64、真机打印、空库/备份和三类 2.x→2.x 更新的打包与全量验收；不发布其他架构。

**规模与可维护性硬规则：**手写源代码、测试、脚本和 Svelte 组件单文件不超过 500 行；不得出现上帝函数、上帝类。新代码从第一次提交即执行，存量超标文件按 §3.5 建立清单、禁止继续膨胀并在对应阶段拆分；确定删除的旧实现不做无效重构。

### 0.1 分叉基线与两仓边界（实施前硬门禁）

| 事项 | 新仓 DevCard 2.0 | 原仓 DevCard 1.x |
| --- | --- | --- |
| 源码来源 | 从原仓指定快照复制，建议以已核实的 `7ed8098` 为代码基线，并显式带入本轮方案、经验库和钩子改动 | 保持现有历史与工作，不接收 Fenestra/Svelte 全量重构 |
| 版本 | `VERSION.txt=2.0.0`（CMake `project(VERSION)` 需要数字版本，开发期也不用 `2.0.0-dev` 语义版本）；用 build、Git SHA 和 CI 标识区分开发产物 | 继续 1.x 版本，不因新仓改版本文件 |
| 数字 build | 由于 2.0 使用独立仓、独立 feed 且不接受 1.x 更新，可从 1 开始编号；若发布系统仍共享登记表，则沿用旧线最大值 +1。最终在阶段 0 固定，之后只增不减 | 继续原序列；两仓不得共用会互相判定“已发布最大值”的 tag/构建号检查 |
| Git 历史 | 二选一：保留 `.git` 后将 `origin` 改为新仓，或复制干净工作树后重新 `git init`；实施前确认新仓路径、名称和是否保留历史。`github` 等其他 remote 也要逐一检查，不能只看 `origin` | 不修改原仓 `origin`/`github`、tag、分支和发布配置 |
| 协作 | 独立 issue、PR、Release、CI 和权限；默认不持续 merge/cherry-pick 原仓改动 | 独立维护 1.x；如需把关键安全修复带到 2.0，只能逐案人工移植、测试并记录，不承诺双向同步 |
| 更新 | 直接使用 Fenestra 原生签名信封与 `schema=1` 清单，建立独立 2.x feed、密钥/key id 和 Release；不兼容旧 v2/appcast，不迁移旧更新状态 | 原 `/devcard/updates/...` 1.x feed 与 Sparkle appcast 保持不变，不列出 2.0 |
| 签名 | 使用新仓自己的清单签名密钥与发布权限；平台代码签名证书可按实际情况复用，但私钥不得复制进经验库、测试 VM 或聊天 | 原签名与发布流程不受影响 |
| 数据 | 全新数据库、配置和备份目录；不读取、不导入、不转换 1.x 数据。首版需验证空库初始化、初始管理员和 2.x 自身备份恢复 | 继续使用原数据结构；不需要为 2.0 增加兼容迁移 |
| 安装身份 | 使用新 AppId、macOS bundle id、安装目录、EXE/APP 产品名、数据目录、实例锁和端口配置，例如内部产品名 `DevCard 2` / `devcard2`；最终值在阶段 0 固定。NSIS 与绿色版共用 2.x 代际规则，更新状态按形态独立；同代锁、Cookie 和 WebView 存储按 §0.3 第 7 项冻结的单实例/多实例策略实现 | 保持原 AppId、bundle id、数据目录、端口和单实例语义 |
| 平台与安装包 | macOS arm64：签名/公证的 APP/DMG 及更新用 zip；Windows x64：NSIS 安装版 exe + 绿色 zip，二者均支持 Fenestra 更新。**不做 Intel/Rosetta 或其他架构** | 原支持范围不变，不在本方案中收缩或改写 |

分叉执行顺序：

1. 在原仓重新确认 HEAD、未提交改动和未跟踪文件，列出允许带入新仓的精确路径；`build*/`、`dist/`、测试数据库、日志、密钥、证书、客户资料和本机配置一律排除。若选择干净历史，连 `.git` 也不复制；若选择保留历史，使用克隆/迁移方式保留 `.git`，并在新仓改 remote。
2. 经确认后创建新仓路径并复制/迁移源码；逐一检查新仓 `origin`、`github` 等所有 remote，将其改为新命名空间或移除，原仓配置不动。
3. 新仓第一次构建前完成 `2.0.0`、build、产品名/链接（如需）、更新 URL、feed 路径、tag 规则和 CI 仓库归属的修改。
4. **首次创建 tag 或运行 release 工作流前**，确认旧发布工作流不会从新仓自动上传到 1.x 通道；必要时先禁用 release job 或改为手动，完成 dry-run/测试 feed 后再启用。
5. 在新仓重新执行体检，记录新的 HEAD 和包版本；原仓 `7ed8098` 的体检仅作为分叉前参考，不能替代新仓基线。
6. 将本节及后续实施状态保存在新仓 `docs/`；`experience-library/` 随源码复制，但索引中的源仓路径要按新仓实际位置复核。

**共存是首版验收项，不是后续扩展**：仅改显示名不足以隔离；必须同时改 Windows AppId/互斥体/快捷方式与卸载项、macOS bundle id/单实例查找、默认数据目录、配置文件路径、环境变量、会话 Cookie 名、数据库锁和 loopback 端口选择。若某个端口仍固定，必须证明 1.x 运行时 2.0 能选择其他可用端口并正确把实际端口交给 WebView，而不是连接到 1.x 服务。上述要求只证明跨代共存；同代多实例按 §0.3 第 7 项另做决策和验收。

### 0.2 版本、构建号与 release_seq 不是同一概念

| 值 | 来源/用途 | 规则 |
| --- | --- | --- |
| `VERSION.txt` | 三段 semver；Fenestra 用它判断是否降级，应用用 `info.version > current_version` 判断是否有新版 | `2.0.0` 起步；真实更新演练使用 `2.0.0 → 2.0.1`。RC 也写 `2.0.1`，不得写 `2.0.1-rc.1` |
| `DEVCARD_BUILD` | 编译期构建标记、EXE/APP 版本资源和 About 诊断 | 单调数字，可关联 CI run；不等于 `release_seq`，不得拿它代替清单序号 |
| `release_seq` | 每个 Fenestra product/feed 的防重放游标 | 各 product 独立单调递增；同 semver 只增加 seq 不应记为“发现新版本” |
| Git tag/Release | 源码与发布产物定位 | 阶段 0 固定格式；三形态同批发布可共享 semver/build 与 tag，独立发版时 tag 必须带形态或唯一构建号，避免碰撞 |

构建脚本中的 `-Build` 只传入构建号；`--release-seq` 由发布工具按 product/feed 生成和校验。两者可在某次发布取相同数值，但命令、manifest、测试断言和证据表必须分别记录。

### 0.3 独立身份的默认实现口径

以下为 v2.1 推荐默认值，第 7–10 项为 v2.2 增补建议；阶段 0 可调整，但必须形成书面决策并同步验收。`VERSION.txt` 在当前原仓工作区仍为 `1.4.7`，所以 §0.2 的 `2.0.0` 计划和本节的新身份不能视为已经全部落地：

1. **环境变量**：2.0 使用 `DEVCARD2_CONFIG`、`DEVCARD2_DATA_DIR`、`DEVCARD2_LISTEN`、`DEVCARD2_PORT`、`DEVCARD2_FONT_DIR` 等独立前缀；默认忽略旧 `DEVCARD_*`，不因继承旧环境而打开 1.x 数据。显式 `--config/--data-dir` 属于运维人员明确指定，可保留，但文档必须提示风险。网络版部署脚本和 systemd/launchd 示例同步改名。
2. **桌面进程模型**：继续由 Fenestra 主进程在进程内调用 `start_server()`，不新增常驻 `devcard-server.exe` 子进程；`devcard-server --server` 只用于独立网络/CLI 模式。更新辅助进程等待的是主进程 PID 和实际持有锁的线程/句柄；只有未来改为子进程模型，才允许等待所谓“服务子进程”。
3. **端口**：优先将服务启动改为绑定 `127.0.0.1:0` 后原子回读实际端口，再把该 origin 交给 WebView；不得采用“先探测空闲端口、关闭后再绑定”的竞态方案。Host 白名单已接受任意端口的回环主机，无需放宽到局域网 Host。
4. **安装形态**：不再通过 `unins000.exe` 或 `%LOCALAPPDATA%\Programs\DevCard` 猜测 NSIS/绿色版。由打包清单或启动参数显式提供 `distribution=nsis|green|dev`、update product 和 data mode；NSIS 使用新的每用户数据根，绿色版默认保留 EXE 旁 `data\`。
5. **备份身份**：新数据库设置独立 `application_id`（或等效备份元数据），恢复前同时校验应用身份、schema 和 SQLite 完整性。即使用户手动把 1.x 备份复制进 2.0 的 `backups/`，也必须明确拒绝且不得覆盖当前库；2.x 自身备份恢复保持可用。
6. **首启账号**：沿用现有随机生成 `root`、`安业物业` 两个账号及 `初始账号密码.txt`、全部改密后删除的机制，不新增无授权的首启管理员向导；新数据目录下重新生成随机密码并检查文件权限。
7. **同代多实例必须单独决策（v2.2）**：`devcard2_sid`、`devcard2.lock`、单一 SQLite 心跳和 `update-state.json` 只完成了 1.x/2.0 代际隔离，不能区分两个不同的 2.0 数据目录、NSIS 与绿色副本，也不能区分同一绿色包的两个副本。阶段 0 必须在以下两种口径中选择并写入部署文档；未选择前不得把“多实例安全”记为通过：
   - **推荐：同一台机器只允许一个活动的桌面 2.0 服务实例，但允许多个互不相干的网络版部署。** 桌面二次启动只激活已有窗口；不同数据目录也不能绕过单实例限制。网络版由运维明确指定配置、监听地址和数据目录，不受桌面 UI 单实例激活逻辑约束，但同一数据目录仍只允许一个服务进程。
   - **备选：允许多个桌面实例/副本并存。** 此时必须为每个稳定的数据根或安装实例派生独立 Cookie 名、WebView 数据目录、本地存储键、窗口激活标识、锁/心跳和更新状态。实例标识必须在首次创建数据目录后持久化且重启不变；不能使用每次启动随机生成的 `instance_id`，也不能只用 EXE 路径（绿色版移动目录后会改变身份）。Cookie 名需符合浏览器 token 字符限制，可使用 `devcard2_sid_<稳定短哈希>`，CSRF/本地存储同步隔离；仍须证明不同端口、同一主机名和路径下不会串会话。
   - 两种口径都不允许两个进程同时写同一个 SQLite 数据目录；端口=0 不是多写许可。更新期间还必须避免两个副本同时下载、替换同一程序目录或清理对方的 `.old/.new`。
8. **网络版不是桌面壳的附带启动参数（v2.2）**：保留独立 `devcard-server --server` 的目标，但阶段 0 必须冻结它是否作为正式独立服务器包发布、支持哪些 OS/架构、由谁安装和守护。首版建议至少提供 Windows x64 控制台/服务运行说明与 macOS/Linux 源码构建边界；若不提供某平台正式包，必须明确写“可自行构建、未验收”，不能从桌面三产物矩阵推断网络版也有同样发布承诺。
   - 网络版不注入桌面 local token、不加载 Fenestra IPC、不参与桌面 product 的自动更新；升级由运维停服、备份、替换独立 server 包并执行迁移。是否提供 Windows Service、systemd/launchd unit、反向代理和开机自启属于独立交付项，未实现就不得宣称支持。
   - 必须明确服务账户、数据目录/`assets/`/`backups/`/`sessions.json` 的写权限、防火墙和私有来源限制、配置优先级、允许的 Host、备份恢复/审计责任、日志轮转和升级回退。多客户端规模继续以现有 **5–20 客户端基本并发、未证明更大规模** 为边界，除非重新压测并修改承诺。
9. **性能预算先测量再冻结（v2.2）**：不在缺少 1.x 数据时编造统一毫秒数。阶段 0 在固定机器、固定脱敏种子、固定构建类型和冷/热启动条件下采集 1.x 基线；阶段 1 后每轮与基线比较。首版建议门禁为：首屏可交互时间、登录后 bootstrap、设备首页查询、打印数据准备和 PDF 导出的中位数不超过 1.x 基线的 **110%**，P95 不超过 **120%**（样本量和最小测量轮次在阶段 0 冻结；样本不足时只报告分布，不作统计通过结论）；若某指标受框架固有启动成本影响，需在阶段 0 给出绝对预算并经评审，不能只写“无明显退化”。同时记录安装包/更新包体积、内嵌资源大小、常驻内存、数据库大小和启动日志耗时；预算、样本量、轮次、冷启动定义和例外均写入验收报告。性能数据不是跨机器绝对承诺。
10. **诊断与隐私默认最小化（v2.2）**：日志、About 诊断复制、崩溃报告和证据包不得记录密码、会话 token、本地登录 token、Cookie、完整请求体、真实客户姓名/电话/地址/设备信息、Logo 内容或签名密钥。必须记录错误码、必要的状态机阶段、版本/build/product、端口来源、脱敏后的数据目录类别和可关联的错误 ID；文件路径、主机名、内网 IP、URL query、用户名和更新错误详情在输出前按统一规则脱敏。诊断包生成后应列出包含的文件并允许用户选择/查看；上传崩溃报告前需明确开关和隐私说明。测试证据同样遵守 §6.2，不得把真实客户资料放入 `docs/evidence/`。

## 1. 仓库调研与体检结论

### 1.1 已验证基线

体检对象为 [dev_card_cpp][devcard]，体检当时 `main` 与 `origin/main` 对齐，HEAD 为 `7ed8098`、工作区无源码改动；版本为 `1.4.7`，[BUILD.txt][build-txt] 为 `22`。后续方案、README、钩子和经验库改动属于未提交的文档/工具变更，不改变该代码基线的含义。

已实际执行并确认：

- macOS 全新配置、构建成功；CTest **7/7 通过**。
- 原生文件桥 Node 测试 **9/9 通过**。
- `test_guard`、`test_guard_manifest`、`test_release_tag`、`test_version_bump`、`test_release_layout`、`test_appcast`、`test_release_scripts`、`test_shared_sync` 通过。
- BOM、bootstrap、migrations、path helpers、update layering、version 六项仓库检查通过。
- [test_publish_release.py][test-publish-release] **3 条失败**：测试仍创建和断言 `v1.3.1+*`，当前发布脚本已使用 `devcard-v*`。这是发布测试与现规范脱节，不应通过放宽断言处理。
- 本轮未执行 Windows 构建、真机打印、安装升级、签名公证和自动更新验收。

### 1.2 当前架构的有利条件

- [core][core-dir] 已集中 DAO、迁移、备份、鉴权密码、设备/用户服务和 Excel；这些稳定业务能力可以复用。旧更新清单、UpdateEngine、Sparkle 和 Windows 更新执行器不属于保留范围。
- [server][server-dir] 提供真实 HTTP API、会话 Cookie、CSRF、Host 白名单、限流、静态资源、字体与打印数据接口。
- 桌面壳与浏览器共用同一套页面；macOS/Windows 原生动作通过有限的桥消息完成。
- 已有 API 契约、资源嵌入完整性、字体、迁移、原生 IPC 和发布门禁测试，适合作为重构安全网。
- 本机 [Fenestra][fenestra] 已有 Svelte 5 + Vite 模板和文件对话框、单实例、IPC、PDF/打印、关于页等能力；[Mote][mote] 的 C++23 接入、资源复制和打包函数可作参考，但不照搬其双 target/回退设计。

### 1.3 主要约束与风险

- 现有前端约 3,300 行原生 JavaScript，状态集中在可变对象和大量 DOM id 中；但业务域已按 `devices / users / session / settings / print / native_io` 拆分。
- 1.x 基线的 `cmake/embed_web.cmake` 只认识固定的 `index.html`、`styles.css`、`app.js` 和 `js/*.js`，并为这些文件生成源码哈希自检；Vite 的 hash 入口、CSS 和 chunk 不能直接被完整服务。该文件在当前未提交 2.0 工作区已删除/替换，此处保留为历史约束，不把旧路径当作现行实现链接。
- [routes_assets.cpp][routes-assets] 为固定路径注册路由，不是通用静态文件服务器。
- 本地桌面模式由首页注入 `devcard-local-token`，再调用 `/api/session/local` 自动登录；网络模式不得注入该令牌。
- 当前 CSP 为 `default-src 'self'; img-src 'self' data:; style-src 'self'`。如果直接改用 Fenestra `app://`，会改变 origin、Cookie、Host 校验、资源路径和本地登录语义。
- 打印不是普通页面：包含 A4 分页、字体覆盖、公司名宽度裁剪、Logo、选中 ID 快照、服务端截断上限、导出 PDF 和双平台直接打印。
- Fenestra 要求 CMake ≥3.28、C++23；DevCard 当前为 CMake ≥3.16、C++20。Mote 的做法是只把新壳 target 设为 C++23，不强制重编核心业务。
- Fenestra 仍在快速演进，不能直接跟随一个浮动的本地 `main`；必须固定经验证的提交，并先做打印和原生文件能力探针。
- Windows 新壳发布还涉及 `WebView2Loader.dll`、WebView2 Runtime、静态 CRT、EXE 版本资源、`release_seq`、NSIS 安装包和绿色包；旧 Inno 脚本只作原仓参考。

### 1.4 已确认的方案选择

- **保留桌面端 + 浏览器/局域网网络版双形态。**
- **保留 loopback HTTP 服务和现有 `/api/*` 契约。** CRUD 不改成 Fenestra IPC。
- **Svelte 5 + TypeScript + Vite。** 不引入新的重型 UI 组件库，不借机做视觉改版。
- Fenestra 替代窗口/WebView、About 和更新执行链；数据库、HTTP API、业务服务与 `/api/*` 不重写。
- About 使用 Fenestra 默认关于页，不另做 Svelte 关于页；如确需品牌定制，优先通过 `AboutBrand/AboutExtensions`，只有默认页无法满足时才实现自定义 `AboutPage`。
- 自动更新直接使用 Fenestra 原生 `fns_updater`：签名信封、`schema=1` 清单、防重放/防降级、下载与 SHA256/大小校验、`ApplyStrategy`、`relaunch`。不保留 DevCard v2、灰度、强更、跳过版本和 install ID 分桶。
- Fenestra 原生清单只有单个产物 URL，不包含多平台产物表；按“平台 + 安装形态”使用独立 manifest URL、不同 `product` 和发布目录，stable/beta 仅作渠道，不自行扩展多平台选包协议。
- 2.0 首版没有存量更新用户，但发布前必须完成一次真实的 2.x→2.x 签名更新演练；这是发布硬门禁。
- 2.0 是独立空库首版：不迁移 1.x 数据、配置、备份或更新状态；Windows 同时发布 NSIS 安装版与绿色版，macOS 仅 arm64。
- Fenestra `Version` 只接受 `major.minor.patch`。RC/测试包也使用三段数字版本，以递增 `release_seq`、构建标记和测试 feed 区分，不把 `2.0.0-rc.1` 写入原生清单。

## 2. 目标架构

```text
浏览器 / 局域网客户端
        │ HTTP + 现有会话/CSRF
        ▼
devcard2-server ──► devcard_core ──► 独立 SQLite / 备份 / Excel
        ▲
        │ 127.0.0.1，同源 HTTP
Fenestra WebView
        │
        ├─ Svelte 页面（生产：server 内嵌 Vite dist）
        └─ Fenestra IPC / 原生适配器
             ├─ 文件打开/保存、取消与进度
             ├─ 打印 / PDF 导出
             ├─ 打开数据目录 / 外链 / 退出
             ├─ about.open → Fenestra AboutService
             └─ 更新服务 → Fenestra fns_updater
                  ├─ 原生签名清单 / 防重放 / 防降级
                  ├─ 下载 / SHA256 / 大小校验
                  ├─ macOS App Bundle zip 策略
                  └─ Windows 选定的 ApplyStrategy
                       └─ relaunch（先释放本实例锁与继承句柄）
```

开发态：

```text
浏览器或 Fenestra ──► Vite Dev Server（同源 /）
                           │ proxy: /api、/fonts、/logo.jpg、/company-logo 等
                           ▼
                     devcard-server
```

关键架构决定：

1. 生产环境继续让 Fenestra 加载 `http://127.0.0.1:<port>/`，而不是第一阶段改成 `app://`。这样保留现有 Cookie、CSRF、Host 白名单、本地令牌和网络版行为。
2. Vite 只负责前端开发与构建；开发代理必须把 Host 改写为回环地址，避免被 DNS rebinding 防护拒绝。
3. 开发态可以使用普通账号登录；桌面自动登录必须在“服务端直接提供生产构建产物”的模式下单独验收。不要为 Vite 开发服务器新增不安全的令牌签发接口。
4. 原生 IPC 使用 Fenestra 的 Promise 请求、错误和 `AbortSignal` 取消语义；不保留旧 `native_io.js` 协议或第二套 request_id 状态机。浏览器网络版使用显式能力降级，不加载桌面桥。
5. Fenestra 模板中的 `window.__fns` 客户端需要页面显式加载，不能假设导航到 loopback HTTP 后会自动注入。新壳必须随前端提供与固定框架版本匹配的 `fns-ipc.js`（可在构建期从 `kIpcClientJs` 生成并校验哈希），生产环境作为同源脚本加载；`@fenestra-js/client` 只负责包装该全局桥。
6. 更新只有 Fenestra 一条链：应用只提供配置、平台 `ApplyStrategy`、UI 状态和 relaunch 接线。旧 `UpdateEngine`、v2 manifest profile、Sparkle、旧 Windows 下载/安装器和旧更新状态全部退出 2.0 构建与发布流程，不做双写或回退开关。
7. About 的 `update_status` 必须来自同一个更新服务，不允许关于窗、主界面和定时检查各自维护状态。About 动作 `checkUpdates` 与主界面“检查更新”调用同一入口；检查中、可用、失败和最近检查时间保持一致。
8. 新壳的 About 窗口由框架以 `app://localhost/__fenestra/about.html` 提供，与主窗口 loopback HTTP 是不同 origin。它只承载框架关于页及白名单 IPC，不因此改变主应用的同源策略。
9. **端口不是 Cookie 隔离边界**：`127.0.0.1:18080` 与 `127.0.0.1:<其他端口>` 的同名 `sid` Cookie 会被浏览器/WebView 按主机和路径共享。2.0 至少应对 `sid`、CSRF 及其他会话/本地存储键使用独立的 `devcard2_*` 前缀，或使用经证明完全隔离的 WebView 数据存储；同时使用独立配置和数据根。数据库文件名可保持 `devicedb.db`。动态端口只解决监听冲突，不解决会话串用。COEX-01 覆盖 1.x/2.0 桌面实例以及同一浏览器打开两代端口；同代两个 2.0 实例由 INST-01 按阶段 0 冻结的策略验收。
10. **`release_seq` 不是“发现新版本”的版本号**：当前 Fenestra `check_now()` 用它防重放，并拒绝更低 semver，但同 semver、更高 seq 也会返回清单。应用 `UpdateService` 必须再用 `info.version > current_version` 判断是否有可用更新，About 的 `has_update/available_version` 只能来自该结果。真实 A→B 演练使用递增 semver（如 `2.0.0 → 2.0.1`）并同时递增 `release_seq`。
11. **本地登录与进程内服务**：桌面首页仍由服务端注入一次性/进程级 `devcard-local-token`，再调用 `/api/session/local`；网络模式绝不注入。不得为 Vite 开发服务器增加令牌签发接口。端口由实际绑定结果决定，WebView、打印窗口、下载和外链策略都使用同一 origin。
12. **恢复不是单纯 SQL 拷贝**：备份校验、pre-restore、恢复事务、会话失效、心跳重写、审计记录和 `assets/` 处理必须有明确顺序与失败语义。恢复期间应阻止新的写请求并让在途写请求得到明确的可重试错误；不能让读连接、后续 API 或另一个进程看到“部分表已替换”的状态。是否重启服务/刷新 WebView 由同一恢复状态机决定。
13. **更新检查不能阻塞状态读取**：网络 I/O、下载和安装等待不得长期持有 `UpdateService` 状态互斥锁。状态与下载任务分离，使用快照、任务句柄/取消标志和序列化结果；About 查询必须始终可响应，重复手动检查和迟到回调不能推进错误状态。

## 3. 文件与模块改动范围

### 3.1 新增前端工程

- `frontend/package.json`、`package-lock.json`：固定 Svelte、Vite、TypeScript、`@sveltejs/vite-plugin-svelte`、`@fenestra-js/client` 及测试依赖。
- `frontend/vite.config.ts`：开发端口、`/api` 与资源代理、生产构建输出和 source map 策略。
- `frontend/svelte.config.js`、`frontend/tsconfig.json`：Svelte 5 与严格 TypeScript 检查。
- `frontend/index.html`：仅保留应用挂载点、favicon 和必要 meta；生产仍由服务端注入本地令牌。
- `frontend/src/main.ts`、`frontend/src/App.svelte`：应用入口、登录/主框架和三个视图切换。
- `frontend/src/lib/api/`：请求客户端、错误分流、下载/上传、API 类型。
- `frontend/src/lib/stores/` 或 `*.svelte.ts`：session、devices、users、settings、print 域状态。
- `frontend/src/lib/native/`：Fenestra IPC 适配器与浏览器能力降级，不保留旧桥协议。
- `frontend/src/components/`：按现有页面拆分设备、用户、设置、打印和通用对话框。
- `frontend/src/styles/`：第一阶段直接承接现有全局 CSS，避免视觉漂移；后续只在组件边界稳定后做局部整理。
- `frontend/public/`：从现有 `web/` 迁移 favicon、PWA 图标、og-image、manifest 等静态资源。

### 3.2 服务端资源管线

- [server/CMakeLists.txt][server-cmake]：增加 Node/npm 构建步骤、dist 路径和输入依赖；保留字体复制与版本注入。
- 资源嵌入器（1.x 路径 `cmake/embed_web.cmake`；当前工作区位置以重新扫描为准）：从固定五个文本资源升级为“遍历 Vite dist 的通用资源清单”，每项包含 URL、MIME、字节数、SHA256；继续遵守 MSVC 单字面量长度、UTF-8 边界和 LF 约束。
- [web_assets.h][web-assets-header]、[web_assets_check.cpp][web-assets-check]：提供通用资源查找与完整性校验；保留必要的 `index.html` 兼容接口。
- [routes_assets.cpp][routes-assets]：按清单精确注册或统一查找 `/assets/*`、图标和 manifest；对 hash 资源使用长期不可变缓存，对 `index.html` 使用 `no-store`。缺失 JS/CSS 必须返回 404，不能回退成 HTML。
- [server.cpp][server-cpp]：保留路由注册顺序、本地令牌注入、字体校验与启动自检；只调整资源描述和必要的静态查找。
- [security_handlers.cpp][security-handlers]：第一阶段原样保留 CSP 和安全闸门；不在 UI 迁移时顺带放宽或收紧安全策略。
- 字体不能随旧 `web/` 一起删除：将 `web/fonts/` 迁到独立的 `resources/fonts/`（或 `frontend/public/fonts/`），同步修改 `server/CMakeLists.txt` 的 `WEB_DIR/fonts`、字体清单依赖、`tools/package` 和运行时复制路径；两份子集字体及覆盖检查必须保留。

### 3.3 测试、功能清单与契约

- 阶段 0 从 `server/src/routes*.cpp`、旧 `web/js/*.js` 和原生 bridge 自动生成《API/action 对照表》，每项标记“保留/重写/删除/待确认”及对应 Svelte 组件和测试。不得只按三个主页面估算工作量。
- 隐藏契约必须逐项核对：每页 **12/6/1 张**三种打印版式；`?view=print` 与打印自动化入口；`/api/devices/options`；409 后的 `/force` 路径与权限；导入报告、模板下载和去重；公司名宽度计算；Logo 类型/大小/更新时间；备份恢复确认、用户重置、健康状态和 schema 展示。
- 旧 macOS 打印自检通过 URL 参数和全局 JS 钩子驱动。新前端必须提供**仅测试构建或仅回环测试会话可用**的稳定打印就绪/样本选择接口，禁止把任意脚本执行、路径读取或打印控制暴露到生产页面。
- 1.x 的 `tests/test_web_assets.cpp`、`tests/test_embed_web.cpp`：从固定文件名断言改为通用 manifest、字节数、哈希、MIME、缺失资源和路径穿越测试；当前工作区已拆分的测试文件按实际位置接管，不重新合并成大文件。
- [test_api_contract.cpp][test-api-contract]：前端扫描扩展到 `frontend/src/**/*.ts`、`*.svelte`、`*.js`，识别模板字符串中的 `/api/devices/${id}`，同时保留路由探测、认证顺序、强制改密和 409 响应断言。
- [test_publish_release.py][test-publish-release]：不再以旧 v2/appcast/Sparkle 规则作为 2.0 通过条件；保留并修正仍适用的 tag、版本、构建号和产物布局测试，删除或替换只验证旧更新协议的用例。
- 新增 `frontend` 单元/组件测试：API 错误分流、乐观锁冲突、跨页选择、表单校验、打印快照、原生桥取消。
- 增加少量真实服务 E2E：登录/强制改密、设备 CRUD、筛选分页、导入导出、备份恢复、打印入口；不追求每个按钮都自动化。

### 3.4 Fenestra 新壳与发布

- 新增 `shell/fenestra/`：`main`、Runtime 组装、命令注册、平台相关适配和资源/窗口配置；Fenestra 是唯一桌面 shell target。
- 参考 [Mote Fenestra CMake][mote-native-cmake] 的 C++23 接入、复制和打包方式，不照搬其新旧双 target 开关。1.x 的 `shell/mac/` 与 `shell/win/` 从 2.0 构建中移除；当前工作区已出现删除时，应核对是否仍有残留引用，而不是重复删除或假定删除完整。需要旧实现对照时从 `7ed8098` 或保全归档读取。
- [根 CMakeLists.txt][root-cmake]、[CMakePresets.json][cmake-presets]：设置唯一 Fenestra shell target；核心库可继续保持 C++20，新壳单独使用 C++23。CI 通过固定仓库 commit + 归档 SHA256（或子模块）获取 Fenestra，`FENESTRA_ROOT` 只作为本地覆盖，不得依赖未固定的兄弟工作树。
- 阶段 0 明确框架改动归属：优先将通用修复提交 Fenestra 上游并固定 commit；若必须临时维护 patch，放在 `patches/fenestra/` 并记录上游 issue/PR、适用版本和移除条件。不得在 DevCard 内长期复制一整套 Fenestra 源码。
- [tools/package][package-dir]、Windows 安装脚本：按新应用身份重写产物名、AppId、版本资源、数据目录、字体、WebView2Loader.dll 和更新包布局；移除 Sparkle、旧 manifest v2 与旧 Windows 更新器相关 guard。2.0 NSIS 脚本已落为 `packaging/windows/devcard2.nsi`；旧 `DevCard.iss` 仅作 1.x 对照，不再作为 2.0 打包入口。
- 新增 `shell/fenestra/about_config.*`：2.0 品牌、版本/build、版权、诊断路径、更新状态 provider 和“检查更新”动作；不实例化旧 `about_panel` / `about_dialog`。
- 新增 `shell/fenestra/update/`：只负责 `UpdateConfig`、`ReleaseStateStore` 路径、检查/下载/应用的单一 UI 状态、平台 `ApplyStrategy` 工厂和 relaunch；不实现灰度、强更、跳过或旧清单 profile。
- 删除或停用 `core/update_manifest.*`、`update_engine.*`、旧 `update_package.*` 中只服务旧更新协议的代码与测试；保留通用 HTTP/文件能力时需明确其新调用方，避免死代码。
- 用 Fenestra 的签名发布工具或新增轻量 `tools/release/gen_manifest.py` 生成其原生签名信封；私钥只在受控签名环境，仓库和经验库只保存公钥/key id。不再生成或双写旧 v2/appcast。
- [tools/package/package_macos.sh][package-macos]、[package_windows.ps1][package-windows]：产出与策略一致的实际更新资产。macOS 使用包含 `.app` 的 zip 配 `make_app_bundle_strategy()`；Windows 固定为 NSIS + 绿色版，NSIS 配置完整 `NsisOptions`，并实现 WebView2 缺失引导或明确的前置检查；绿色版使用增强/验证后的解压与目录替换策略，不沿用旧 Inno 更新参数。
- [test_webview2_clean_vm.ps1][webview2-clean-test]：增加证据目录、机器/会话信息 JSON 和 `-RequireInteractiveDesktop` 严格模式；区分 L1 进程存活与 L2 可见交互，不把跳过窗口/截图静默计为完整通过。
- 更新测试配置：为专用测试包提供构建期受控的 feed/公钥注入与 guard 隔离；正式包不得启用测试入口，也不得关闭验签。
- [ci.yml][ci-yml] 及 release 工作流：按所选 Vite 的最低要求固定 Node LTS 版本，执行 `npm ci`、前端构建、固定 Fenestra 版本拉取、新壳构建和测试；Windows 包检查 DLL 与静态运行库。CI 后台任务默认只记 L0/L1，L2/L4 由交互式 VM/实体机验收任务及证据汇总确认。
- [README.md][readme]、[部署文档.md][deployment-doc]：在命令和构建依赖真正变化后更新，不重写历史技术方案。
- [experience-library/INDEX.md][experience-index]：每个阶段结束追加经验与判据；`docs/` 保存完整验收报告，经验库只保留可复用结论和指针。
- 本方案当前的 DevCard 引用仍是本机绝对 `file:///Users/lin/Projects/dev_card_cpp/...` 链接；复制到新仓后必须统一替换为新仓根路径或 `docs/` 相对链接。Fenestra/Mote 的兄弟项目绝对引用只用于本机调研，实施时替换为固定版本的依赖说明或新仓有效路径。

### 3.5 文件规模、函数/类职责与模块化门禁

**硬限制：**所有新写或保留的手写 `.cpp/.cc/.cxx/.h/.hpp/.mm/.m/.js/.ts/.svelte/.py/.ps1/.sh` 文件，物理行数（含空行和注释）均不得超过 **500 行**。生成的嵌入资源、lockfile、第三方依赖、快照、测试夹具、PDF/图片、文档和构建产物不计入；但生成器本身是手写代码，必须受限。

**上帝函数/上帝类同样禁止，且不能用“文件未超 500 行”豁免：**

- 一个函数只完成一个明确抽象层级的职责；不得同时承担参数解析、权限判断、SQL/IO、协议转换、业务计算、UI 状态和错误映射。目标函数体不超过 80 行、圈复杂度不超过 15；超过 120 行或圈复杂度超过 20 视为阻断，必须拆分。嵌套超过 3 层、多个互不相关的修改原因也是明确信号。
- 一个类/模块只拥有一个业务或基础设施职责；不得同时管理窗口、HTTP 生命周期、数据库、更新、打印和文件 IO。目标不超过 200 行、10 个公开方法、5 个主要协作者；若职责跨多个域，即使行数很少也必须拆分。禁止用 `Manager`、`Service`、`Utils`、`State` 名义集中全部状态和分支。
- Svelte 组件按“页面容器 / 业务子组件 / 展示组件 / 域状态 / API / 原生适配器”拆分；页面容器负责编排，不把整张页面的表格、表单、打印和弹窗塞进一个 `.svelte`。store 按 session/devices/users/settings/print/update 分域。
- C++ 按路由、校验、服务、DAO、平台适配和更新策略拆 translation unit；Python 发布脚本按 manifest、版本/tag、上传、guard、CLI 拆模块；测试按业务域和 fixture 拆分，而不是把所有用例继续追加到一个大文件。

**实施与检查：**

1. 阶段 0 生成机器可读的 `tools/verify/code_size_baseline.json`，记录每个存量超限文件的当前行数、保留/删除处置、负责阶段和任务指针；CI 新增 `tools/verify/check_code_size.py`（纯标准库）和 `check_code_size` 作业。未登记的新超限文件直接失败；已登记文件不得超过基线行数。
2. 对确实将在阶段 7 删除的旧文件，可在删除前的短期迁移窗口标记 `remove`，只禁止新增行数和新依赖，不要求拆分；删除后同步移除基线记录。
3. 对会保留的超限文件标记 `split`，在触碰该文件的同一阶段拆分并更新基线，不能用“以后再说”。最终发布前基线中的超限记录必须为空，不允许永久豁免。
4. **ARCH-01 拆成三部分独立留证，不能用一个脚本结果替代全部架构验收（v2.2）**：
   - **ARCH-01A 行数与存量基线**：CI 必须实际调用 `tools/verify/check_code_size.py`，检查新文件 ≤500 行、存量不超基线、删除项销账，并上传/保存扫描结果。本地手动运行不等于 CI 已接入。
   - **ARCH-01B 函数/类复杂度**：TypeScript/Svelte 在 ESLint 中启用 `max-lines: 500`、`max-lines-per-function`、`max-statements`、`complexity` 等规则；C++ 接入 clang-tidy 的 `readability-function-size`、`readability-function-cognitive-complexity`（或等价检查）；Python 发布脚本由圈复杂度/函数规模检查与评审控制。阈值可在阶段 1 校准，但只能收紧，不能放宽 500 行或取消职责审查。工具无法覆盖的 Svelte store 职责、C++ 类协作者数量仍需人工检查。2026-12-05 已落为 `frontend/eslint.config.js`（500/120/80/20）并本地通过；CI 已接入 `frontend-lint`（`npm ci`→`lint`→`check`→`test`），待 GitHub 首跑；根目录 `.clang-tidy` 已配置，尚未执行。
   - **ARCH-01C 人工职责评审**：PR 自检必须回答文件是否 ≤500 行、函数是否单一抽象层级、类是否只有一个变化原因、是否可独立测试；评审需指出上帝函数/类、无意义拆分和跨域耦合，发现后即使测试通过也不得合并。验收报告记录评审样本和整改证据，而不是只写“已评审”。
5. 当前 500 行限制明确**不包含 Markdown 文档、lockfile、生成资源和测试夹具**；本方案即使超过 500 行也不属于超限代码。若后来要求所有文本（含方案/经验库）≤500 行，必须先修改适用范围并拆分文档，不能把现有代码扫描描述成“所有文件 ≤500 行”。

1.x 体检时原仓扫描（排除第三方、构建产物、经验库）有 **10 个超过 500 行的手写文件**，处置如下；该表是历史基线，不是 2026-12-05 当前工作区的实时结果：

| 文件 | 当前行数约 | 处置 |
| --- | ---: | --- |
| `tests/test_core.cpp` | 2226 | 按设备/用户/备份/设置等域拆为多个测试文件与公共 fixture；保留 |
| `tools/release/guard.py` | 1502 | 2.x 发布 guard 重写时拆为版本、产物、清单、密钥和 CLI 模块；旧 v2 部分删除 |
| `shell/win/updater_win.cpp` | 905 | 阶段 7 删除，不重构 |
| `tools/release/manifest_v2.py` | 811 | 随旧 v2 协议删除；Fenestra 生成器另行小模块实现 |
| `tests/test_web_assets.cpp` | 656 | 资源管线改造时按 manifest/MIME/完整性/路径安全拆分 |
| `tests/test_embed_web.cpp` | 612 | 随嵌入器重写拆分；保留的测试文件必须 ≤500 行 |
| `shell/win/save_file.cpp` | 611 | 随旧壳删除；若复用通用对话框代码，先抽为小的平台适配模块 |
| `web/js/devices.js` | 576 | 随旧前端删除；Svelte 设备域按组件/store/API 拆分，不照搬大文件 |
| `core/src/update_manifest.cpp` | 573 | 随旧 v2 更新实现删除 |
| `shell/mac/bridge.mm` | 561 | 随旧壳删除；Fenestra 命令按文件/打印/外壳/更新分注册模块 |

### 3.6 2026-12-05 未提交实现的接管清单

本节只记录静态复核与一次规模脚本结果，**不是完整代码审计或测试通过结论**。当前工作区已有大量 2.0 实现，后续不得按“全部从零开发”重复覆盖，也不得把“文件已存在”当作“功能已完成”。

| 领域 | 已观察到的现状 | 接管前必须关闭的缺口 |
| --- | --- | --- |
| 保全与归属 | HEAD 为 `857567f7...`；工作区含大量修改、删除和未跟踪文件。归档快照含 416 个文件，blob 哈希与临时索引校验一致，bundle 可用 | 迁移/提交前由用户确认这些改动的归属、新仓时点和精确纳入范围；不得清理、重置或把全部改动笼统记为本轮 agent 产出 |
| 代际身份 | `product_identity.h` 已有 `devcard2`、新 Cookie/配置/锁/AppId/bundle id/数据目录及 SQLite `application_id`；`runtime_env.cpp` 使用 `DEVCARD2_*`；`distribution.cpp` 区分 `dev/nsis/green`，NSIS 与绿色数据根不同 | 冻结最终值；补同代多实例决策、WebView 数据目录隔离和安装包实际身份验证。已有常量不证明运行时无串会话 |
| 端口与数据库 | 已有 `bind_to_any_port()`、实际端口回读、`ServerHandle::port()`；SQLite 使用 WAL、读写连接池、写锁超时和心跳 | 做并发恢复、会话失效、心跳接管、锁冲突和更新 relaunch 测试；不能仅凭 bind(0) 判定 COEX 或 DATA 通过 |
| 备份 | 恢复前校验 application id、表、schema 和 `integrity_check`；恢复事务复制 device/app_user/app_setting；路由随后重写心跳并清空会话 | 明确是否恢复 `audit_log`、`instance_heartbeat`、`schema_migration` 和 `assets/`；验证 WAL/读连接、ATTACH、事务失败、pre-restore 失败、恢复中并发请求及磁盘/IO 错误。当前“校验通过 + SQL 事务”不等于完整在线恢复验收 |
| 更新服务 | 已有 product 推导、状态文件、版本比较和下载入口；`check_now()`/`start_download()` 持有互斥锁执行同步操作；下载名统一 `.pkg`；`apply_downloaded()` 返回 `apply_strategy_not_configured` | 改为不阻塞状态查询的可取消异步状态机；按 NSIS `.exe`/绿色与 macOS `.zip` 正确命名和校验；接入对应 ApplyStrategy、绿色安全解压/数据保护/锁处理/回滚和 relaunch；验证状态文件原子性、并发检查和迟到回调 |
| Windows 打包 | 已新增 `packaging/windows/devcard2.nsi`、`build_nsis.sh`、`test_nsis_install.ps1`；macOS 用 1.4.7 绿色包作机制负载编译通过（产物约 3.7 MB，含 Exe/服务端/字体/卸载器）。旧 `DevCard.iss` 仍在，绿色 zip 布局和 guard 未完成 | Windows 实机执行静默安装/覆盖/卸载（NSIS-02）；用 2.0 真实负载重编译；补 WebView2 引导、版本资源、绿色 zip 数据排除和更新参数；不能把 1.4.7 编译结果当作 2.0 发布验收 |
| 架构门禁 | `tools/verify/check_code_size.py` 可运行，2026-12-05 本地扫描 246 个文件、0 超限、单元测试通过；`frontend/eslint.config.js` 已启用 Svelte 5 + TS，`npm ci`/`lint`/`check`/`test` 本地通过（29 个测试），CI 已新增 `frontend-lint`；`windows-build` 已删除失效的 1.x WebView2/Inno/web 打包步骤，`macos-build` 已导出编译数据库；根目录 `.clang-tidy` 已配置。仍缺 CI 首跑记录和 C++ clang-tidy 实际执行；ARCH-01A 仍 FAIL（规模检查未入 CI），01B 为 BLOCKED，01C 仅抽样 | 接入规模检查 CI、首跑前端 lint、执行并接入 clang-tidy、人工职责评审和整改证据；基线为空不代表无上帝函数/类，也不代表历史 10 个大文件已在所有路径完成拆分 |
| 构建与测试 | 已拆分部分 C++ 测试并新增前端/壳代码 | 在确认的提交和干净构建目录执行 macOS/Windows 构建、CTest、前端 check/test/build、Python 发布测试和资源/API 契约测试；本轮未取得这些结果前不得宣称“可运行”或“验收通过” |

接管顺序：先保全和确认归属 → 构建当前工作树并建立真实失败清单 → 按阶段 0/0.5 补齐决策与风险纵切 → 再决定哪些实现保留、修复或重写。不得为了让旧计划中的“阶段 7 删除”变成事实而直接删除尚未核对的新代码。

## 4. 依赖顺序与实施步骤

### 阶段 0：创建 2.0 独立仓、固定新身份与首版验收基线

0. **先完成 §0.1 分叉门禁和当前工作区接管**：确认新仓时点、路径/名称与历史策略，以及未提交 2.0 改动的归属和纳入范围；若决定暂缓建仓，可先在原仓当前工作树继续只读核对、构建和小范围修复，但不得修改 remote、创建发布 tag 或清理现场。迁移时使用已核验的归档快照或经确认的精确路径集合，不以 `7ed8098` 覆盖后续实现。
1. 设置 `VERSION.txt=2.0.0`、独立 `DEVCARD_BUILD` 策略和每 product 的 `release_seq` 规则，按 §0.2 分开记录；固定新 `product`（当前代码使用 `devcard2-macos-arm64`、`devcard2-win-nsis-x64`、`devcard2-win-green-x64`，最终值需冻结）、tag 规则、2.x 更新 URL、签名 key id、上传目标、Release 仓库和 CI 归属；删除 Sparkle/旧 Windows feed 的默认配置与发布入口，而不是只改 URL。
2. 按 §0.3 固定新安装/数据身份：Windows 新 AppId、卸载项、互斥体、默认安装目录、开始菜单/快捷方式和 `distribution` 标记；macOS 新 bundle id；新数据/日志根、配置文件名、`DEVCARD2_*` 环境变量、Cookie/存储键、备份 application id、实例锁和端口=0 回读方案。**绿色版默认保留 EXE 旁 `data\` 与整目录拷贝能力**；若经确认改为程序目录外数据，必须同步修改 §6.3/§6.5 和 COEX/DATA 用例。
3. **冻结同代多实例策略**：在 §0.3 第 7 项中选择“单桌面实例”或“多实例稳定身份隔离”，明确不同数据根、NSIS/绿色副本、同一绿色副本二次启动及网络版的行为；据此确定 Cookie/WebView 数据目录/锁/state 的实现和 INST-01 用例。
4. **冻结网络版交付边界**：按 §0.3 第 8 项明确独立 server 包、OS/架构、服务守护、账户权限、配置/Host/防火墙、升级责任和支持并发；若首版不做 Windows Service 或类 Unix 服务单元，在部署文档和完成定义中明确排除。
5. 固定分发矩阵：macOS arm64 APP/DMG + 更新 zip；Windows x64 **NSIS + 绿色版**。三形态使用不同 product、manifest URL 和独立 `ReleaseStateStore`；stable/beta 只是 product 内渠道。同批发布可共享 semver/build/tag，但 release_seq 分别递增；独立发版时 tag 带形态或唯一 build。
6. 在原仓 1.x 上用规范化、脱敏种子生成截图、PDF 和性能对照基线；不要复制 1.x 真实数据库到 2.0。2.0 使用自己的空库和种子，通过测试夹具/API 装入相同业务样本；首启保留现有随机账号密码文件机制。性能基线按 §0.3 第 9 项记录机器、样本、冷/热启动和统计口径。
7. 从路由、旧 JS 和当前 Svelte 调用生成 §3.3 的 API/action 对照表；旧更新 action 不进入新契约。先构建并测试当前接管工作树，记录真实失败；运行 core、API、打印、备份等测试。仍适用的发布测试先修复，只服务旧 v2/appcast 的用例由 2.x 新断言替换，不得简单删除。
8. 固定 Fenestra 仓库 commit、归档 SHA256/子模块和 patch 归属；核对并完善代码规模基线与检查脚本，**将规模、复杂度和职责评审分别纳入 CI/PR**，确保新增文件从开始就 ≤500 行。新仓重新启用 `.githooks`、运行经验库脱敏钩子自测，并检查 `core.hooksPath` 等本地配置。
9. 冻结备份恢复合同和诊断规则：明确数据库表、会话/心跳、`assets/`、审计日志是否随恢复变化，恢复期间的请求屏蔽/排空/失败语义，以及日志和崩溃报告脱敏字段；据此补 DATA-03、PRIV-01 测试。

**完成条件**：当前工作区已有可复现的构建/测试基线，新仓 remote/CI/feed/key 不会误发原 1.x（若尚未建仓，则明确为待执行且不得发布）；`2.0.0`、build/release_seq、新身份和三产物配置固定；同代多实例与网络版边界有书面决策；旧 `DEVCARD_*` 环境不会打开 1.x 数据；空库建库、随机初始账号/强制改密可重复；API/action 清单和超限文件处置基线建立；规范化截图/PDF、性能基线、备份合同和脱敏规则可复现。

**平台基线门禁**：按 §6.7 在 Windows 交互 VM/实体机取得 NSIS 与绿色版的安装、核心流程、打印和 1.x 对照证据，macOS arm64 留存对照证据。暂时没有环境的项目标 `BLOCKED` 并登记缺口；阶段 0.5 的 Windows 探针开始前必须取得交互桌面，阶段 6 发布前必须关闭所有阻断项。

### 阶段 0.5：Fenestra 风险纵切（go/no-go，先于前端全量重写）

用不依赖完整业务 UI 的最小壳验证最高风险，不为探针保留第二套正式壳：

1. 固定 CMake/C++23 接入，macOS/Windows 可编译；Windows 确认 `WebView2Loader.dll`、WebView2 引导/检测和静态 CRT。
2. 启动进程内 HTTP 服务，验证端口=0 回读、实际 origin、本地 token、新 Cookie 名、CSRF 和会话持久性；与运行中的 1.x 在桌面和同一浏览器中均不串会话。
3. 验证主线程文件对话框、Worker 文件 IO、取消和中文路径；验证 `eval_with_result`、导航/新窗口/外链策略和匹配版本的 `fns-ipc.js`。
4. **打印 go/no-go**：用最小 HTML/测试卡片验证 `eval_with_result`、直接打印、系统打印面板、PDF 导出、打印就绪、取消和回调隔离；在 macOS arm64 与 Windows 交互桌面留存 PDF/截图。确认能否取得打印完成/失败状态，不能只验证 `window.print()` 被调用。
5. **绿色更新 go/no-go**：完成 zip 安全解压、布局/EXE 校验、下载哈希、`data\` 保留、运行中文件锁探测、替换/回滚和 relaunch 的最小闭环。若进程内无法替换，验证外部辅助进程方案；辅助进程必须 ≤500 行、职责单一、随包签名。
6. 用独立测试 product 验证 NSIS A→B、macOS App Bundle zip、三通道 release_seq 隔离、版本比较和 relaunch；About 只做最小接入，完整品牌在阶段 5 完成。
7. 记录框架缺口、上游 patch、工作量和未解决项。打印或绿色数据安全/回滚没有可行方案时，暂停页面全量迁移并先修 Fenestra/适配；不得把风险推迟到阶段 5。

**完成条件**：WIN-02/03 关键探针、COEX-01、PRINT-04、UPD-02/03/05 的探针部分有证据；打印和绿色更新不存在未评估的阻断。此阶段允许测试构建使用临时页面，但不设置新旧 UI 运行开关。

### 阶段 1：打通 Vite → CMake → HTTP 的最小纵切面

1. 初始化 Svelte 5 + TS 工程，配置 `npm run dev`、`npm run build`、`npm run check` 和锁文件。
2. Vite 代理 `/api`、`/fonts`、`/logo.jpg`、`/company-logo`、图标和 manifest；`changeOrigin` 仅用于开发代理。
3. 实现 API client、会话类型、登录页和 bootstrap 流程，先不迁移业务页面。
4. 改造资源嵌入器为通用 manifest，并让 `devcard-server --web-dir <dist>` 与内嵌 dist 两种模式都能工作。
5. 保证 `index.html` 的 `</head>` 前仍注入本地令牌，网络模式不注入；哈希资源缓存和 MIME 正确。
6. 更新资源相关 C++ 测试与 API 字面量扫描路径；同步把 `test_web_assets.cpp`、`test_embed_web.cpp` 按 manifest、完整性、MIME/缓存和路径安全拆成 ≤500 行的测试文件。

**完成条件**：

- `npm ci && npm run build` 后，macOS/Windows 均可构建并通过 CTest。
- 浏览器可登录新页面；桌面生产模式可凭本地令牌自动登录。
- 不存在 Vite chunk 404、CSS 丢失、MIME 错误或刷新后白屏。
- 网络版首页和静态图标正常，且 HTML 中无本地令牌。
- 资源嵌入器继续能拦截截断、哈希不符和 CR/LF 问题。

### 阶段 2：建立应用骨架与通用状态

1. 迁移主框架、顶栏、状态栏、导航、登录/强制改密、修改密码、退出和 401/403 分流。
2. 保留“桌面壳退出是退出应用，不是注销”的特殊分支，并用原生适配器明确实现。
3. 实现通用对话框、Toast、表单错误、确认框、按钮 busy 状态和 Escape 行为。
4. 将设备、用户、打印状态按域拆分；不要把所有状态放进一个全局 store。
5. 为 API client 与认证分流补 Vitest；保留现有页面的可访问名称、焦点顺序和键盘操作。

**完成条件**：登录、bootstrap、强制改密、退出、会话过期和权限菜单与旧版一致；TypeScript 严格检查通过。

### 阶段 3：按风险从低到高迁移业务页面

1. **用户与备份**：用户列表、新增/编辑/重置/删除、角色权限、备份列表、立即备份、恢复备份、打开数据目录、公司名与 Logo。恢复入口按阶段 0 冻结的合同展示将回滚的范围（设备/账号/设置/审计/图标）、备份后写入会丢失、所有客户端需重新登录等提示；前端不得在请求未完成时提前显示成功或允许再次提交。
2. **设备台账**：筛选、分页、跨页选择、全选/半选、新增/编辑/删除、409 冲突、去重、导入、导出、模板下载。
3. **打印预览**：最后迁移，单独执行第 4 阶段。
4. 按设备、用户、备份、设置等域拆分 2226 行的 `test_core.cpp` 与公共 fixture；修改对应业务时同步完成，不继续向该文件追加用例。

设备迁移必须保留：

- `page` 从 0 开始、`PAGE_SIZE=20`、删除末页最后一条后的回退查询；
- `version` 乐观锁和 409 的 `current/current_version/fields/updated_by`；
- 跨页 `selectedIds` 与“打印选中”数量；
- 管理员隐藏去重和用户管理的规则；
- 导入/导出失败、401 和原生保存对话框取消的处理。

**完成条件**：每类操作均与阶段 0 的行为清单一致；网络浏览器下载和桌面原生保存两条路径都通过。

### 阶段 4：打印链路专项收口

1. 将卡片渲染拆成无业务副作用的 Svelte 组件，固定 A4 毫米尺寸、分页规则、字体、Logo 和公司名裁剪算法。
2. 在调用打印/导出前等待 `tick()`、字体加载和图片解码；不要用固定 `setTimeout` 替代就绪条件。
3. 保留“按筛选打印”和“按选中 ID 快照打印”的区别，打印选中不得与当前筛选重新取交集。
4. 保留 `/api/print/cards` 的 `print_limit`、截断提示和字体覆盖检查，不在前端另写一套上限或字符表。
5. 分别验证：
   - 浏览器 `window.print()`；
   - macOS Fenestra 直接打印和 PDF 导出；
   - Windows WebView2 打印对话框、`afterprint`/定时器释放和 PDF 导出；
   - 导出过程中取消、重复点击和原生回调迟到。
6. 使用现有 [compare_pdf_text.py][compare-pdf] 对比基线 PDF 文本，并人工核对分页、裁剪、字体和Logo。

**完成条件**：打印矩阵无阻断差异；选中快照、长文本、缺字和多页场景通过双平台验收，并按 §6.4 完成 PDF 文本/页数/尺寸/视觉对照及至少一台真实打印机的 L3 纸质验收。若 Fenestra 缺少等价能力，就在新仓为 Fenestra 补齐/实现平台打印适配，不恢复旧壳或双前端，也不降低打印质量。

### 阶段 5：Fenestra 唯一壳、About 与原生更新产品化

#### 5.1 在阶段 0.5 探针基础上完成壳层接线

阶段 0.5 已验证的能力不重复做无目的 Demo；本节负责把最小探针整理为可维护的正式模块，并继续验证边界：

1. CMake/C++23 接入、固定提交、macOS/Windows 编译和 `WebView2Loader.dll`。
2. 加载 loopback URL、CSP、Cookie、本地令牌和会话持久性；显式加载匹配版本的 `fns-ipc.js`，验证两个平台均可收发 IPC。
3. 主线程文件对话框、Worker 文件读写、`interactive` 超时、取消和中文路径。
4. `eval_with_result`、`print`、`export_pdf`、导航/新窗口/外链策略。
5. `about.open`、关于窗重复打开/关闭重开、更新状态刷新和诊断复制。
6. 将原生 `schema=1` 清单、签名/key id、版本比较、状态游标、下载取消、安装失败和 relaunch 接入统一 `UpdateService`；三个独立 product 共用代码但不共用配置或游标。
7. 新实例锁、独立数据目录和实际端口：与正在运行的 1.x 共存时不得连接其服务、串 Cookie 或争抢其数据库锁；同代行为按阶段 0 冻结的 INST-01 策略实现，不能同时写成“全局单实例”和“任意副本并存”。
8. 命令注册按 `files / print / shell / update / about` 分文件，每个文件 ≤500 行；不得把全部平台回调集中到一个 `bridge.cpp`。

#### 5.2 About 直接使用 Fenestra

1. 在 `RuntimeConfig.about` / `AboutService` 配置：
   - `product_name=DevCard`、本地图标、版权；
   - `app_version`、`build_number`、`framework_version`（由框架提供）；
   - 数据目录或诊断文件路径；
   - “用户手册”“更新说明”等纯链接；
   - “检查更新”动作，以及需要保留的“打开数据目录”等有限动作。
2. `update_status` 由统一更新服务提供：当前版本、是否有新版、新版本号、最近检查时间、最近错误。不要在 About 内另写网络检查或版本比较。
3. 主界面原“关于”入口改调 `about.open`；macOS 应用菜单和 Windows 入口保持一致。旧 `about_panel.mm`、`about_dialog.cpp` 不接入 Fenestra target。
4. 验证：连开两次只复用一个窗口；原生关闭后可再次打开；检查更新后状态无需重开窗口即可刷新；Esc、DPI、中文、长错误文本、复制诊断信息正常；退出时无悬挂窗口或崩溃。
5. About 页允许加载框架内置 `/__fenestra/about.*` 资源，仅限框架路由和关于窗 origin；不要为它放宽主窗口 CSP 或允许任意外部脚本。

#### 5.3 直接接入 Fenestra 原生更新

1. **原生清单与密钥**：只生成 Fenestra `schema=1` 签名信封；公钥/key id 编译进 2.0，私钥和签名密码留在受控环境。不读取旧 v2/appcast，不导入旧 `skipped_*`、install ID、最近检查时间或 update cursor。
2. **独立产物通道**：`macos-arm64`、`windows-nsis-x64`、`windows-green-x64` 各自拥有 manifest URL、不同 `product`、产物、`release_seq` 和独立状态存储；stable/beta 只是每个 product 内的渠道。不得用相同 product 加同名 stable 让三形态共用游标。
3. **下载与校验**：使用 `download_async` 的进度、取消、重试、大小和 SHA256 校验；UI 节流进度回调。重复检查、检查中退出、取消后迟到回调、磁盘不足和哈希不符都回到明确状态。状态写入失败不得显示“已是最新”。
4. **NSIS 安装版**：使用 `make_nsis_strategy()`，完整配置 `installed_path`、`installed_exe`、`expected_version` 和超时；如自定义 NSIS 参数，必须与安装器实际行为一致。安装后校验文件存在性与版本，不以安装器退出码 0 单独判成功。
5. **Windows 绿色版**：默认保留 EXE 旁 `data\`。当前 Fenestra 的 `make_green_tree_strategy()` 只接受**已解包目录**，Windows 没有 zip 解包实现，且整树 rename 不保护 `data\`。因此必须先实现并测试完整链路：下载 zip 的 SHA256/大小校验 → 防 Zip Slip 的安全解压到独立暂存目录 → 校验顶层目录/EXE/版本 → 保留用户数据 → 替换或交给外部辅助进程 → 失败回滚 → relaunch。解压目录不得直接位于安装目录内造成递归复制；`.old/.new` 和数据副本的清理时机必须明确。若阶段 0 明确改用程序目录外每用户数据目录，可省去数据恢复步骤，但仍需补齐 Windows 解包与运行中文件锁处理。
6. **macOS arm64**：发布包含 `.app` 的更新 zip，使用 `make_app_bundle_strategy()`；DMG 仅作为首次安装包，不把 DMG 当 App Bundle zip 更新。验证签名、公证、Gatekeeper、App Translocation 和交换后的版本。
7. **重启**：安装成功后使用带 argv 的 `fns::updater::relaunch()`；重启前调用 `Runtime::release_single_instance()`，释放本实例数据库锁和不应继承的句柄，再核对新进程、实际版本、端口和数据。
8. **检查时机与 UI 收口**：首版采用启动后延迟自动检查 + 手动“检查更新”，发现新版后提示，由用户确认下载和安装；不静默强制安装。检查、下载、失败和安装状态只能来自同一个 `UpdateService`。About 使用框架现有字段展示当前版本、是否有新版、最近检查和错误；下载进度/安装确认放在主界面更新弹窗，不要求 About 原生页显示其没有的进度字段。首版不实现灰度、强更、跳过版本、强制期限或多平台选包；后续若需要，另立需求。

探针通过后，再完成新壳其余接线：

1. Fenestra 是唯一桌面 shell target；删除旧 macOS/Windows 壳、Sparkle、旧 Windows updater 和旧前端桥的构建入口。
2. 注册最小能力白名单：`about.open`、`about.checkUpdates`、`shell.quit`、`shell.openDataDir`、`shell.openExternal`、`nativeIo.openFile/saveFile`、`print.start/exportPdf/printDone`。
3. 所有命令参数和错误码显式校验；文件路径只允许通过对话框临时授权或既有安全范围，不向页面开放任意路径读写。
4. 使用新的全局单实例标识和独立数据目录；数据库锁与心跳仍是最终防多写屏障。二次启动只激活本产品窗口，不得把参数转发给 1.x。
5. 所有更新 URL、公钥/key id、product/state 路径均属于新仓 2.x，不能回退到原仓 1.x stable。

**完成条件**：Fenestra About 在 macOS/Windows 交互桌面通过；三种产物通道各自通过原生清单验签、故障注入和真实安装/relaunch；新壳完成登录、CRUD、文件、打印、退出以及与运行中的 1.x 共存；旧壳和旧更新代码已从 2.0 构建与发布链路移除。本阶段新增/修改文件全部满足 §3.5，不产生新的上帝函数/类。

### 阶段 6：打包、空库验收、2.x 自更新与首版发布

1. 打包脚本只构建 Fenestra 2.0，确认产物身份、版本资源、tag、发布项目、签名密钥和三类 manifest 全部属于新仓；不得上传到原仓 1.x 通道。
2. 产出 macOS arm64 签名/公证 APP、DMG 和更新 zip，Windows x64 NSIS setup、绿色 zip，以及三者各自的 Fenestra 签名清单、SHA256/size 和 `release_seq`。绿色 zip 必须固定单一顶层目录和相对路径，禁止绝对路径、`..`、符号链接和用户 `data\`；更新器按该布局完成安全解压与校验。
3. Windows 干净 VM 验证：
   - WebView2 Runtime 缺失/已存在；
   - `WebView2Loader.dll` 与 EXE 同目录、VC++ 运行库无额外依赖；
   - 中文+空格安装/解压路径、普通用户权限、杀毒软件占用；
   - NSIS 首次安装、快捷方式、卸载与数据保留；绿色版独立数据、只读目录错误和整目录更新；
   - NSIS 与绿色版分别完成 2.x→更高 2.x 的 Fenestra 自更新和 relaunch，不能互相替代。
4. macOS arm64 验证签名、公证、staple、Gatekeeper、App Translocation、DMG 首次安装和 zip 自更新/relaunch；不验证 Intel/Rosetta。
5. 用 2.0 空库完成首次启动、随机初始账号生成/首次改密、示例种子/API 导入、2.x 备份→修改→恢复→重启；不执行 1.x 数据库或备份导入，手动复制的旧备份按 DATA-02 拒绝。按 DATA-03 完成并发恢复、故障注入和会话/心跳/审计/`assets/` 合同验收。另在 1.x 与 2.0 同时运行时核对端口、Cookie、实例锁、数据和更新互不干扰，并按 INST-01 完成同代多实例验收。
6. **首版更新演练（发布硬门禁）**：2.0.0 尚无存量用户，也必须先用 A_t=`2.0.0`、B_t=`2.0.1`（或 `2.0.1-rc` 对应的三段数字版本 `2.0.1`）及更高 `release_seq`，在测试/预发布通道完成至少一次真实“检查→发现新版→验签→下载→校验→安装→relaunch→新版本运行→数据/备份断言”。NSIS、绿色版、macOS arm64 各自留证；正式签名 RC 再按 P 轨道复核。不能只增加 `release_seq` 而保持同 semver，却把检查成功误记为“发现更新”。
7. 校验 `2.0.0`/后续 semver、单调递增的 `release_seq`、版本资源、二进制构建标记、原生签名信封、key id、产物哈希和新仓发布 tag；线上复核失败必须阻断发布，不能只打印警告。
8. CI 将 Svelte、C++ core/API、Fenestra 壳、代码规模/复杂度、三类产物布局和 manifest guard 设为必需；发布 guard 按版本、产物、清单、密钥和 CLI 拆分 `guard.py`，任何模块 ≤500 行。发布工作流只对新仓有权限，并记录哪些平台/安装形态已实际验收。
9. 首版发布后只维护 2.x 新更新链；若需撤回，停止对应通道并发布更高 semver 与 `release_seq` 的修复版，或提供手动重装包；不得通过改写已发布清单/降低序号处理。

**完成条件**：2.0 三类产物通过新仓 guard 和对应平台验收；空库、初始化、2.x 备份恢复、DATA-03 一致性、与 1.x 共存及 INST-01 同代实例策略有证据；三种形态均完成真实 2.x 自更新演练；§6 的 Windows L2、真实打印机 L3、macOS arm64 签名包 L4 证据齐全；原仓 1.x feed/Release 未被改写；NET-01 证明网络版达到已冻结的交付边界；PERF-01、PRIV-01 无未批准阻断项。

### 阶段 7：一次性删除旧前端、旧壳和旧更新实现

1. 在纵切面跑通后即可删除旧 `web/js`、固定资源嵌入清单、旧原生桥、`shell/mac`、`shell/win`、Sparkle、旧 Windows updater 和旧 v2/UpdateEngine，不设置 `legacy|dist` 或 `legacy|fenestra` 运行开关。
2. 同步删除只服务旧实现的 CMake、CI、打包脚本、guard、测试和文档引用；保留仍被 core/API/打印/备份使用的通用代码。标记 `remove` 的超标文件删除后，从代码规模基线移除对应记录。
3. 清理后执行干净构建、全量测试、代码规模检查和包内容检查，确认没有旧更新 URL、旧密钥、旧 action 或旧资源进入 2.0 产物，且基线中不再有超标文件。
4. 原仓 1.x 保留完整旧实现，不在原仓执行删除或强制同步。

## 5. 验证矩阵

| 层级 | 必跑内容 |
| --- | --- |
| 前端提交 | `npm ci`、`npm run check`、`npm run build`、Vitest；检查无 `{@html}` 滥用和未处理 Promise；ESLint 行数/复杂度规则通过 |
| 代码结构 | `python3 tools/verify/check_code_size.py`：新文件 ≤500 行，存量不超基线，删除项同步销账；clang-tidy/复杂度检查无阻断，PR 完成单一职责自检 |
| C++ 提交 | 现有 7 项 CTest，加改造后的资源清单、API 扫描和原生桥测试 |
| 发布脚本 | `test_publish_release.py` 等全部现有 Python 测试、guard selftest、共享脚本一致性 |
| 网络版 | 无本地令牌；登录/登出、CSRF、Host 拒绝、限流、强制改密、5–20 客户端基本并发 |
| 桌面版 | 本地自动登录、会话持久化、退出语义、数据目录、外链、文件桥取消；Fenestra About 复用/重开/Esc/诊断复制/状态刷新 |
| 更新策略 | Fenestra 原生 semver/`release_seq`、stable/beta（如启用）、错钥/篡改/过期/重放/降级、状态写入失败；三类产物各自独立游标，不验证旧灰度/强更/跳过 |
| 更新执行 | 下载进度与取消、重试、磁盘不足、大小/SHA256 不符、NSIS/绿色目录/macOS App Bundle 策略、安装失败、绿色版数据保护、relaunch 后单实例/端口/锁正常 |
| 两仓与独立首版 | 原仓 1.x feed/appcast 不被改写；2.0 空库初始化且不读取 1.x 数据/备份；1.x 与 2.0 共存；三类 2.x→2.x 自更新、失败后重装均有真实证据 |
| 同代多实例 | 按阶段 0 决策执行 INST-01：单实例策略验证不同数据根/NSIS/绿色副本均不能绕过激活与锁；多实例策略验证稳定 Cookie/WebView/锁/state 隔离、移动绿色目录后的身份和并发更新互斥 |
| 网络版 | 按冻结的交付边界验证独立 server 包或源码构建、无 local token、服务账户权限、配置/Host/防火墙、备份与停服升级；若承诺服务守护/开机自启，另做对应重启恢复测试 |
| 设备业务 | 筛选/分页/跨页选择、409、删除末页、去重、导入导出、中文路径和取消保存 |
| 打印 | 1/2/多页、选中快照、长公司名、缺字、Logo、字体完整性、PDF 文本与视觉对比；1.x/2.0 使用相同规范化种子 |
| 备份与恢复一致性 | DATA-01/02/03：旧备份拒绝；并发读写、WAL/ATTACH、pre-restore、事务/IO/磁盘失败、恢复后会话/心跳/审计和 `assets/` 符合冻结合同；失败后当前库与可用备份不损坏 |
| 诊断与隐私 | PRIV-01：日志、About 诊断、崩溃报告和测试证据不含令牌/密码/客户资料/密钥；路径、主机名、IP、用户名和 URL 按规则脱敏，正常排障所需错误码仍保留 |
| 升级发布 | 2.0 空库与 2.x 备份恢复、NSIS/绿色版首次安装和更新、macOS arm64 签名/公证、Fenestra 原生清单 guard、原仓 1.x 通道未被改写 |
| 性能 | PERF-01：按固定种子/机器测量冷启动、首屏可交互、bootstrap、列表、打印准备/PDF、包体和内存；对照 §0.3 第 9 项冻结的中位数/P95 预算并保留原始分布 |

macOS 本地命令基线（实施后按新 target 名称调整）：

```bash
cmake --preset macos-release
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
python3 tools/release/test_publish_release.py
```

Fenestra 构建必须显式传入固定源码位置或使用 CI 固定检出的版本：

```bash
cmake --preset macos-dev \
  -DFENESTRA_ROOT=/path/to/pinned/fenestra
```

## 6. Windows 与真机验证执行计划

本章是必须执行的验收计划，不代表这些平台已经验证。每轮测试先指定唯一的 `TEST_RUN_ID`（建议 `日期-阶段-序号`），记录 Git HEAD、工作区状态、`VERSION.txt`、`DEVCARD_BUILD`、Fenestra 固定提交、包 SHA256、测试机快照和执行者角色/测试机编号（不记录员工姓名）；测试记录与脱敏证据放入 `docs/evidence/<TEST_RUN_ID>/`。

### 6.1 证据等级与准出规则

| 等级 | 可证明内容 | 不能证明内容 |
| --- | --- | --- |
| L0 构建/静态检查 | 代码可编译、版本资源和包内文件齐全 | 窗口可见、WebView 可交互、打印或更新成功 |
| L1 非交互 VM | 安装器、进程存活、端口监听、命令行服务和文件检查 | 登录、渲染、IPC、文件对话框、真实打印和 relaunch 后的桌面交互 |
| L2 交互桌面 VM | Windows WebView2、安装/卸载、中文路径、文件桥、更新和重启的完整桌面流程 | 某台真实打印机的驱动、走纸、墨粉和物理裁切效果 |
| L3 实体机/外设 | 真实 Windows PC、打印机、扫描仪（如涉及）、网络与安全软件环境下的最终效果 | 其他品牌驱动和全部 Windows 版本；需记录具体型号与系统版本 |
| L4 发布候选验收 | 签名产物、干净 VM、2.x 自更新、空库/备份恢复、测试 feed 和发布 guard 的组合证据 | 未覆盖的硬件、未实际执行的平台或安装形态 |

准出规则：

1. 每个发布候选至少完成 Windows x64 NSIS 安装版与绿色版的 L2，以及至少一台真实打印机的 L3；macOS arm64 同样完成关键路径和至少一台可用打印机的 L3。
2. “进程存活”“端口返回 200”“安装器退出码 0”“脚本无报错”均不能单独作为 L2/L3 通过。必须同时有可见界面操作结果、业务数据断言和证据文件。
3. SSH、WinRM、服务会话、CI 后台代理或其他 Session 0/不可见桌面环境只能执行 L0/L1。现有 `test_webview2_clean_vm.ps1` 在 Session 0 会跳过窗口标题和截图，此时其退出码 0 只代表 L1。需要 L2 的发布任务应增加 `-RequireInteractiveDesktop`（或等价严格模式），检测不到交互桌面就以独立阻断码失败，不能把跳过截图计为通过。
4. `-SkipCleanCheck` 只能证明“已有 WebView2 时可运行”，不能证明“缺失时引导安装成功”。干净 Runtime 用例必须使用未安装 WebView2 的快照，或记录 Runtime 被卸载后的真实状态与重启要求。
5. 任何阻断项未关闭时，状态写“未通过/未验证”，不得用 macOS 结果替代 Windows，也不得用 PDF 文件对比替代纸质打印。
6. 测试使用独立数据目录、脱敏样本和测试更新密钥；不得在客户数据库、真实签名 feed 或生产发布目录上做故障注入。

### 6.2 环境、测试包与隔离数据

#### Windows 环境矩阵

至少准备：

- **W-Clean**：受支持的 Windows 10/11 x64 干净 VM，无 DevCard 2.0、无 2.x 数据、无 WebView2 Runtime；记录系统 build、架构、区域/非 Unicode 语言、电源与网络状态。
- **W-Desktop**：可登录交互桌面的 Windows 10/11 VM，分别覆盖 WebView2 已安装和缺失两种起点；可做快照回滚。另准备已安装 1.x 的共存快照。
- **W-Real**：至少一台日常使用的 Windows x64 实体机，安装常用安全软件/输入法，连接实际打印机；如目标用户存在 Windows 10 老版本或中文 GBK 路径场景，再增加对应机器。
- **W-Update**：准备 NSIS 与绿色版的 2.x A/B/C 递增候选包、独立测试 feed 和测试签名密钥；不使用 1.x 正式版充当 2.x 更新起点。

每台机器记录：Windows 版本与 build、是否管理员、安装盘剩余空间、WebView2 版本、VC++ 运行库状态、CPU 架构、显示缩放（100%/125%/150%）、默认浏览器、打印机型号/驱动版本。不要在报告中记录账号密码、内网地址、计算机使用者姓名或客户信息。

#### macOS 环境

- 一台 Apple Silicon 真机；不准备或宣称 Intel/Rosetta 验收。
- 至少一台可用打印机；记录 macOS 版本、WKWebView/Safari 版本、打印机型号与驱动、缩放和中文输入法。
- 签名、公证、staple、Gatekeeper、App Translocation、DMG 首次安装和 Fenestra zip 更新分别记录；未实际执行就标注未验证。

#### 每轮构建与产物身份

在对应平台从干净构建目录生成候选包，禁止复用旧 `dist/` 冒充新包：

阶段 0 先在新仓冻结 NSIS/绿色包脚本的实际参数。以下只是输入约束，不是要求继续沿用旧 Inno 命令：

```powershell
# 候选包必须使用独立 build/out 目录；不得调用会签名或上传的正式发布脚本。
# 具体脚本名和参数以新仓阶段 0 重写后的 --help 为准。
powershell -ExecutionPolicy Bypass -File tools\package\package_windows.ps1 `
  -BuildDir build\verify-<TEST_RUN_ID> `
  -OutDir dist-verify\<TEST_RUN_ID> `
  -Build <DEVCARD_BUILD 数字构建号>
# release_seq 不传给编译器；由 manifest 生成器按 product/feed 单独递增并校验。
```

NSIS setup 与绿色 zip 必须来自同一次构建、同一暂存内容，并输出到测试专用目录。正式包文件名、`/D` 安装目录和签名步骤不得覆盖 `dist/` 中待发布产物。更新用例安装到默认目录以模拟真实用户；只有隔离冒烟才使用测试目录参数。

构建完成后核对：

1. Git commit、Fenestra 固定提交、构建目录、构建命令、`VERSION.txt` 和 `DEVCARD_BUILD` 一致；`release_seq` 另记在对应 product 的测试清单中，开发占位序号不得用于更新验收。
2. 新品牌主 EXE、独立网络版 `devcard-server.exe`（如发布）的 ProductVersion、包内版本文件和清单 semver 一致；release_seq 以 manifest 为准。
3. 记录 NSIS setup、绿色 zip、macOS 更新 zip、下载缓存和更新后 exe 的 SHA256；更新前后必须不同且与各自清单一致。
4. 启动后在 About/诊断或启动日志核对实际 semver/build，在更新诊断中核对 product/release_seq，而不是只看文件名。
5. 保存配置、日志、进程路径和实际端口来源。桌面端为 Fenestra 主进程内服务，不假定存在服务子进程；记录主进程环境和 `DEVCARD2_*` 配置来源。独立网络版才记录 `devcard-server` 进程。

#### 数据隔离与基线样本

- 2.0 使用新的数据根目录，具体路径在阶段 0 固定；不得默认指向 `%LOCALAPPDATA%\DevCard\data` 或 1.x 的配置/备份目录。NSIS 使用显式 `distribution=nsis` 和新每用户数据根；绿色版默认使用 EXE 旁 `data\`，副本之间的锁与身份按 INST-01 决策处理，不能仅靠安装路径推断。
- 若保留绿色版 EXE 旁 `data\`，测试必须覆盖：整目录复制/移动后的写入、更新时保留数据、`.old` 中旧数据的处置、回滚后数据库一致，以及同代多个绿色副本严格符合 INST-01：单实例策略下第二副本被明确拦截/激活已有窗口，多实例策略下锁、Cookie、WebView、端口和更新状态互不串用。默认 Fenestra 整树替换不能直接证明这些行为。
- 测试前创建 2.0 空库，再通过 API/测试种子装入规范化样本；不复制 1.x 数据库、配置或备份。可用显式 `DEVCARD2_DATA_DIR`/`DEVCARD2_CONFIG` 隔离；同时设置旧 `DEVCARD_DATA_DIR`/`DEVCARD_CONFIG` 指向 1.x 测试副本，证明 2.0 默认忽略旧变量。桌面进程内服务直接读取同一进程配置，不存在向虚构子进程传变量的步骤。
- 中文与空格路径至少包含一级中文目录和空格，例如测试根目录下的 `验收 数据\中文路径`；不要使用真实客户姓名作为目录名。
- 准备固定脱敏数据集：少量公司/人员、长公司名、重名、特殊字符、缺字字符、Logo、多页和跨页选择样本；记录种子版本和样本哈希。使用专门测试账号，不把真实口令、密码哈希、客户资料或个人信息复制进证据库。
- 每轮测试前做 2.x 备份；更新、卸载和故障注入后分别核对数据库文件、记录条数、关键记录内容、设置项、备份文件和附件/图片，不只看程序能启动。
- 测试结束导出日志和结果后，删除 VM 中的测试数据库与个人信息；实体机不得残留客户样本。

### 6.3 Windows 安装、启动与桌面交互

按以下顺序执行，每一步保存截图或录屏、进程/端口/日志和必要的数据库断言。

#### A. WebView2 缺失与安装版

1. 在 W-Clean 运行现有脚本的 `CheckOnly`，确认“未安装 Runtime”前提成立；若退出码为 2，先恢复干净快照，不要继续把结果记成干净测试。
2. 在交互桌面以普通用户运行 NSIS setup，选择非默认安装目录（含中文和空格），确认 UAC 行为与安装器声明一致、无无关管理员服务；WebView2 缺失时记录框架/安装器的引导、下载、安装和必要重启提示。
3. 若验证静默流程，在真实交互登录会话中运行新 NSIS 脚本实际支持的 `/S`、`/D=` 和 WebView2 参数，并保存安装日志；不得把旧 Inno 的 `/VERYSILENT /MERGETASKS` 套到 NSIS，也不得在 Session 0 执行后宣称桌面通过。
4. 启动 DevCard 2.0，确认主窗口可见、不是白屏/黑框/卡死，窗口标题、图标、DPI 和中文显示正常；空库首次建库、默认账号/强制改密沿用现有流程，不连接 1.x 数据，也不自动出现旧业务记录。
5. 检查安装目录、开始菜单/桌面快捷方式、卸载项、`WebView2Loader.dll`、字体和内嵌资源；确认没有向程序目录写数据库（每用户安装目录通常不可写或不应写）。
6. 重复启动、关闭再启动；尝试第二次启动，确认数据目录锁/单实例行为符合预期，没有第二个服务写同一数据库。
7. 用错误密码、会话过期、登出再登录、强制改密各一次；确认 CSRF、Host 拒绝和限流行为没有因新壳变化。
8. 打开文件选择/保存对话框，覆盖：取消、中文路径、空格路径、长路径（如声明支持）、覆盖已有文件、无权限目录和 Excel/备份导入导出。确认 Worker 不阻塞窗口，取消后无残留临时文件或未处理 Promise。
9. 打开 Fenestra About：连开两次只出现一个关于窗，关闭后可重开；检查版本/build、诊断路径、链接、检查更新动作、Esc 和复制诊断；更新中重复打开/关闭不得崩溃。
10. 正常退出，确认 Fenestra 主进程及其内 HTTP 服务退出、端口和数据库锁释放；如额外启动了辅助更新/崩溃恢复进程，也必须按设计退出。再次启动无“已有实例/数据库锁定”误报。

#### B. 已有 WebView2、NSIS 数据保留与绿色版

1. 在 W-Desktop 已有 Runtime 的快照分别安装 NSIS 版、解压绿色 zip 到中文+空格目录；确认二者使用各自明确的 2.x 数据策略，且都不读取 1.x 数据。若采用推荐的“单机仅一个活动桌面 2.0 实例”，NSIS 与绿色版不能同时作为两个桌面服务运行；必须先退出一个再启动另一个，或按 INST-01 验证二次启动被引导到已有实例。只有阶段 0 选择多实例策略时，才执行二者同时运行的隔离用例。
2. 启动、初始化/登录、CRUD、文件保存、打印预览和退出。若保留“整个绿色目录可拷贝”的能力，验证复制到另一路径后的数据与配置；若改用每用户数据目录，则明确该能力不再成立。复制后的多个副本按 INST-01 验证：单实例策略不得绕过限制，多实例策略不得误共享数据/锁/会话。
3. 将绿色目录放到只读位置或无写权限目录：若程序目录需要写入，必须显示可诊断错误；若数据在程序目录外，则验证程序目录只读仍可运行、数据目录不可写时明确报错，不能静默改用 1.x 数据。
4. NSIS 从 2.x A 升级到 B：确认新数据目录中的数据库、设置、快捷方式和日志保留；卸载时确认默认不删除用户数据，重装后仍能识别。不得用 1.x 覆盖安装代替该用例。
5. 卸载后检查程序目录、快捷方式、卸载注册表项和残留进程；明确哪些 2.x 缓存/数据允许保留，不能为了“干净”手工删除数据后宣称卸载行为正确。
6. 同时启动 1.x 与 2.0，重复启动各自实例，确认端口、Cookie origin、数据库锁和二次启动互不干扰；退出一个实例不得关闭另一个。

#### C. Windows 故障与兼容性

- 服务端口被占用、配置非法、数据目录不可写、数据库被锁、磁盘空间不足、字体/图片缺失、WebView2 启动失败：均应显示可诊断错误，不允许无限白屏或静默退出。
- 在 100%/150% 缩放下检查窗口、对话框、About 和打印预览；中文输入法下完成一次搜索和表单输入。
- 如目标支持 Windows 10 老版本，分别验证；若只支持特定版本，更新文档和安装前置检查，不临时扩大/缩小范围。
- 安全软件拦截下载、启动或子进程时，记录具体软件和提示；不得通过关闭全部安全软件来证明兼容性。

### 6.4 真机打印与 PDF 对照

打印按“先固定基线，再逐页对照，最后 physical print”的顺序。1.x 和 2.0 不共享数据库，但必须使用**同一规范化种子和等价筛选/选中集合**、同一打印机和相同纸张/缩放设置；分别记录样本装入方式和记录 ID 映射，不能把不同数据集的 PDF 差异判为回归。

#### A. 固定测试集与自动对照

至少覆盖：

1. 单张卡片、1 页多张、恰好分页边界、2 页和多页。
2. 当前筛选全量、跨页选择、取消选择后打印、选中后修改筛选、删除末页后的选择快照。
3. 长公司名/长姓名/特殊字符/emoji 或缺失字形、中英文混排、无 Logo/大 Logo、图片加载失败。
4. A4 及实际使用的纸张方向/边距；如产品支持其他尺寸，逐项列出。
5. 中文和空格输出路径、取消保存、同名覆盖、无权限路径、磁盘不足。
6. 打印过程中关闭窗口、再次点击打印、退出应用；不得重复出纸、崩溃或留下全局打印回调串话。

每轮从旧版导出基线 PDF，从新版导出候选 PDF，保存到证据目录，然后执行：

```bash
python3 tools/print/compare_pdf_text.py <基线.pdf> <候选.pdf>
```

文本比较只作为第一道检查。还需比较页数、页面尺寸、字体嵌入、图片和视觉差异：将 PDF 页面渲染为同分辨率图片，逐页查看或做差异图；任何分页位置、截断、溢出、空白页、Logo 比例和字体变化都要人工裁决。比较脚本通过但视觉不一致，仍判失败。

#### B. Windows 真实打印机

1. 在 W-Real 安装目标客户常用打印机驱动，打印 Windows 测试页确认设备本身正常；记录打印机、驱动、端口/连接方式和纸张。
2. 用旧版打印同一组样本，保存纸质结果或扫描件作为基线；不要只凭记忆比较。
3. 用新版重复完全相同的操作，逐页对比：边距、缩放、分页、字迹、粗细、中文、Logo、条形码/二维码（如有）、截断和出纸顺序。
4. 走一次系统打印对话框和一次应用内直接打印（若两种路径都存在）；验证打印机选择、份数、取消和系统对话框取消。
5. 在不损坏设备、不浪费大量纸张的前提下，安全模拟打印机离线、暂停队列或缺纸；确认错误能回到 UI，可取消且不会无限等待，恢复后重试不会重复打印多份。不要为测试人为制造卡纸或强行中断打印机械动作。
6. 至少在一台针式/标签/特殊纸张设备或客户最常用设备上验证实际介质；若当前只有普通 A4 打印机，报告必须写“仅 A4 激光/喷墨，未覆盖专用纸张”，不能宣称所有打印场景通过。

#### C. macOS 真机打印

重复 A/B 的对应项目，覆盖 WKWebView 打印面板、PDF 导出、字体加载、沙箱/文件授权、中文路径和取消打印。若 Fenestra 的打印实现与旧壳不同，分别记录新壳与旧壳结果；未接好的平台能力不得用“浏览器里可以打印”代替。

**打印准出**：固定样本的文本/页数/尺寸符合预期，人工视觉无未解释差异，真实打印机无截断/错页/重复任务；所有已知差异必须有书面裁决和样本指针。

### 6.5 Fenestra 原生自动更新、About 与 relaunch

2.0 更新测试分两条轨道：

- **T 轨道（2.x 测试密钥）**：A_t/B_t/C_t 为新仓 2.x 测试构建，信任测试公钥并指向受控测试 feed，用于验签、状态、故障注入、下载、安装和 relaunch。测试 feed/key 只能由测试构建注入，并由发布 guard 证明正式包不含测试信任锚或关闭验签的开关。
- **P 轨道（2.x 受控签名 RC）**：使用新仓 2.x 自己的生产签名清单、feed 和 Release 验证“2.0/RC → 更高 2.x”。生产私钥不进入 VM、聊天或经验库。不得把 2.0 清单写入原仓 1.x stable feed。

**2.0.0 首版没有旧用户，但仍必须完成 A→B 的真实更新演练。** 可使用 T 轨道先行，P 轨道在签名 RC 上复核；不能只验证清单解析或安装器 `/S` 退出码。

#### A. 原生策略与故障注入（T 轨道）

在三个独立产物通道分别验证：

- 更高 semver、相同/更高 `release_seq`、同序号同版本幂等、同序号不同版本拒绝、序号回退 ReplayDetected、semver 降级拒绝。
- stable/beta 渠道（若启用）、错误 product/profile、未知 schema、错误 key id、错误签名、payload 篡改、size/SHA256 不符和状态存储写入失败。
- 下载进度、重复检查、取消、超时、重试、磁盘不足、代理/离线、迟到回调和检查中退出。
- NSIS、绿色版、macOS 的 URL/产物不能互相替代；一个通道的游标推进不得使另一个通道误判重放。

首版不测试也不实现旧 v2、多平台 `platforms` 表、灰度比例、install ID 分桶、强更期限或跳过窗口。每个用例记录签名测试清单、期望决策、实际 UI/日志和最终版本，不只验证解析函数。

#### B. Windows NSIS 安装版真实升级

1. 安装 2.x A_t/RC，完成空库初始化或测试种子导入，记录数据库关键断言和 exe SHA256；About 与主界面显示同一版本/更新状态。
2. 在 `windows-nsis-x64` feed 发布具有更高 semver 和更高 `release_seq` 的 B，执行“检查→发现新版→下载→校验→安装→relaunch”。
3. 验证 NSIS 实际静默参数、安装路径、UAC 行为、退出码、`installed_path`/`installed_exe` 存在性和版本回读；不得用旧 Inno 参数或仅看退出码。
4. 重启后核对：进程位于预期安装目录、版本/序号为 B、exe SHA256 与包一致、2.x 数据与备份仍在、单实例/端口锁正常、同一版本不再反复提示。
5. 覆盖用户取消、UAC 取消（若适用）、安装器非零退出、替换失败、安装后未 relaunch、relaunch 后立即退出；不得误报成功或留下无法启动的半安装目录。
6. 卸载 B 后确认 2.x 用户数据按声明保留；必要时从备份恢复并再次启动。

#### C. Windows 绿色版真实升级与数据保护

1. 绿色包放在中文+空格路径；更新包不得覆盖用户数据库、配置和备份。先记录数据位置、目录树和关键记录。
2. 若采用 EXE 旁 `data\`：必须验证增强后的绿色策略在整树替换前保留数据、在新树中恢复/联接数据，并处理 `<install_root>.old`；默认的整树 rename 实现不足以证明该行为。
3. 验证运行中的 EXE/DLL 是否导致目录 rename 失败。若 Windows 不允许进程内自替换，使用受控外部辅助进程等待 Fenestra 主进程（桌面进程内 HTTP/数据库句柄）退出，再执行替换、失败回滚与 relaunch；只有实际采用独立 `devcard-server.exe` 时才同时等待它。辅助程序需单一职责、≤500 行、随包签名并记录日志。
4. 覆盖杀软占用、文件被锁、目标目录只读、不同盘符/移动目录、磁盘不足、复制中断、替换后启动失败和回滚；强杀/断电只能作为探索，未验证前不得承诺事务性更新。
5. relaunch 后核对新版本、原数据、端口和锁；`.old/.new` 不得包含应清理的敏感用户副本，也不得在未确认时删除唯一备份。

#### D. macOS arm64 真实升级与两仓隔离

- 使用包含 `.app` 的 zip 验证 `make_app_bundle_strategy()`、relaunch、签名/公证和数据保留；DMG 只验证首次安装。
- 原仓 1.x 的 v2 清单和 Sparkle appcast 继续由原仓维护；新仓发布脚本、tag、CI、OSS 路径和 Release 不得覆盖它们。
- 新仓客户端只查询本仓三类产物 feed，不回退请求 1.x stable，也不存在“1.x 跨大版本升级到 2.0”。
- 发布前核对原仓线上 1.x manifest/appcast 的版本、哈希和产物未变化；操作手册只承诺停止对应 2.x feed、撤回 RC、发布更高 semver/release_seq 的修复版或提供手动重装包。不得把“恢复上一 2.x 包”描述为可自动降级；低版本/低序号会被 Fenestra 拒绝，确需降级必须另行处理状态和数据兼容。

### 6.6 备份恢复、Excel、网络版与多客户端

这些项目在 Windows 与 macOS 都要做，且使用更新前后的同一数据集；网络版按阶段 0 冻结的 OS/交付矩阵执行，不把桌面结果外推为服务器包结论。

#### A. 备份合同与恢复正确性

1. 2.x 备份→修改/删除记录→恢复→重启→按冻结合同核对记录、账号、设置、审计、心跳、图片和打印样本；备份文件路径包含中文与空格。恢复前自动 pre-restore 备份和路径穿越防护继续有效。报告必须明确：备份之后新增/修改的数据被回滚是预期行为，不能误判为“恢复丢数据”；但恢复成功后不得出现部分表是备份值、部分表是当前值。
2. **旧备份拒绝**：把 1.x 脱敏备份手动复制到 2.0 的 `backups/`，确认列表/恢复流程在覆盖当前数据库前被 application id/schema 校验拒绝，当前 2.x 数据不变，并产生可诊断错误。不得只验证“不会自动扫描旧目录”。
3. **合同核对**：逐项确认 `device`、`app_user`、`app_setting`、`audit_log`、`instance_heartbeat`、`schema_migration` 的恢复/保留方式。恢复后当前实例心跳必须有效，其他实例不能借旧心跳接管；所有会话按设计失效，当前管理员收到 `reload`/重新登录，权限和强制改密状态来自恢复后的账号库。若 `assets/` 不随 `.db` 恢复，UI、手册和测试均写“图标不随数据库回滚”；若决定随备份恢复，则必须定义一致快照、文件替换/回滚和路径安全，不得只复制数据库。
4. **并发与在线恢复**：在恢复前后持续发起查询、登录、设备写入、导入和备份，覆盖 WAL 读连接、写锁排队、`BEGIN IMMEDIATE`、ATTACH/DETACH 和恢复后的第一次心跳。恢复期间的新写入必须被串行化或明确拒绝；不得出现死锁、`database is locked` 无限等待、部分提交、请求读到混合状态或恢复后心跳停止。另验证第二个进程/网络版实例不能绕过单数据目录写锁执行恢复。
5. **故障注入**：分别让源备份损坏、application id/schema 不符、磁盘空间不足、pre-restore 失败、ATTACH 失败、复制途中约束冲突、COMMIT 失败、DETACH 失败和恢复进程在提交前后退出。除“进程在提交前退出”需按 WAL 原子回滚验证外，强杀/断电结果只能记录实际保证，不得宣称任意时点均可恢复。失败后当前库仍可启动、记录完整，pre-restore 或既有备份可用于人工恢复；错误信息不得泄露敏感 SQL/路径/客户数据。
6. **备份一致性**：备份期间持续写入，验证 `VACUUM INTO` 得到可通过 `integrity_check` 的完整快照；恢复该快照后记录与已确认的备份时点一致。检查备份文件权限和敏感数据提示，不把账号哈希、客户资料或备份原件放入公开证据。

#### B. Excel、网络版与多客户端

7. Excel 导入：正常文件、重复数据、错误行、空表、旧模板、中文表头、大文件和取消；导出后重新导入或用表格工具核对。
8. 局域网/多客户端：按部署文档声明的支持规模验证，至少覆盖 5 个客户端；若声明支持 20 个，则继续验证到 20 个。覆盖登录、查询、写入、409 冲突、删除末页、权限不足、会话过期和服务重启。
9. 网络版独立启动 `devcard-server --server`，使用 `DEVCARD2_*` 配置，确认不依赖桌面壳、不注入 local token；从另一台客户端访问时使用测试网段，不在证据中记录真实内网地址。按冻结边界验证独立包/源码构建、服务账户对数据目录和 `assets/` 的权限、防火墙/私有来源、Host 白名单、日志轮转和停服备份升级；若承诺 Windows Service、systemd/launchd 或开机自启，验证注销/重启后的守护与故障恢复，否则明确 `N/A` 或“未提供”。
10. 网络版升级演练采用“停止服务与写入→备份→替换 server/前端资源→启动并迁移→健康检查→登录/CRUD/打印数据核对→失败回退”的运维流程；不得把桌面 Fenestra 更新策略套用到网络版。

### 6.7 证据归档、缺陷分级与执行节奏

每个 `TEST_RUN_ID` 建议保存：

```text
docs/evidence/<TEST_RUN_ID>/
  manifest.json          # commit、build、包哈希、Fenestra 版本、机器/系统摘要
  summary.md             # 用例清单：PASS/FAIL/BLOCKED/NOT_RUN + 未验证边界
  logs/                  # 应用、服务、安装器、更新、WebView2；先脱敏
  screenshots/           # 关键步骤、About、错误、版本/build、打印预览
  videos/                # 更新重启、取消、多窗口和打印等时序场景（如有）
  pdf/                   # 基线/候选 PDF、文本比较和页数/尺寸结果
  print-scans/           # 纸质打印扫描件（脱敏）
  data-checks/           # 数据库记录数/关键断言、备份恢复结果，不含真实个人数据
  updates/               # 脱敏测试清单、决策日志、安装退出码和 relaunch 证据
  performance/           # 机器/种子哈希、冷热启动、样本分布、中位数/P95、包体/内存
  privacy/               # 脱敏规则自测、诊断包文件清单与扫描结果（不含原始敏感样本）
```

证据入库前必须运行经验库中的脱敏检查或等价扫描；扫描只能作为兜底，不能替代人工检查。发现真实令牌、密码、客户资料、内网地址或私钥时，先停止公开分享并按事件流程删除/轮换，不得把“测试数据”标签当作豁免。

缺陷分级：

- **阻断发布**：无法安装/启动/登录、数据丢失或损坏、备份不可恢复、更新变砖或无法启动、验签被绕过、打印大面积错页/截断、主流程在目标平台不可用。
- **必须在首版发布前关闭**：文件桥取消失败、About 无法重开、更新状态不一致、绿色版更新丢失/遗忘数据、跨产物通道游标污染、1.x/2.0 实例互相连接或抢锁、特定 DPI/中文路径导致关键流程失败。
- **可记录后跟进**：不影响数据和主流程的视觉差异、非目标硬件问题、已有旧版同样存在的问题；必须关联旧版基线和明确负责人，不能自动归类为“存量问题”而不核实。

执行节奏：

1. **基线轮（阶段 0）**：用原仓 1.x 和规范化种子取得 Windows 核心、安装、PDF/纸质打印对照；新仓 2.0 另做空库首启和相同种子验证。若暂时没有 Windows/真机条件，明确标 `BLOCKED`，不是已完成。
2. **风险探针轮（阶段 0.5）**：先验证 WebView2、端口=0/Cookie/共存、IPC、文件对话框、打印完成状态、绿色 zip 解压/数据保护/锁处理和 NSIS/macOS 更新；打印或绿色更新没有可行方案就暂停业务页面全量迁移。
3. **壳层产品化轮（阶段 5）**：把探针整理为分模块的正式实现，验证 About、统一更新状态、异常取消和三类 product 隔离，不重复无目的 Demo。
4. **候选轮（每个业务里程碑及阶段 6）**：NSIS 安装版、绿色版、空库/随机首启账号、2.x 备份恢复与旧备份拒绝、PDF 对照和更新回归；阶段 3/4 可先在 Windows 交互 VM 做针对性回归，不必每轮都重装所有环境。
5. **发布候选轮**：在签名/公证后的最终产物上重跑 L4；测试包与正式包若仅签名或 feed 不同，必须明确差异，不能用未签名测试包替代正式签名包结论。
6. **发布后观察轮**：按新仓发布手册观察更新失败、启动崩溃、打印、数据目录和绿色 `.old/.new` 清理问题；后续修复仍走更高 semver、递增 `release_seq` 和对应通道。

每轮 `summary.md` 使用下表，不允许只写“已测试”：

| 用例 ID | 包版本/build/SHA256 | 机器与会话 | 实际步骤或自动化命令 | 结果 | 证据相对路径 | 缺陷/备注 |
| --- | --- | --- | --- | --- | --- | --- |
| CASE-ID | 待填 | 待填 | 待填 | NOT_RUN | — | 待执行 |

结果只允许 `PASS / FAIL / BLOCKED / NOT_RUN / N/A`。`BLOCKED` 必须写清缺少的环境或权限、解除条件和负责人；`N/A` 必须说明产品不支持该场景的依据。

### 6.8 首轮验收清单与当前状态

截至 2026-12-05，1.x 体检基线的 macOS 自动测试结果见 §1.1；对当前未提交 2.0 工作区完成了静态复核、本地代码规模扫描和 NSIS 脚本编译，但**没有完成当前代码的构建、CTest、前端测试或以下 Windows/真机/2.x 更新运行用例**。本表不再全部是 `NOT_RUN`：`NSIS-01` 已按 L0 编译验证记 `PASS`；`NSIS-02`、`ARCH-01C` 记 `BLOCKED`；`ARCH-01A/01B` 因 CI 未接入、lint 不可用记 `FAIL`；其余仍未执行。后续每轮直接更新本表，并在 `docs/evidence/<TEST_RUN_ID>/summary.md` 保留历史，不覆盖旧证据。

| ID | 验收内容 | 目标等级 | 执行阶段 | 当前状态 | 证据 |
| --- | --- | --- | --- | --- | --- |
| WIN-01 | 干净 VM 无 WebView2 前提检查；非交互结果只记 L1 | L1 | 阶段 0.5/6 | NOT_RUN | — |
| WIN-02 | 交互桌面缺失 Runtime 引导、主窗口、空库建库和随机首启账号改密 | L2 | 阶段 0.5/6 | NOT_RUN | — |
| WIN-03 | NSIS 安装版启动、登录、CRUD、文件桥、About、退出与进程内服务/锁释放 | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| WIN-04 | 绿色版中文+空格路径、EXE 旁 data、整目录拷贝和只读目录错误 | L2 | 阶段 0.5/6 | NOT_RUN | — |
| WIN-05 | NSIS 2.x A→B 覆盖升级、快捷方式、卸载与 2.x 数据保留 | L2 | 阶段 6 | NOT_RUN | — |
| NSIS-01 | NSIS 脚本可复现编译：版本参数、2.x 身份、负载清单、卸载器和注册项写入符合预期；不执行安装 | L0 | 阶段 0/6 | PASS | `docs/evidence/20261205-nsis-arch/summary.md`；产物 SHA256 `d1bfbecb…`（1.4.7 机制负载） |
| NSIS-02 | Windows 静默安装、文件/注册表断言、静默覆盖、数据保留和静默卸载；由 PowerShell 脚本输出 JSON | L2 | 阶段 0.5/6 | BLOCKED | 脚本已就绪：`packaging/windows/test_nsis_install.ps1`；本机无 Windows/Wine，未执行 |
| WIN-06 | 端口/数据目录/数据库锁故障、DPI、中文输入法和安全软件 | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| COEX-01 | 1.x/2.0 桌面及同浏览器共存：端口=0、`devcard2_*` 与 1.x 会话不串、数据、二次启动和退出隔离 | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| INST-01 | 按冻结的同代策略验证：单桌面实例不可被不同数据根/绿色副本绕过；或多实例的稳定 Cookie/WebView/锁/state 隔离、移动目录身份和更新互斥 | L1/L2 | 阶段 0/0.5/5/6 | NOT_RUN | 决策未冻结前不得标 PASS |
| NET-01 | 网络版交付边界：独立包/源码构建、无 local token、服务账户权限、Host/防火墙、日志/备份、停服升级及承诺的服务守护 | L1/L2 | 阶段 0/3/6 | NOT_RUN | 服务守护/正式包如不做，须明确 N/A 与文档边界 |
| IDENT-01 | 旧 `DEVCARD_*` 环境和旧配置存在时不打开 1.x 数据；NSIS/绿色版 distribution、product、data mode 正确 | L1/L2 | 阶段 0/0.5/6 | NOT_RUN | — |
| PRINT-01 | 同规范化种子覆盖 12/6/1 张版式，PDF 文本、页数、尺寸、字体和视觉对照 | L2 | 阶段 0/4 | NOT_RUN | — |
| PRINT-02 | Windows 真实打印机纸质基线/新版对比、取消和离线恢复 | L3 | 阶段 0/4/6 | NOT_RUN | — |
| PRINT-03 | macOS arm64 真实打印机、系统打印面板和 PDF 导出 | L3 | 阶段 4/6 | NOT_RUN | — |
| PRINT-04 | 0.5 探针：打印就绪、完成/失败/取消、重复调用和回调隔离；测试钩子不进入生产 | L2 | 阶段 0.5/4/6 | NOT_RUN | — |
| UPD-01 | T 轨道：semver/release_seq、验签、篡改/重放/降级、下载故障和状态写入 | L1/L2 | 阶段 0.5/5 | NOT_RUN | — |
| UPD-02 | T 轨道：NSIS 下载→发现新版→校验→安装→版本回读→relaunch→数据/锁断言 | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| UPD-03 | T 轨道：绿色 zip 安全解压、数据保留、文件锁/辅助进程、失败回滚和 relaunch | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| UPD-04 | P 轨道：2.x 受控签名 RC 在三个通道分别升级到更高 semver/release_seq 的 2.x | L4 | 阶段 6/受控发布 | NOT_RUN | 需新仓签名 RC；不得写入原仓 1.x stable |
| UPD-05 | 三 product 的 manifest/state/release_seq 隔离，不发生跨形态重放或错误选包 | L2 | 阶段 0.5/5/6 | NOT_RUN | — |
| FORK-01 | 新仓 remote/版本/build/tag/CI/feed/key/Release/钩子隔离，原仓配置和线上 1.x 清单/appcast 未变化 | L0/L4 | 阶段 0/6 | NOT_RUN | — |
| MAC-01 | arm64 签名、公证、staple、Gatekeeper、DMG 首装、zip 自更新与 relaunch | L4 | 阶段 0.5/6 | NOT_RUN | — |
| DATA-01 | 2.0 空库、2.x 备份恢复、Excel、中文路径和多客户端冲突 | L2/L3 | 阶段 0/3/6 | NOT_RUN | — |
| DATA-02 | 手动复制的 1.x 备份在覆盖当前库前被 application id/schema 校验拒绝，2.x 数据不变 | L1/L2 | 阶段 3/6 | NOT_RUN | — |
| DATA-03 | 备份合同、WAL/并发恢复、pre-restore/ATTACH/COMMIT/IO 故障、会话/心跳/审计与 `assets/` 行为符合冻结约定；失败不产生混合状态或不可启动数据库 | L1/L2 | 阶段 0/3/6 | NOT_RUN | 需先冻结合同和故障注入方法 |
| FUNC-01 | API/action 对照表全部有归属；409/force、options、导入报告、Logo、用户/健康等隐藏契约通过 | L1/L2 | 阶段 0/2/3/6 | NOT_RUN | — |
| ARCH-01A | 所有手写代码/测试/脚本/Svelte ≤500 行；CI 实际调用规模检查，存量不超基线、删除项销账，发布前超限记录清零 | L0 | 阶段 0–7/发布前 | FAIL | 本地 246 文件/0 超限、单元测试通过，但 CI 未调用 `check_code_size.py`；见 `docs/evidence/20261205-nsis-arch/` |
| ARCH-01B | 前端 ESLint、C++ 复杂度/函数规模及 Python 检查已启用并在 CI 留证，阻断超阈值函数 | L0 | 阶段 0/1/6 | BLOCKED | 本地 `npm ci`/`lint`/`check`/`test` 通过；CI `frontend-lint` 已配置待首跑；`.clang-tidy` 已配置未执行 |
| ARCH-01C | 人工职责评审覆盖核心路由/服务/DAO/stores/更新模块，无上帝函数/类、无无意义拆分，问题有整改证据 | L1 | 阶段 2–6/发布前 | BLOCKED | 仅抽样；已发现 `update_service.cpp` 持锁同步网络 I/O，覆盖未完成 |
| DEPS-01 | Fenestra 固定 commit/归档校验生效；干净 CI 不依赖本地未固定工作树，patch 有上游归属 | L0 | 阶段 0/1/6 | NOT_RUN | — |
| PERF-01 | 固定机器/种子下测量启动、首屏、bootstrap、列表、打印/PDF、包体和内存，达到阶段 0 冻结的中位数/P95 预算或有书面例外 | L1/L2 | 阶段 0/1–6 | NOT_RUN | 先测 1.x，不能编造基线 |
| PRIV-01 | 日志、About 诊断、崩溃报告和证据包的令牌/密码/客户资料/密钥扫描通过；路径/主机/IP/用户名/URL 脱敏且错误码可排障 | L0/L2 | 阶段 0/2/5/6 | NOT_RUN | 脱敏自测和人工抽查均需留证 |
| REL-01 | 最终签名包、semver/build/release_seq、原生清单 guard、线上复核和停止通道/修复版/重装演练 | L4 | 阶段 6 | NOT_RUN | — |

## 7. 风险与应对

| 风险 | 等级 | 应对与回退 |
| --- | --- | --- |
| Vite hash 资源未完整嵌入，出现白屏或 chunk 404 | 高 | 先做资源管线纵切面；通用 manifest + 启动哈希自检 + 浏览器/CTest 双重验证 |
| 改 `app://` 导致 Cookie、Host、CSRF、本地自动登录失效 | 高 | 第一阶段坚持 loopback HTTP 同源；不在本次迁移 origin |
| Svelte 重写改变打印分页或裁剪 | 高 | 打印最后迁移；固定 DOM/CSS 与就绪条件；使用同一规范化种子做 PDF 文本 + 人工双平台验收；不通过则修复新组件，不恢复旧前端 |
| Fenestra 打印/对话框/更新能力与现有行为不等价 | 高 | 先做能力探针并固定提交；缺口在 Fenestra 或新壳原生适配中补测试和修复；未通过不得发布 |
| Windows 漏带 WebView2Loader.dll、运行库混编或版本号丢失 | 高 | 复用 Mote 的复制函数与静态 CRT 设置；干净 VM、NSIS、绿色包和 guard 全部验证 |
| 复制仓库后误推原 remote、误打同名 tag，或把 2.0 发布到 1.x feed/Release | 高 | 阶段 0 逐一检查所有 remote，禁用/改道 release job；使用独立 2.x product/feed/key/Release 和最小权限；FORK-01 未通过不得打发布 tag |
| 两仓后续各自修改，安全修复和数据库行为逐渐分叉 | 中 | 接受“各自更新”的边界，不承诺双向合并；关键安全修复逐案人工移植、补测试并记录；2.0 不承担 1.x 数据兼容义务 |
| 2.0 与 1.x 共用 AppId、数据目录、实例锁或端口，导致互斥、抢库或打开对方页面 | 高 | 阶段 0 固定全新身份和动态端口策略；COEX-01 验证同时运行、二次启动和退出；不能只改显示名 |
| 三形态共用 Fenestra product/channel 游标，不同清单互相触发 ReplayDetected 或降级拒绝 | 高 | 每形态独立 manifest URL、product/channel 和状态存储；UPD-05 验证交叉检查与升级；发布工具校验序号单调 |
| 绿色版缺少 Windows zip 解包、整树替换遗忘/删除 EXE 旁 `data\`，或运行中 EXE/DLL 导致 rename 失败 | 高 | 阶段 5 先做真实进程探针；补齐安全解压/布局校验、受保护目录迁移及必要的外部辅助更新进程；验证 Zip Slip、回滚、锁、杀软和 relaunch，未通过不得发布绿色自动更新 |
| NSIS 参数、安装路径或版本回读配置错误，导致假成功/装错目录 | 高 | 使用 `make_nsis_strategy()` 的完整校验，冻结实际 NSIS 脚本参数；在中文+空格路径和真实交互桌面验证退出码、文件版本和 relaunch |
| macOS 把 DMG 当更新 zip，或 App Translocation/签名导致替换路径错误 | 高 | DMG 仅用于首装，更新使用含 `.app` 的 zip；arm64 签名/公证/Gatekeeper/真实 relaunch 全验 |
| About 与主界面更新状态不一致，或关于窗重复打开/关闭后悬空 | 中 | 单一 UpdateService 状态源；复用框架窗口；双平台连开、关闭重开、更新中刷新和退出验收 |
| 旧前端/旧壳/旧更新代码残留，构建仍可走回退分支或请求旧 feed | 中 | 不设双轨开关；阶段 7 删除 target、脚本、guard 和测试，包内容扫描旧 URL/密钥/action；原仓保留唯一旧版实现 |
| TypeScript 类型与真实响应不一致 | 中 | 类型按真实响应和 409 字段建立；契约测试扫描调用；关键流程用真实服务 E2E，而不是只 mock |
| npm 依赖供应链或 Vite 开发代理引入安全问题 | 中 | 提交 lockfile、CI 使用 `npm ci`、固定版本、审查依赖脚本；代理只用于开发，生产仍走现有 Host/CSP/CSRF |
| 重构范围蔓延为视觉/交互 redesign | 中 | 明确不做视觉改版、不换组件库、不重写仍稳定的 core/DB/API；新需求另排 |
| 多实例语义被框架单实例改变，或不同绿色副本误共享状态；同代不同数据根仍共用 Cookie/更新游标 | 高 | 阶段 0 冻结“单桌面实例”或“稳定身份多实例隔离”；INST-01 覆盖不同数据根、NSIS/绿色副本、移动目录、WebView 存储、锁/心跳和并发更新；不能用 1.x/2.0 的 COEX 结果代替 |
| 网络版被当成桌面模式的附属参数，正式包、服务账户、守护和升级责任不清 | 中 | NET-01 与部署文档先冻结交付边界；独立 server 不注入 local token、不使用桌面更新链；明确支持平台、服务账户、权限、Host/防火墙、备份、停服升级和并发上限 |
| SQLite 在线恢复与 WAL/读连接/心跳/会话/资源文件相互影响，出现混合状态或恢复后实例失联 | 高 | DATA-03 冻结合同并做并发、ATTACH、COMMIT、pre-restore、IO/磁盘故障注入；恢复期间串行化写入，恢复后重写心跳、失效会话、明确 `assets/` 语义并验证重启 |
| 缺少量化性能预算，框架启动和前端体积退化到发布后才发现 | 中 | 阶段 0 先测 1.x 固定种子/机器基线，冻结中位数/P95、样本量和冷/热口径；PERF-01 持续比较启动、首屏、查询、打印/PDF、包体和内存，例外需书面批准 |
| 日志、About 诊断、崩溃上报或测试证据泄露 token、密码、客户资料、内网地址和密钥 | 高 | 统一脱敏和最小字段；PRIV-01 做规则自测、诊断包清单审查和证据扫描；发现泄露立即停止分享并轮换相关凭据 |
| 更新检查/下载持锁执行同步网络 I/O，About 状态查询被阻塞，迟到回调污染状态 | 中 | 状态锁只保护快照，网络任务在锁外执行并支持取消/序号；About 始终读取一致快照；增加慢网、重复检查、取消和退出竞态测试 |
| 旧 `DEVCARD_*` 环境变量/配置把 2.0 指向 1.x 数据库，或旧备份被手动复制后恢复 | 高 | 使用 `DEVCARD2_*` 并默认忽略旧变量；备份恢复前校验独立 application id/schema；IDENT-01、DATA-02 验证旧环境和手动复制旧备份均不能覆盖 2.x 数据 |
| 继续通过 `unins000.exe` 猜测安装形态，导致 NSIS 数据写入程序目录或选错 product/feed | 高 | 由打包清单/启动参数显式提供 distribution、data mode 和 update product；IDENT-01 检查实际路径与清单，不能只看安装成功 |
| 桌面进程模型与更新/端口设计不一致，等待不存在的服务子进程或误杀独立网络版 | 高 | 桌面端固定为 Fenestra 主进程内服务；辅助进程按 PID 和实际句柄等待；端口由 bind(0) 回读；WIN-03/06、UPD-03 验证退出和 relaunch |
| Fenestra 跟随浮动工作树，或本地修改没有上游归属，CI/他人无法复现 | 中 | 固定 commit + 归档 SHA256/子模块；patch 记录上游 issue/PR 和移除条件；DEPS-01 在干净环境验证 |
| 单文件膨胀、上帝函数/类使重写再次失控 | 中 | 500 行硬限制 + 函数/类职责判据 + CI/评审；存量基线禁止增长，保留文件按期拆分，发布前清零；ARCH-01 不通过不得发布 |

## 8. 完成定义

本次重构达到以下条件才算完成：

1. 浏览器/局域网版与桌面版共用同一套 Svelte 前端和现有 HTTP API，所有保留业务流程有规范化种子对照验证。
2. macOS arm64 与 Windows x64（NSIS + 绿色版）均使用 Fenestra 唯一壳完成构建、测试、打包和真机关键路径验收。
3. 打印、文件桥、2.x 备份恢复、本地自动登录、退出和中文路径没有阻断性回归。
4. 2.0 空库初始化成功，不读取或导入 1.x 数据/备份；1.x 与 2.0 同时运行时身份、端口、锁和数据互不干扰；INST-01 证明同代多实例行为符合阶段 0 决策。
5. 三种产物均在首版发布前完成真实 2.x→2.x 更新演练，通过验签、下载校验、安装、relaunch、数据保留和失败恢复；P 轨道由签名 RC 复核。更新状态查询不被慢网检查/下载阻塞，下载文件类型与 NSIS/绿色/macOS 产物一致。
6. 发布测试、资源完整性检查、API 契约测试、CI 和 Fenestra 原生清单 guard 全部通过；旧 v2/appcast/Sparkle/旧壳不再进入 2.0 产物。
7. 默认构建与打包文档可被另一位开发者按步骤复现，Fenestra 及外部工具版本固定，不依赖本机未固定的工作树。
8. 旧前端、旧壳和旧更新实现已从新仓删除；原仓 1.x 不执行该删除，两仓没有持续合并义务。
9. 新仓 `VERSION.txt=2.0.0`、build/release_seq、tag、remote、CI、key id 和三类 2.x feed 一致，FORK-01、UPD-05 通过；原仓 1.x 数据与更新通道不受影响。
10. 关键阶段结论、故障判据和未验证项已同步到新仓 `experience-library/INDEX.md` 与对应 lessons；完整证据归档在新仓 `docs/`。
11. **ARCH-01A/B/C 全部通过**：所有手写源码、测试、脚本和 Svelte 文件 ≤500 行，CI 规模检查生效；函数/类复杂度门禁生效；人工职责评审无阻断项。`code_size_baseline.json` 中保留项已拆分、删除项已销账，发布前无超限记录。
12. **IDENT-01、DATA-02、DATA-03、FUNC-01、DEPS-01、NET-01、PERF-01、PRIV-01 通过或有明确的书面批准边界**：旧环境/旧配置不串库，旧备份不能覆盖 2.x 数据，在线恢复一致性和备份资源范围明确，隐藏功能契约全部有测试，Fenestra 依赖可在干净 CI 复现，网络版达到承诺边界，性能无未批准退化，诊断与证据脱敏合格。
13. 当前未提交工作区的归属和迁移范围已由用户确认；保全归档仍可定位，未发生未授权的 reset、clean、覆盖或推送。若决定暂缓建新仓，发布门禁中的“新仓 remote/feed/CI”事项必须保持未完成，不能在原仓误发 2.0 到 1.x 通道。

## 9. 明确不做

- 不重写 `core` 中仍被使用的 DAO、SQL、基础 schema、2.x 备份和 Excel 解析；不承诺兼容或迁移 1.x 数据库、配置、备份和更新状态。
- 不改变保留的 `/api/*` 路径、请求/响应字段、状态码、CSRF 校验语义和权限顺序；仅按 §0.3/§2 修改 Cookie/本地存储的名称或作用域以隔离 1.x，不借此放宽安全策略。旧更新 API 可随旧更新实现删除。
- 不把设备/用户/打印 CRUD 改为 Fenestra IPC。
- 不引入 SvelteKit、服务端渲染、新路由库或重型 UI 组件库。
- 不做与换框架无关的视觉 redesign，不改变打印模板和核心交互习惯。
- 不把 About 再做成一套 Svelte 页面；不实现旧 v2、灰度、强更、跳过和 install ID 分桶；不新增 Linux、macOS Intel/Rosetta 或其他架构发布承诺。
- 不保留新旧前端、双桌面壳或双更新链运行开关；不承诺两仓持续双向同步，不替原仓执行版本、tag、CI、feed 或发布配置变更。
- 不提交真实数据库、客户资料、Logo、签名私钥或更新密钥。

<!-- 代码与资料引用 -->
[devcard]: file:///Users/lin/Projects/dev_card_cpp
[build-txt]: file:///Users/lin/Projects/dev_card_cpp/BUILD.txt
[test-publish-release]: file:///Users/lin/Projects/dev_card_cpp/tools/release/test_publish_release.py
[core-dir]: file:///Users/lin/Projects/dev_card_cpp/core
[server-dir]: file:///Users/lin/Projects/dev_card_cpp/server
[fenestra]: file:///Users/lin/Projects/fenestra
[mote]: file:///Users/lin/Projects/mote
[routes-assets]: file:///Users/lin/Projects/dev_card_cpp/server/src/routes_assets.cpp
[server-cmake]: file:///Users/lin/Projects/dev_card_cpp/server/CMakeLists.txt
[web-assets-header]: file:///Users/lin/Projects/dev_card_cpp/server/src/web_assets.h
[web-assets-check]: file:///Users/lin/Projects/dev_card_cpp/server/src/web_assets_check.cpp
[server-cpp]: file:///Users/lin/Projects/dev_card_cpp/server/src/server.cpp
[security-handlers]: file:///Users/lin/Projects/dev_card_cpp/server/src/security_handlers.cpp
[webview2-clean-test]: file:///Users/lin/Projects/dev_card_cpp/packaging/windows/test_webview2_clean_vm.ps1
[test-api-contract]: file:///Users/lin/Projects/dev_card_cpp/tests/test_api_contract.cpp
[mote-native-cmake]: file:///Users/lin/Projects/mote/native/CMakeLists.txt
[root-cmake]: file:///Users/lin/Projects/dev_card_cpp/CMakeLists.txt
[cmake-presets]: file:///Users/lin/Projects/dev_card_cpp/CMakePresets.json
[package-dir]: file:///Users/lin/Projects/dev_card_cpp/tools/package
[devcard-iss]: file:///Users/lin/Projects/dev_card_cpp/packaging/windows/DevCard.iss
[ci-yml]: file:///Users/lin/Projects/dev_card_cpp/.github/workflows/ci.yml
[readme]: file:///Users/lin/Projects/dev_card_cpp/README.md
[deployment-doc]: file:///Users/lin/Projects/dev_card_cpp/docs/部署文档.md
[compare-pdf]: file:///Users/lin/Projects/dev_card_cpp/tools/print/compare_pdf_text.py
[manifest-v2]: file:///Users/lin/Projects/dev_card_cpp/tools/release/manifest_v2.py
[package-macos]: file:///Users/lin/Projects/dev_card_cpp/tools/package/package_macos.sh
[package-windows]: file:///Users/lin/Projects/dev_card_cpp/tools/package/package_windows.ps1
[experience-index]: file:///Users/lin/Projects/dev_card_cpp/experience-library/INDEX.md
