# SimpleSexingPP (简单性爱 P+)

A clean-room, open-source, **zero-ESP, zero-PEX** SKSE plugin inspired by the workflow of classic quick-start SexLab utilities, rebuilt from scratch natively for **SexLab Framework P+ 2.x** and **SKSE Menu Framework 3.x**.

一个从零重写的开源、**无 ESP、无 PEX** 纯 SKSE 插件，原生适配 **SexLab Framework P+ 2.x** 与 **SKSE Menu Framework 3.x**。无任务、无存档脚本污染，随时装卸。

---

## Minimal Requirements / 极简前置

1. **SKSE64** (SE / AE / VR)
2. **Address Library for SKSE Plugins**
3. **SexLab Framework P+ 2.x** (`SexLab.esm`)
4. **SKSE Menu Framework 3.x** (`SKSEMenuFramework.dll`)

> No ESP/ESL plugin slot used. No Papyrus scripts, no PapyrusUtil, no UIExtensions, no SkyUI MCM required.
> 不占用任何插件槽位，无任何 Papyrus 脚本，不需要 PapyrusUtil、UIExtensions 或 SkyUI MCM。

---

## Features / 功能特性

- **Crosshair Quick Start / 准星快开**
  - Aim at an NPC → **Start Animation** or **Start with Tags**.
  - Aim at nothing → **Masturbate (Solo)** or **Masturbate with Tags**.
- **Actor Queue (up to 5 NPCs) / 多人队列（最多 5 人）**
  - Add/remove NPCs via crosshair, view live health/load status, clear queue.
  - **Summon to Me / 召唤到身边**：pure teleport in an arc in front of you — **zero AI package overrides**, zero follower pollution.
  - Launch **With Player** (Player + 1–4 NPCs) or **NPC Only** (1–5 NPCs), with or without tags.
- **Native SexLab P+ Tag & Furniture Control / 原生 P+ 标签与家具控制**
  - Clickable quick-tag chips (`Off` → `+Include` → `-Exclude` → `Off`) with automatic wrapping and localized display labels.
  - **Custom Display Labels / 自定义按钮备注名**：pin custom tags with your own display name directly inside the popup (or using `tag=Label` syntax in Settings / `config.json`) while always sending the exact English tag to SexLab P+.
  - In-popup **Edit Buttons / 管理按钮** mode to remove any quick-tag button with one click.
  - Full SexLab P+ tag syntax (`Tag1, ~OrTag, -ExcludeTag`).
  - Furniture mode: `Disabled` / `Allowed` / `Preferred`.
  - Optionally use crosshair object (bed/chair/table) as scene center.
- **Open Bilingual & Community Localization / 中英双语与开放翻译**
  - Built-in English (`en`) and Simplified Chinese (`zh_CN`).
  - Switch languages live in `F1 → Simple Sexing P+ → Settings` and hot-reload JSON packs without restarting Skyrim.
  - See [TRANSLATING.md](TRANSLATING.md) to add your own language!

---

## Controls / 操作说明

- Default hotkey: `;` (Semicolon) — rebindable inside **SKSE Menu Framework (`F1`) → Simple Sexing P+ → Settings**.
- Press `ESC` or the hotkey again to close the popup.

---

## Building from Source / 从源码编译

This project is 100% self-contained using CMake `FetchContent` (no manual vcpkg or `COMMONLIB_SSE_FOLDER` setup required).

Requirements:
- Visual Studio 2022 / 2026 Build Tools (C++23, MSVC)
- CMake 3.24+
- Ninja

```powershell
cmake --preset release
cmake --build --preset release
```

Output DLL: `build/release/SimpleSexingPP.dll`.

---

## License & Credits / 开源协议与致谢

- Licensed under the [MIT License](LICENSE).
- Uses [CommonLibSSE-NG](https://github.com/QTR-Modding/CommonLibSSE-NG) (MIT) and [SKSE Menu Framework 3 API](https://github.com/QTR-Modding/SKSE-Menu-Framework-3-API) (MIT).
- Contains zero code or assets from legacy SexLab Simple Sexing.
