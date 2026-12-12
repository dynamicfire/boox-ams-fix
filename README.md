# Boox AMS NullPointerException Fix

> 修复文石固件 4.1 及以后版本上 Magisk App 卡在启动画面的问题
>
> Fix the Magisk app stuck at its splash screen on Boox firmware 4.1 and later

[![Firmware](https://img.shields.io/badge/Firmware-4.1%2B-orange)]()
[![Magisk](https://img.shields.io/badge/Magisk_Module-v2.0-brightgreen)]()

**[中文](#中文) | [English](#english)**

---

# 中文

## 问题

文石固件 4.1 及以后的版本上，Magisk App 卡在启动画面无法进入主界面。Root 本身正常工作（`su -c id` 返回 uid=0），只有管理界面不可用。

已知受影响设备：

| 设备 | 固件 | 状态 | 来源 |
|------|------|------|------|
| Boox P6 Pro 小彩马 | 4.3.1 | ✅ v2.0 实机验证 | 作者 |
| Boox P6 Pro 小彩马 | 4.1.1 | ✅ v2.0 生成的 jar 与 v1.0 逐字节相同 | 作者 |
| Boox Go Color 7 (Gen II) | 4.1.1 | ✅ v1.0 已修复 | [社区确认](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879552498) |
| Boox Leaf 5 | 4.1 | ✅ v1.0 已修复 | [社区确认](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879664382) |
| Boox Note Air 3C | 4.1.1 | ✅ 同一处补丁（社区手工制作） | [#2](https://github.com/dynamicfire/boox-ams-fix/issues/2) |
| Boox Palma 2 | 4.2 | ✅ 同一处补丁（社区手工制作） | [#3](https://github.com/dynamicfire/boox-ams-fix/issues/3) |
| Boox Note Air 4C | 4.1、4.2 | 受影响 | [社区报告](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879584476)、[#4](https://github.com/dynamicfire/boox-ams-fix/issues/4) |
| 其他文石 4.1 及以后的设备 | — | 可能受影响，v2.0 安装时会自动判断 | — |

## v2.0 有什么变化

v1.0 附带的是从 P6 Pro 4.1 提取的**整个** `services.jar`。换了机型或固件，这个 jar 就和系统对不上，结果是开不了机（[#2](https://github.com/dynamicfire/boox-ams-fix/issues/2)）或装不了应用（[#4](https://github.com/dynamicfire/boox-ams-fix/issues/4)）。

v2.0 不再附带任何系统文件：

- **安装时**读取本机的原厂 `services.jar`，按代码结构（而不是文件偏移）找到那一条跳转，只改 1 个字节，再重算校验和。所以同一个安装包适用于不同机型和固件。
- **系统更新后**，第一次开机时在 Magisk 挂载模块之前发现原厂 jar 变了，就自动重新修补，同一次开机生效。新固件上找不到补丁点时不挂载任何东西，系统按原样启动，Magisk 模块列表的描述里会写明原因。
- 固件里没有文石这段代码（不需要修复）、或者找不到唯一的补丁点时，**拒绝安装**，不会乱改。

## 安装

从 [Releases](https://github.com/dynamicfire/boox-ams-fix/releases/) 下载 `boox-ams-fix-v2.0.zip`。

因为 Magisk App 无法打开，需要通过命令行安装：

```bash
adb push boox-ams-fix-v2.0.zip /sdcard/
adb shell su -c 'magisk --install-module /sdcard/boox-ams-fix-v2.0.zip'
adb reboot
```

安装输出里会显示找到的补丁点，例如（P6 Pro 4.3.1）：

```
- Patching services.jar
  site: classes.dex+0x2b309a if-eqz +51 -> +63 (bytes 33 00 -> 3f 00)
- Done. Reboot to apply.
```

重启后 Magisk App 即可正常启动。

**从 v1.0 升级**：直接安装 v2.0 即可，不用先卸载。安装程序会绕开 v1.0 挂上去的 jar，读取原厂文件（只在安装程序自己的挂载空间里绕开，不影响正在运行的系统）。

安装被拒绝时的提示：

| 提示 | 含义 |
|------|------|
| `already patched` | 读到的原厂 jar 已经是改过的，通常是另一个模块也替换了 `services.jar`。移除那个模块、重启后再装 |
| `the fix is not needed` | 这个固件里没有出问题的文石代码，不需要本模块 |
| `Patch site not found` | 代码结构和已知的不一样，为安全起见不改。请开 issue 附上机型和固件版本 |

## 系统更新（OTA）

- 装着 v2.0 升级系统时，不用先卸载模块：新系统第一次开机会自动重新修补。
- 装着 **v1.0** 的，升级前务必先停用（`adb shell su -c 'touch /data/adb/modules/boox-ams-fix/disable'`），因为 v1.0 的 jar 只对应旧固件。升级完再装 v2.0。
- 查看状态：Magisk 模块列表里本模块的描述，或者 `/data/adb/modules/boox-ams-fix/patch.log`。

## 卸载

```bash
adb shell su -c 'rm -rf /data/adb/modules/boox-ams-fix'
adb reboot
```

## 原因分析

文石在 `services.jar` 的 `ActivityManagerService.addPackageDependency()` 末尾添加了 WebView 使用追踪代码（`UpdateWebViewUsedPkgsAction`），用于墨水屏刷新优化。该代码无条件访问 `ProcessRecord.info.packageName`，但 Magisk 的 root 守护进程（uid 0）不在系统的 PidMap 中，`ProcessRecord` 为 null，触发 `NullPointerException`。

崩溃日志：

```
ActivityManager Crash. UID:0 PID:xxxx
java.lang.NullPointerException:
  Attempt to read from field 'android.content.pm.ApplicationInfo
    com.android.server.am.ProcessRecord.info'
  at com.android.server.am.ActivityManagerService
    .addPackageDependency(ActivityManagerService.java:4249)
```

崩溃链：

```
Magisk App 启动
  → RootServerMain.main() (uid 0)
    → LoadedApk.getClassLoader()
      → addPackageDependency()
        → PidMap.get(callingPid) → null
          → 文石代码访问 null.info → NPE
```

## 修复方式

把 `ProcessRecord` 为 null 时的跳转目标，从文石 WebView 代码改为这段代码末尾的 `return-void`，只改 1 个字节：

```
固件 4.1.1:  classes.dex 偏移 0x2b2f12
固件 4.3.1:  classes.dex 偏移 0x2b309a
修补前:  38 01 33 00    (if-eqz v1, +0x33 → 文石 WebView 代码 → NPE)
修补后:  38 01 3F 00    (if-eqz v1, +0x3F → return-void)
```

偏移会随固件变化，所以 v2.0 按结构查找：在 `ActivityManagerService.addPackageDependency` 里，找跳转目标是 `new-instance Landroid/onyx/...` 的那条 `if-eqz`，把目标改成这段文石代码之后的第一条 `return-void`。全部 dex 里必须恰好找到一处，否则不改。

| 场景 | 修补前 | 修补后 |
|---|---|---|
| 普通应用 (ProcessRecord ≠ null) | 正常运行 ✅ | **无变化** ✅ |
| Root 进程 (ProcessRecord = null) | NPE 崩溃 💥 | 安全返回 ✅ |

修补后重新计算 DEX 的 SHA-1 签名、Adler-32 校验和以及 zip 里的 CRC-32。原地修改，不移动任何条目，对齐不变。

## 模块文件

| 文件 | 作用 |
|------|------|
| `src/amspatch.c` | 修补程序源码：查找补丁点、改字节、重算校验和 |
| `bin/<abi>/amspatch` | 编译好的静态程序（arm64-v8a、armeabi-v7a） |
| `customize.sh` | 安装时读取原厂 jar 并修补 |
| `post-fs-data.sh` | 每次开机在挂载前检查原厂 jar 是否变了，变了就重新修补 |
| `build.sh` | 用 Android NDK 编译程序并打包模块 |

想先看看自己的设备能不能补，不安装模块也可以直接跑检查：

```bash
adb push bin/arm64-v8a/amspatch /data/local/tmp/
adb shell su -c '/data/local/tmp/amspatch -c /system/framework/services.jar'
```

## 注意事项

- 只改 `addPackageDependency` 里的一条跳转，普通应用不受影响
- 和其他替换 `services.jar` 的模块不能同时使用
- 在 Magisk 上开发和测试；KernelSU、APatch 未测试
- 如果文石以后的固件修好了这个问题，安装时会提示不需要，可以卸载本模块

## 相关项目

- [boox-p6pro-root](https://github.com/dynamicfire/boox-p6pro-root) — P6 Pro 小彩马完整 Root 指南（包含 EDL 解锁 Bootloader、OTA 升级保留 Root）

## 致谢

- **[topjohnwu/Magisk](https://github.com/topjohnwu/Magisk)** — Root 方案
- **[Kisuke](https://github.com/Kisuke-CZE/Palma_2_Pro-tips#rooting-palma-2-pro)** — Palma 2 Pro Root 方法
- **[HeavenVolkoff](https://github.com/HeavenVolkoff)**、**[mrnerdhair](https://github.com/mrnerdhair)** — 在 [#2](https://github.com/dynamicfire/boox-ams-fix/issues/2)、[#3](https://github.com/dynamicfire/boox-ams-fix/issues/3) 中为 Note Air 3C、Palma 2、Go 7 手工制作了同一处补丁，证明这个补丁点在其他设备上同样适用

---
---

# English

## Problem

On Boox firmware 4.1 and later, the Magisk app freezes on the splash screen and never reaches the main UI. Root itself works fine (`su -c id` returns uid=0) — only the management interface is broken.

Known affected devices:

| Device | Firmware | Status | Source |
|--------|----------|--------|--------|
| Boox P6 Pro 小彩马 | 4.3.1 | ✅ v2.0 verified on device | Author |
| Boox P6 Pro 小彩马 | 4.1.1 | ✅ v2.0 output is byte-identical to v1.0 | Author |
| Boox Go Color 7 (Gen II) | 4.1.1 | ✅ Fixed with v1.0 | [Community confirmed](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879552498) |
| Boox Leaf 5 | 4.1 | ✅ Fixed with v1.0 | [Community confirmed](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879664382) |
| Boox Note Air 3C | 4.1.1 | ✅ Same patch, made by hand by the community | [#2](https://github.com/dynamicfire/boox-ams-fix/issues/2) |
| Boox Palma 2 | 4.2 | ✅ Same patch, made by hand by the community | [#3](https://github.com/dynamicfire/boox-ams-fix/issues/3) |
| Boox Note Air 4C | 4.1, 4.2 | Affected | [Community reported](https://github.com/jdkruzr/BooxPalma2RootGuide/issues/8#issuecomment-3879584476), [#4](https://github.com/dynamicfire/boox-ams-fix/issues/4) |
| Other Boox devices on 4.1 or later | — | Possibly affected; v2.0 checks at install | — |

## What changed in v2.0

v1.0 shipped a **complete** `services.jar` taken from a P6 Pro on firmware 4.1. On any other model or firmware that jar does not match the system, and the result is a device that won't boot ([#2](https://github.com/dynamicfire/boox-ams-fix/issues/2)) or can't install apps ([#4](https://github.com/dynamicfire/boox-ams-fix/issues/4)).

v2.0 ships no system files:

- **At install** it reads the device's own stock `services.jar`, finds the one branch by code structure (not by file offset), changes 1 byte and recomputes the checksums. The same zip works across models and firmware builds.
- **After a system update**, on the first boot it notices the stock jar changed before Magisk mounts modules, and patches the new one, effective in the same boot. If no patch site is found on the new firmware, nothing is mounted, the system boots as stock, and the module description in Magisk says why.
- If the firmware doesn't have the Boox code (no fix needed), or there isn't exactly one patch site, **installation is refused** instead of guessing.

## Install

Download `boox-ams-fix-v2.0.zip` from the [Releases](https://github.com/dynamicfire/boox-ams-fix/releases/) page.

Since the Magisk app can't open, install via command line:

```bash
adb push boox-ams-fix-v2.0.zip /sdcard/
adb shell su -c 'magisk --install-module /sdcard/boox-ams-fix-v2.0.zip'
adb reboot
```

The installer prints the patch site it found, for example (P6 Pro 4.3.1):

```
- Patching services.jar
  site: classes.dex+0x2b309a if-eqz +51 -> +63 (bytes 33 00 -> 3f 00)
- Done. Reboot to apply.
```

The Magisk app should launch normally after reboot.

**Upgrading from v1.0**: just install v2.0 over it. The installer reads the stock jar from behind the one v1.0 mounted (only inside the installer's own mount namespace; the running system is not touched).

If installation is refused:

| Message | Meaning |
|---------|---------|
| `already patched` | The "stock" jar it read is already modified, usually because another module also replaces `services.jar`. Remove that module, reboot, install again |
| `the fix is not needed` | This firmware doesn't have the crashing Boox code; you don't need this module |
| `Patch site not found` | The code layout differs from the known one, so nothing is changed. Please open an issue with your model and firmware |

## System updates (OTA)

- With v2.0 installed you don't need to remove it before updating: the first boot of the new system patches again automatically.
- With **v1.0** installed, disable it before updating (`adb shell su -c 'touch /data/adb/modules/boox-ams-fix/disable'`): its jar only matches the old firmware. Install v2.0 after the update.
- Status: the module description in Magisk's module list, or `/data/adb/modules/boox-ams-fix/patch.log`.

## Uninstall

```bash
adb shell su -c 'rm -rf /data/adb/modules/boox-ams-fix'
adb reboot
```

## Root Cause

Boox added WebView usage tracking code (`UpdateWebViewUsedPkgsAction`) at the end of `ActivityManagerService.addPackageDependency()` in `services.jar`, likely for e-ink refresh optimization. This code unconditionally accesses `ProcessRecord.info.packageName`, but Magisk's root daemon (uid 0) is not in the system's PidMap, so `ProcessRecord` is null, triggering a `NullPointerException`.

Crash log:

```
ActivityManager Crash. UID:0 PID:xxxx
java.lang.NullPointerException:
  Attempt to read from field 'android.content.pm.ApplicationInfo
    com.android.server.am.ProcessRecord.info'
  at com.android.server.am.ActivityManagerService
    .addPackageDependency(ActivityManagerService.java:4249)
```

Crash chain:

```
Magisk App launch
  → RootServerMain.main() (uid 0)
    → LoadedApk.getClassLoader()
      → addPackageDependency()
        → PidMap.get(callingPid) → null
          → Boox code accesses null.info → NPE
```

## The Fix

A single-byte change redirects the null-branch jump from the Boox WebView code to the `return-void` at its end:

```
Firmware 4.1.1:  classes.dex offset 0x2b2f12
Firmware 4.3.1:  classes.dex offset 0x2b309a
Before:  38 01 33 00    (if-eqz v1, +0x33 → Boox WebView code → NPE)
After:   38 01 3F 00    (if-eqz v1, +0x3F → return-void)
```

The offset moves between firmware builds, so v2.0 searches by structure: in `ActivityManagerService.addPackageDependency`, the `if-eqz` whose target is a `new-instance Landroid/onyx/...` gets retargeted to the first `return-void` after that Boox code. Exactly one such site must exist across all dex files, otherwise nothing is changed.

| Scenario | Before Patch | After Patch |
|---|---|---|
| Normal apps (ProcessRecord ≠ null) | Works normally ✅ | **No change** ✅ |
| Root process (ProcessRecord = null) | NPE crash | Safe return ✅ |

The DEX SHA-1 signature, Adler-32 checksum and the zip CRC-32 are recomputed. The jar is modified in place: no entry moves, alignment is preserved.

## Module Files

| File | Purpose |
|------|---------|
| `src/amspatch.c` | Patcher source: finds the site, changes the byte, recomputes checksums |
| `bin/<abi>/amspatch` | Prebuilt static binaries (arm64-v8a, armeabi-v7a) |
| `customize.sh` | Reads the stock jar and patches it at install |
| `post-fs-data.sh` | On every boot, before mounting, checks whether the stock jar changed and patches again if so |
| `build.sh` | Builds the binaries with the Android NDK and packs the module |

To check whether your device can be patched without installing anything:

```bash
adb push bin/arm64-v8a/amspatch /data/local/tmp/
adb shell su -c '/data/local/tmp/amspatch -c /system/framework/services.jar'
```

## Notes

- Only one branch in `addPackageDependency` changes; normal apps are not affected
- Can't be combined with other modules that replace `services.jar`
- Developed and tested with Magisk; KernelSU and APatch are untested
- If Boox fixes this in a future firmware, the installer will say the fix is not needed and you can uninstall the module

## Related

- [boox-p6pro-root](https://github.com/dynamicfire/boox-p6pro-root) — Full root guide for P6 Pro 小彩马 (EDL bootloader unlock, keeping root across OTA updates)

## Credits

- **[topjohnwu/Magisk](https://github.com/topjohnwu/Magisk)** — Root solution
- **[Kisuke](https://github.com/Kisuke-CZE/Palma_2_Pro-tips#rooting-palma-2-pro)** — Palma 2 Pro root method
- **[HeavenVolkoff](https://github.com/HeavenVolkoff)**, **[mrnerdhair](https://github.com/mrnerdhair)** — made the same patch by hand for Note Air 3C, Palma 2 and Go 7 in [#2](https://github.com/dynamicfire/boox-ams-fix/issues/2) and [#3](https://github.com/dynamicfire/boox-ams-fix/issues/3), showing the patch site holds on other devices
