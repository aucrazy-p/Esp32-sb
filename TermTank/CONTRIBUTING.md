# 参与 TermTank

在仓库根目录运行项目已有的验证流程。界面和交互改动可先用[宿主模拟器](sim/README.md)复查，再按[测试说明](tests/README.md)运行受影响的回归。固件构建优先使用 EIM 管理的现有 ESP-IDF 环境。涉及硬件的结论请附板型、硬件版本、固件提交及实测步骤。

## 构建配置

[config/](config/) 存放固件版本、依赖锁、分区表和公共默认配置。ESP-IDF 先加载 `config/sdkconfig.defaults`，再应用板型目录中的 `sdkconfig.defaults`。启用 `TT_CRASH_CHECKS` 时，最后加载 `config/sdkconfig.defaults.crash_checks`。

不同板型请使用独立的构建目录和 `sdkconfig` 文件，详见[移植指南](docs/porting.md)。

## 文档检查

使用 Python 3.11 或更高版本运行 `python tools/doclint.py --all`，检查 Git 跟踪的 Markdown 文档。新文件可直接用 `python tools/doclint.py 文件路径` 检查。脚本仅依赖标准库。

在仓库根目录运行以下命令，启用提交时的暂存文档检查。

```sh
python -m pip install pre-commit
python -m pre_commit install
```

公共规则见 [`.doclint.toml`](.doclint.toml)。如需检查个人用户名、主机名等私有信息，将 [示例配置](.doclint.local.toml.example) 复制为 `.doclint.local.toml` 并替换示例值。此文件由 Git 忽略，仅供本地检查使用。

## 提交

一个提交只包含一个逻辑改动。使用 [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/)，标题采用 `<type>(<scope>): <description>`，其中范围可省略。描述用英文小写开头的祈使句，标题不超过 72 字符，末尾无句号。涉及兼容性变更时按规范标记，并在正文说明影响。

默认用名称、类型、常量和控制流表达意图。注释可记录许可声明、外部依赖的非显然约束、必要的工具指令、调用者需要的公开接口契约，或代码无法表达的限制所对应的问题链接。

## 贡献板型

已有驱动和布局的设备提供板级配置。新的控制器提供可复用驱动。新的屏幕外形或交互方式需先评审布局或交互设计。用原理图和厂商官方示例核对硬件参数，记录示例版本与相关源码位置。

提交板型适配时按[移植指南与 PR 检查清单](docs/porting.md)附模拟器截图、控件几何检查结果及实机记录，并列出未测项。更新[板型支持表](docs/boards.md)时，支持等级应与对应 `board.json` 的 `support` 一致。

| 等级 | 验证要求 |
| --- | --- |
| Official | 项目维护，每个版本有实机验证。 |
| Community | 社区维护，由贡献者提供实机验证记录。 |
| Experimental | 可编译，模拟器检查通过，实机验证尚未完成。 |
