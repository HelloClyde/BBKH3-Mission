# 《使命》H3 高清触屏版 · R11

步步高 H3 V2.00 中学桌面移植层。游戏按 480×272 逻辑坐标处理触控，在 800×480 屏幕上居中绘制 800×453 的画面。支持机身按键、触控、小地图和存读档。

[下载最新版](https://github.com/HelloClyde/BBKH3-Mission/releases/latest)

- 首次安装请下载 **BBKH3-Mission-full.zip**，解压得到「使命.bua」、Mission 资源目录、安装说明与字体许可。
- 机器已有 HD02 时，只需下载 **BBKH3-Mission.bua**。两个版本的程序内容相同。
- 开发者可下载源码或克隆仓库。详见[来源与许可](NOTICE.md)。

![主菜单，H3 模拟系统服务截图](docs/title.png)
![城外草原，模拟系统服务三怪测试截图](docs/grass.png)

## 在 Windows 上构建

使用 Git、PowerShell 7、Python 3.12 和支持中文的字体。SDK 脚本安装 MIPS GCC 15.2.0。首次准备需要联网获取固定版本的上游依赖。

```powershell
git clone --recurse-submodules https://github.com/HelloClyde/BBKH3-Mission.git
cd BBKH3-Mission
$env:PYTHONUTF8 = '1'
python -m pip install -r sdk/requirements-test.txt
python -B prepare.py
$env:H3_TOOLCHAIN = ./sdk/scripts/setup-toolchain.ps1
python -B build.py
python -B test_mxu.py
```

已有 Git 检出可运行 `git submodule update --init sdk`。源码 ZIP 不含 SDK，见[构建与验证](docs/build.md)。默认图标由 SDK 生成，可自备 `inputs/icon.png`。缺少微软雅黑时请将 `H3_FONT` 环境变量设置为中文字体文件路径。

## 安装与操作

1. 使用完整包里的 Mission 目录，或按[资源转换说明](docs/build.md)生成。将 `MISSION.HD` 放入设备的 `D:\Mission\`，预留 410 MiB。首次更新前备份存档和配置。
2. 用 [H3 系统卡管理器](https://github.com/HelloClyde/BBKH3-CardManager) 安装下载或构建得到的 BUA（编号 276）。安全弹出系统卡，装回机器后开机，在「工具」中启动。已有相同资源的 R2 至 R10 用户只需更新 BUA。
3. 点触地面移动，拖动连续行走。默认左键普攻、Home 魔法、右键交互、搜索打开菜单。菜单中左右切换，Home 确认，搜索返回。可在「设置 → 机身按键」修改战斗键。
4. 存档后正常退出。存档和配置在资源目录中，游戏运行时避免电脑同时写入数据盘。如 MXU 引起显示异常，在同目录新建空文件 `NO_MXU.TXT` 后重新启动。

本地验证覆盖模拟系统服务下的启动、存读档、战斗、退出和 MXU 颜色转换。真机速度、声音与全部剧情未验证。CI 使用 HD02 运行模拟存读档测试并生成完整安装包。
