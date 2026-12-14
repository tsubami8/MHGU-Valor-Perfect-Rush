# MHGU 英勇片手剑 · 致命连击

英勇状态下后跳，松开 X+A，再单按 X 发动致命连击。看准红光按 X 接下一段，白色闪光与英勇太刀 GP 的「叮」声表示精准输入成功。最后一段直刺的 X、A 派生可独立选择。

适用于 Windows 版 MHGU Recomp 0.21.2、Forge 2.0.0、MHGU 1.4.0。完整操作与三档动作值见[使用说明](使用说明.md)。

## v1.1.15 预览版

[下载 JR-1.1.15-preview.zip](https://github.com/tsubami8/MHGU-Valor-Perfect-Rush/releases/download/v1.1.15-preview/JR-1.1.15-preview.zip) · [预览版使用说明](preview/使用说明.md)

本版为 JR 各段攻击增加跟随剑尖和盾臂的残光，并支持原版扩展震动插件。退出游戏后将安装包里的「23-功能-勇片JR」合并到现用 JR 目录，只启用一份。已有原版扩展震动的玩家可以直接保留。

预览版插件源码位于`preview/source/`。使用 Zig 编译时，在该目录运行 `py -3 build_native.py --ground-test --out valor_perfect_rush.nro`，搭配同版安装包中的 ARC 使用。根目录的构建器和下方安装步骤对应稳定版 v1.1.5。

## 稳定版 v1.1.5 下载与安装

在含有 `build_mod.py` 的目录中打开 PowerShell。构建器从你的本地资源生成 `ValorPerfectRush-v1.1.5.zip`。将生成的 ZIP 解压到 `MHGURecomp/mods`，目录应为 `mods/ValorPerfectRushPreview/romfs`。升级时覆盖现用模组文件夹，重启游戏。

### 已安装完整 v1.1.2、v1.1.1、v1.1.0、v1.0.0 或 v0.9.3

此路径仅需 Python 3，使用原安装中的 `romfs` 和 `source` 文件，以及 GU 原版片手剑刃风数据。按实际位置修改示例路径。

```powershell
py -3 build_mod.py --upgrade-from "D:/MHGURecomp/mods/ValorPerfectRushPreview" --romfs "D:/MHGURecomp/data/romfs"
```

### 首次安装

测试环境为 Windows、Python 3.12、NumPy 2.3.5 和 Pillow 13.0.0。可使用虚拟环境安装依赖。

```powershell
py -3.12 -m venv .venv
.venv/Scripts/python -m pip install -r requirements.txt
```

准备下列三处本地输入。构建器会在冰原和曙光的提取目录中按文件名递归查找，每个文件保留一个副本。

| 输入 | 所需文件 |
| --- | --- |
| GU | MHGU Recomp 的 `data/romfs`，其中包含原版片手动作库、男装 001 身体、太刀和大剑音库 |
| 冰原 | 片手剑动作库 `hm/wp/wp01/mot/w01_00/w01_00.lmt`，以及 `pl/m_equip/pl001_0000/body/mod/m_body001_0000.mod3` |
| 曙光 | `natives/STM/player/mot/plw_ShortSword_100.motlist.528`，以及 `natives/STM/vfx/mtu/` 下的四张贴图 |

四张贴图为 `tex_0004_cm_04_0004_ALBA.tex.28`、`tex_0004_cm_04_0051_ALPG.tex.28`、`tex_0004_cm_04_0063_ALBA.tex.28`、`tex_0004_cm_05_0052_MSK4.tex.28`。从 Steam PC 版文件提取时使用已安装补丁中的最新版本。冰原资源来自游戏的 chunk 文件，曙光资源来自 PAK 文件。曙光的文件列表及格式资料见 [MonsterHunterRiseModding](https://github.com/mhvuze/MonsterHunterRiseModding)。

```powershell
.venv/Scripts/python build_mod.py --romfs "D:/MHGURecomp/data/romfs" --world "D:/extracted/Iceborne" --rise "D:/extracted/Sunbreak"
```

构建器会检查生成的插件和三个 ARC 内每项资源的 SHA-256。已有输出包时，可用 `--out` 指定新文件。生成文件在当前目录，游戏存档与游戏本体均无需写入。

## 游戏内设置

按 `Insert` 打开 Forge，展开 **Plugin UI → 英勇片手剑 · 致命连击**。可设置「动作值」「X 派生」和「A 派生」。选择自动保存，从下一套致命连击开始生效。X 默认「冰原」，可改为「无」或「GU」。A 默认「曙光」，可改为「无」或「GU」。

## 开发

`source/` 包含 Forge 插件与招式测试，`tools/` 负责本地动作重定向、判定表、音效和闪光。构建包中的插件模板为本地资源预留了空的数据区。要修改 C 源码，可在生成的完整安装包内使用配套头文件，在 `source/` 目录运行 `python build_native.py --ground-test --zig <zig路径> --out valor_perfect_rush.nro`。

构建器使用了 [REasy](https://github.com/seifhassine/REasy) 和 [MHW Anim Tools](https://github.com/wowo-dot/mhw-anim-tools) 的部分读取器。各自的 MIT 许可与版权声明随附在 `tools/vendor` 中。
