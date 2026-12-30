# 构建与验证

## 依赖

[SDK](https://github.com/HelloClyde/BBKH3-SDK/tree/89f797e1350f5f4c9fd01f01afbbf859acce9504) 固定在 `89f797e1350f5f4c9fd01f01afbbf859acce9504`。从源码 ZIP 开始时，在项目根目录执行以下命令后继续 README 中的依赖安装步骤。

```powershell
git clone https://github.com/HelloClyde/BBKH3-SDK.git sdk
git -C sdk checkout --detach 89f797e1350f5f4c9fd01f01afbbf859acce9504
```

`prepare.py` 检出固定的 H2 工程及 GBA 测试工具，通过 H2 的准备脚本生成基础代码和 30 张小地图，再应用 H3 的地址变换和差异补丁。逐一校验 125 个源文件和小地图。生成目录不纳入 Git。修改原生代码后重新准备前请先保存自己的改动。

## CI 打包

在 prepare.py 后、build.py 前运行以下命令即可使用与 CI 相同的 HD02 和图标。运行 build.py 后执行 python -B package.py，输出位于 build/release。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
curl.exe -fL -o build/HD02-inputs.zip https://github.com/HelloClyde/BBKH3-Mission/releases/download/v0.11.0/HD02-inputs.zip
python -B package.py --extract
```

CI 还使用固定版本的 Noto Sans CJK SC 字体。普通构建提供临时制品，版本标签发布同一构建的独立 BUA、完整 ZIP、源码和校验清单。

## 自备资源

已有 HD02 时跳过转换，将文件复制到 `dist/Mission/MISSION.HD` 即可测试。R11 本地测试文件的 SHA-256 为 `3f6234e3219724581ed426829a581c2fc32335304e2890c7d6fcb3e814151287`。

转换工具仅适用于已有 H3 R1 的 `MISSION.PAK`（151229829 字节）和兼容的 PC 2K beta.6 资源 ZIP 的用户。将前者放在 `inputs/`，后者命名为 `inputs/pc.zip`，ZIP 根目录下需有 `data/textures/`、`data/fonts/NotoSansCJKsc-Regular.otf` 与 `data/fonts/OFL.txt`。完成程序构建后，在同一目录运行下列命令。换用其他输入前移走旧的 `build/hdframes` 缓存，保留输出的 `dist/OFL.txt`。本次验证复用已有 HD02，未重新转换整包。

```powershell
python -m pip install numpy zstandard
python -B fonts.py inputs/pc.zip
python -B pack_hd.py inputs/pc.zip
python -B assemble.py
```

## 验证

CI 构建程序并通过 SDK 对比 ELF、BUA 标题、编号、入口、长度及校验值。另用指令模型检查 MXU 输出的 65536 种 RGB565 颜色。CI 运行 test_mission.py 验证启动、存读档和退出。以下模拟测试需本地 HD02，使用内存文件和普通显示路径。

```powershell
python -B test_mission.py
python -B bench_grass.py 3 --device
python -B bench_spawn.py 3 --device
python -B bench_load.py 3 --device --slow
```

本地 Windows 使用 GCC 15.2.0、默认 H3 图标和微软雅黑构建，BUA SHA-256 为 `1d16319c9547992eae4b841cd28a7af7c7220f318f1e633f9e914ed28dca2d49`。字体、图标或依赖版本不同会改变文件哈希。模拟测试通过存档与两次读档、退出、草原三怪 120 帧、分块读取回验、重返地图和慢卡音频测试。模拟读卡延迟不能代表具体 TF 卡。
