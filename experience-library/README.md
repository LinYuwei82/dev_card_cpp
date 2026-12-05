# DevCard 长期经验库

DevCard 仓库内的独立长期记忆小项目，配合项目根目录的 `docs/` 使用。只沉淀可复用的经验、规则与判据，不放业务源码、真实数据、凭据或临时进度。

## 与 `docs/` 的分工

- `docs/`：设计方案、部署手册、发布记录、验收报告和操作细节。
- `experience-library/`：跨会话仍有价值的结论、根因、判据与教训；通过路径和文档链接回指 `docs/`。
- 会话工作树、构建目录和 `dist/` 不是长期记忆位置。重要结论必须在当次工作结束前归档到这里或 `docs/`。

## 结构

```text
README.md                      本文件
INDEX.md                       日期 / 项目 / 问题 / 结论指针 / 仓库文档路径
rules/user-profile.md          长期规则与偏好（仅工作方式类）
projects/devcard/lessons.md    DevCard 经验条目
scripts/check_secrets.py       提交前脱敏扫描（纯标准库）
.githooks/pre-commit           独立克隆时使用的脱敏钩子
```

默认沿用 `lin-notes` 的六段式：**现象 / 日志特征 / 根因 / 修法 / 判据 / 涉及项目**。用户在复盘时明确指定四段，则按 **症状 / 判据 / 根因 / 修法** 记录；仍写入原有项目文件并更新 `INDEX.md`，不另建分类体系。

## 写入规则

1. 只记录已经核实的事实；推断、待验证项和未做的平台验证必须明确标注。
2. 条目优先写“下次如何判断和避免”，不复制大段源码、日志或文档。
3. 每条经验都要能通过 `INDEX.md` 按日期、问题或关键词找到。
4. 代码变化后复核旧条目；已过时的结论标注“已被什么实现替代”，不要静默改写历史。
5. 不记录真实客户资料、数据库内容、Logo、账号、私有地址、人员信息、密钥或签名材料。

## 提交前必须脱敏（硬规则）

任何提交进入本仓库前，必须确认不包含：

- 口令、访问令牌、API 密钥、私钥；
- 账号、SSH 登录口令、Apple ID 及应用专用密码；
- 内网地址、内部主机名、私有仓库地址；
- 员工姓名、联系方式等个人信息。

脱敏是提交者的责任，扫描脚本只是兜底；命中即非零退出，必须先清理再提交。

```sh
# 在 DevCard 仓库根目录执行；默认只扫描 experience-library/
python3 experience-library/scripts/check_secrets.py

# 只扫描暂存区中属于经验库的文件
python3 experience-library/scripts/check_secrets.py --staged

# 扫描指定文件
python3 experience-library/scripts/check_secrets.py experience-library/INDEX.md
```

## Git hooks

### 当前作为 DevCard 子目录

DevCard 已使用 `core.hooksPath=tools/hooks`，原有钩子负责 BOM、公钥等检查。不要把它改成 `experience-library/.githooks`，否则会绕过现有门禁。

在仓库根目录把以下调用加入 `tools/hooks/pre-commit`，必须放在公钥检查等“缺少本机密钥就提前 `exit 0`”的分支之前（当前已放在门禁 1 之前）：

```sh
python3 "$REPO_ROOT/experience-library/scripts/check_secrets.py" --staged || exit 1
```

扫描器只处理 `experience-library/` 内的变更，不会把业务测试中的假凭据、公钥夹具或第三方依赖误判为经验库泄漏。

### 如果将经验库独立 clone 成仓

进入经验库仓库根目录后，第一件事执行：

```sh
git config core.hooksPath .githooks
```

`core.hooksPath` 是本地 Git 配置，不会随仓库分发；换机器或重新 clone 后必须重新设置。独立仓库的 `.githooks/pre-commit` 直接调用自身 `scripts/check_secrets.py --staged`。

### 验证钩子确实生效

不要为了验证而真的提交测试文件。使用临时假敏感文件并手动执行扫描器即可：

```sh
tmp=$(mktemp "${TMPDIR:-/tmp}/devcard-secret-check.XXXXXX.md")
printf 'password%s test123\n' ':' > "$tmp"
python3 experience-library/scripts/check_secrets.py "$tmp"
# 预期：输出 [凭据赋值]，退出码非 0
rm -f "$tmp"
```

若验证真实 pre-commit，可在临时分支暂存假文件后尝试提交，确认被拦截，再取消暂存并删除；不得把测试文件留在工作区或提交历史中。
