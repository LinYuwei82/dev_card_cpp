# DevCard 长期经验索引

| 日期 | 项目 | 问题 | 结论指针 | 仓库文档路径 |
| --- | --- | --- | --- | --- |
| 2026-12-05 | devcard 2.0 / CI | macOS runner 默认 Xcode 16.4 不暴露 `std::stop_token`；必须显式切到 Xcode 26 并留版本日志 | [Xcode 条目](projects/devcard/lessons.md#macos-ci-必须显式选择-xcode-版本) | `.github/workflows/ci.yml` · run 47528156855 |
| 2026-12-05 | devcard 2.0 / CI | clang-tidy 存量违规用基线棘轮先绿后清零；配置/编译错误不得写入基线 | [基线棘轮条目](projects/devcard/lessons.md#复杂度门禁先建基线棘轮再逐步清零) | `tools/verify/tidy_gate.py` · `tidy_baseline.json` · ARCH-01B |
| 2026-12-05 | devcard 2.0 / NSIS | macOS 交叉编译含中文的 NSIS 脚本必须固定 UTF-8 locale，否则会 `Bad text encoding` 或 `bad_alloc`；编译通过只算 L0 | [NSIS 编码条目](projects/devcard/lessons.md#macos-交叉编译-nsis-必须固定-utf-8-locale) | `packaging/windows/build_nsis.sh` · `devcard2.nsi` · 方案 NSIS-01/02 |
| 2026-12-05 | devcard 2.0 / SQLite | 备份身份和 SQL 事务不能证明在线恢复安全；先冻结表、会话、心跳、审计和 assets 合同，再做并发与故障注入 | [在线恢复条目](projects/devcard/lessons.md#sqlite-备份身份校验和事务不等于在线恢复安全) | 方案 §2 决定 12、§6.6A、DATA-03 |
| 2026-12-05 | devcard 2.0 / 多实例 | 1.x/2.0 代际隔离不等于两个 2.0 实例隔离；先选单桌面实例或稳定身份多实例策略，Cookie/WebView/锁/state 才能正确设计 | [同代多实例条目](projects/devcard/lessons.md#代际隔离不等于同代多实例隔离) | 方案 §0.3 第 7–8 项、INST-01/NET-01 |
| 2026-12-05 | devcard / 并行重构 | 大规模未提交实现先保全再接管；含未跟踪文件的快照必须用临时索引和 blob 哈希校验，旧方案中的“待新增”要重新核实 | [工作区接管条目](projects/devcard/lessons.md#大规模未提交重构先保全再接管不能按旧基线覆盖) | 方案文首“现状边界”、§3.6、§8 第 13 项 |
| 2026-12-05 | devcard 2.0 / 验收 | 性能先测 1.x 再冻结中位数/P95；诊断、崩溃和证据包必须默认脱敏，扫描不能替代人工抽查 | [性能与隐私条目](projects/devcard/lessons.md#性能日志和证据验收必须量化且默认脱敏) | 方案 §0.3 第 9–10 项、§6.7、PERF-01/PRIV-01 |
| 2026-12-05 | devcard 2.0 / fenestra | v2.2：打印/绿色更新先做风险纵切；旧环境变量、NSIS 形态、进程模型、build/release_seq 和备份身份都要隔离；当前更新安装与 NSIS 尚未闭环 | [风险探针条目](projects/devcard/lessons.md#高风险壳层能力要在业务页面全量重写前做纵切) · [独立首版条目](projects/devcard/lessons.md#独立首版重写要同时切断旧数据旧更新和旧实例身份) | `docs/重构方案-Fenestra-Svelte-Vite.md` §0.2–0.3、§3.6、阶段 0.5、IDENT-01/DATA-02/UPD-03 |
| 2026-12-05 | devcard 2.0 / 跨项目 | 单文件 ≤500 行还不够，必须同时禁止上帝函数/类；ARCH-01A 行数/CI、B 复杂度、C 人工职责分别验收 | [规模与职责条目](projects/devcard/lessons.md#500-行限制必须与上帝函数上帝类同时检查) | `tools/verify/check_code_size.py` · `tools/verify/code_size_baseline.json` · 方案 §3.5、ARCH-01A/B/C |
| 2026-12-05 | devcard 2.0 / fenestra | 独立首版须切断旧数据、Cookie/端口串用和旧更新；三产物游标隔离，绿色整树替换先保护数据 | [独立首版条目](projects/devcard/lessons.md#独立首版重写要同时切断旧数据旧更新和旧实例身份) | `server/src/sessions.cpp` · `fenestra/updater/src/updater.cpp` · `apply.cpp` · `docs/重构方案-Fenestra-Svelte-Vite.md` §2、§6.5、COEX-01/UPD-05 |
| 2026-12-05 | devcard 1.x / 2.0 | 复制仓库独立发版时，先隔离 remote、tag、CI、feed、安装身份；2.0 最终不继承 1.x 数据 | [两仓分叉条目](projects/devcard/lessons.md#两仓分叉先隔离发布与数据身份再改-ui) | `VERSION.txt` · `BUILD.txt` · `tools/package/` · `packaging/windows/DevCard.iss` · `docs/重构方案-Fenestra-Svelte-Vite.md` §0.1、FORK-01 |
| 2026-12-04 | devcard | Vite hash 资源不能沿用固定文件嵌入清单 | [资源管线条目](projects/devcard/lessons.md#vite-hash-资源不能沿用固定文件嵌入清单) | `cmake/embed_web.cmake` · `server/src/routes_assets.cpp` · `docs/重构方案-Fenestra-Svelte-Vite.md` 阶段 1 |
| 2026-12-04 | devcard / fenestra | 切换 `app://` 可能破坏本地免登、Cookie、CSRF 与 Host 校验 | [同源回环条目](projects/devcard/lessons.md#桌面-origin-变更不是纯壳改动) | `server/src/routes_assets.cpp` · `server/src/guards.cpp` · `docs/重构方案-Fenestra-Svelte-Vite.md` 架构决定 |
| 2026-12-04 | devcard | 打印迁移不能只看页面 CRUD 是否正常 | [打印高风险条目](projects/devcard/lessons.md#打印迁移必须按独立产品链路验收) | `web/js/print.js` · `server/src/routes_print.cpp` · `tools/print/compare_pdf_text.py` |
| 2026-12-04 | devcard | 发布测试仍断言旧 tag 前缀，3 条失败属于存量测试漂移 | [发布测试归因条目](projects/devcard/lessons.md#测试失败先核对产品规范再归因) | `tools/release/test_publish_release.py` · `tools/release/publish_release.sh` |
| 2026-12-04 | devcard / fenestra | Fenestra About 可品牌化并桥接更新状态，但更新动作由应用负责 | [About 迁移条目](projects/devcard/lessons.md#fenestra-about-是展示与动作宿主不是更新状态机) | `fenestra/include/fns/kernel/about.h` · `docs/重构方案-Fenestra-Svelte-Vite.md` 阶段 5.2 |
| 2026-12-04/05 | devcard 2.0 / fenestra | 2.0 直接使用 Fenestra 原生更新；build、semver、release_seq 分离，三 product 独立，NSIS/绿色/macOS 策略分别验证 | [更新迁移条目](projects/devcard/lessons.md#更新框架替换先固定产品边界产物身份与安装语义) | `fenestra/updater/` · `docs/重构方案-Fenestra-Svelte-Vite.md` §0.2、§5.3、§6.5 |
| 2026-12-04 | devcard | 体检“全绿”必须绑定提交、平台、测试数量和未验证项 | [验证边界条目](projects/devcard/lessons.md#验证结论必须绑定版本平台与实际测试数) | `BUILD.txt` · `CMakePresets.json` · `docs/重构方案-Fenestra-Svelte-Vite.md` §1.1、§6（Windows/真机 L0–L4、T/P 更新轨道、证据归档） |
