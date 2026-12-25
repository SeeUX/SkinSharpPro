# SkinSharpPro

面向 Win32 的独立 C++20 皮肤引擎。以本机 SkinH_VC 1.0.6.7 x64、七彩条幅和黑色两个 SHE 文件为兼容性基准。运行库、静态库和示例程序均不依赖原版 DLL。

## 快速体验

在发布包的 `x64` 或 `Win32` 目录中运行 `SkinSharpDemo.exe`。示例程序静态链接引擎，内含两份皮肤资源。可切换皮肤、恢复系统外观、拖动滑块并勾选“随滑块调节色相”。源工程中的程序位于 `bin\<平台>\Release`。

| 接入方式 | 编译和部署 |
| --- | --- |
| 静态链接 | 在包含 `SkinH.h` 前定义 `SKINH_LIB`，链接对应平台的 `SkinSharpPro.lib`。Release 使用 MSVC /MD，Debug 使用 /MDd。 |
| 动态链接 | 直接包含 `SkinH.h`，链接 `SkinH_VC.lib`，把同架构的 `SkinH_VC.dll` 放入程序目录。Release DLL 使用 /MT。 |
| 已编译的调用程序 | 在测试副本中使用同名 DLL。确认应用位数和授权、签名接口依赖，再决定是否替换。 |

初始化、加载、卸载和释放在拥有窗口的 UI 线程上执行。默认模式会接管该线程现有的受支持窗口和后续创建的窗口。需要限定范围时，先调用 `SkinH_SetMode(FALSE)` 再加载皮肤，并使用 `SkinH_AttachWindow(hwnd, TRUE)`。

```cpp
// 静态链接时在项目的预处理器定义中添加 SKINH_LIB。
#include "SkinH.h"

int LoadSkin(HINSTANCE app) {
    int rc = SkinH_Init(app);
    if (rc != SRET_OK) return rc;
    return SkinH_AttachEx("banner.she", nullptr);
}

void ReleaseSkin() {
    SkinH_Free();
}
```

示例中的相对路径从进程工作目录解析。文件接口沿用 ANSI 字节串。路径超出系统代码页时，可用宽字符路径自行读取文件并调用 `SkinH_AttachRes`。包含 RCDATA 的程序可调用 `SkinH_AttachResEx(MAKEINTRESOURCEA(101), MAKEINTRESOURCEA(10), nullptr, 0, 0, 0)`。动态卸载 DLL 前请先在对应线程调用 `SkinH_Free()`，让引擎移除窗口子类和消息钩子。

## 标题栏、渐变和刷新

演示程序默认开启平滑渐变和双缓冲。在“黑色”皮肤下勾选、取消“平滑渐变”，可直接比较放大的绿色进度条。勾选“随滑块调色”后拖动滑块，可同时测试整个窗口的更新。切换到“系统默认”皮肤会卸载引擎，标题字体和渐变设置在重新选择皮肤后生效。

库和演示程序默认使用 Windows 的标题栏字体，保留皮肤的边框、颜色和窗口按钮。演示程序的“重置”也会恢复系统字体。要启用 SkinSharp 粗体，可在“标题栏字体”中选择它，或调用下面第一行。库默认沿用原版九宫格采样，支持的普通顶层窗口自动启用双缓冲。下面的配置对当前 UI 线程生效。

```cpp
SkinH_SetTitleFontW(nullptr, SKINH_TITLE_SKINSHARP, nullptr);
SkinH_SetSmoothGradient(TRUE);
SkinH_SetDoubleBuffer(TRUE);
```

单个窗口可独立设置字体。库复制 LOGFONTW，并管理对应的 HFONT。标题栏的高度由皮肤决定，字号过大会被裁切。系统模式读取 Windows 标准标题或工具窗口的小标题字体，跟随系统设置和 DPI 更新。为窗口设置的专用标题字体优先于原有 SkinH_SetFont 和线程默认值。

```cpp
LOGFONTW lf{};
lf.lfHeight = -15;
lf.lfWeight = FW_SEMIBOLD;
lf.lfItalic = TRUE;
lf.lfCharSet = DEFAULT_CHARSET;
wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
SkinH_SetTitleFontW(hwnd, SKINH_TITLE_CUSTOM, &lf);
SkinH_SetForeColor(hwnd, 245, 245, 255);
```

| 目的 | 调用 |
| --- | --- |
| 使用系统字体 | `SkinH_SetTitleFontW(hwnd, SKINH_TITLE_SYSTEM, nullptr)` |
| 启用 SkinSharp 粗体 | `SkinH_SetTitleFontW(hwnd, SKINH_TITLE_SKINSHARP, nullptr)` |
| 取消单窗覆盖 | `SkinH_SetTitleFontW(hwnd, SKINH_TITLE_INHERIT, nullptr)` |
| 恢复皮肤文字颜色 | `SkinH_SetForeColor(hwnd, -1, -1, -1)` |
| 恢复兼容采样 | `SkinH_SetSmoothGradient(FALSE)` |
| 关闭引擎添加的窗口合成 | `SkinH_SetDoubleBuffer(FALSE)` |

平滑模式会从原始图块中识别中段明显的明暗分界，在分界两侧分别做双线性插值，保留按钮和进度条的高光边缘。没有明显分界时仍连续插值。横向和纵向分别判断，每个方向最多保留一条分界。固定的 8×8 有序抖动用于缓和 8 位通道的色带。保留原始尺寸、四角、平铺纹理和叠加图的原采样方式，避免把透明色混进轮廓。单个拉伸块超过 16,777,216 像素或无法分配缓冲区时回退到兼容采样。开关也作用于直接调用的 `SkinH_NineBlt`。

弹出菜单在宿主初始化菜单项后、系统计算尺寸前接管普通菜单项。行高、分隔行高度、文字缩进分别来自 SHE 的第 7、8、11 号指标。背景、分隔线和选中项分别使用第 65、66、68 号图块，外形按透明色裁剪。系统继续处理鼠标和命令，宿主自绘或使用位图回调的菜单项保留宿主绘制的内容。菜单关闭后引擎恢复原始菜单项数据。缺少菜单背景图块时沿用系统菜单。

标题栏右键菜单使用系统提供的本地化文字，单独绘制还原、最小化、最大化和关闭图标。菜单文字和快捷键分列测量，实际行高至少能容纳当前字体。宿主额外添加的自绘命令保留原绘制内容。

编辑框和富文本框在聚焦、失焦和鼠标悬停时沿用常态边框。焦点消息由原控件处理，保留光标、选区和输入法行为。皮肤在非客户区绘制时直接画边框，单行编辑框的上下留白跟随输入区底色。只读、禁用状态和宿主设置的底色继续生效。无边框或皮肤缺少所需滚动条素材时保留原控件绘制。

按钮优先使用单独设置的字体或控件自身的字体。居中时按实际字体、字号和换行方式离屏绘制，测出可见笔画边界，再把整段文字的中心对齐到按钮中心。宋体、微软雅黑分别测量，结果按控件缓存。显式对齐方式和皮肤指定的按下偏移仍然有效。标题栏按钮按系统命令是否可用选择常态图或禁用图，窗口失焦只改变标题栏本身的激活样式。

刷新时，完整自绘的控件在内存中画好背景和内容后一起提交，普通顶层窗口额外使用 `WS_EX_COMPOSITED`。分层窗口、禁用重定向的窗口及使用私有或共享类 DC 的宿主跳过这项合成。引擎保留宿主原有的合成标记。相同 HSV 参数跳过刷新，调色无需重算窗口布局。应用更新单个进度控件时直接发送 `PBM_SETPOS` 即可，无需再次擦除整个父窗口。

以下是引入分段渐变前 `tests/render.cpp` 的历史记录。在 Win32 和 x64 的静态库及 DLL 上，黑色皮肤进度条的纵向和横向采样线分别从 9、8 种 RGB 颜色增加到 114、101 种。连续 100 次更新进度，父窗口没有擦背景或重算非客户区。批量提交 12 次色相变化后统一刷新，父窗口擦背景一次。40 次调整尺寸和更换字体的测试中，GDI 对象数保持在 27。计数结果只覆盖测试宿主，第三方自绘控件和特殊窗口需要单独验证。

源工程的 `docs/system.png` 是系统字体与兼容采样，`docs/black.png` 是系统字体与平滑采样，`docs/bold.png` 是显式选择粗体与平滑采样，`docs/custom.png` 是自定义斜体与平滑采样。

## 编译和回归测试

源工程使用 Visual Studio 18、v145 工具集、Windows SDK 和 MSBuild。打开 `SkinSharpPro.slnx` 或在项目目录运行 PowerShell。测试另需 Python 3 和可见的 Windows 桌面，实窗测试时请保持测试窗口无遮挡。

```powershell
.\build.ps1
.\build.ps1 -IncludeDebug -Test -Package
.\build.ps1 -ReferenceDir 'C:\Users\Administrator\Desktop\SkinH'
```

- 默认编译 x64 和 Win32 的 Release。加 `-IncludeDebug` 同时编译 Debug。加 `-Package` 生成 `dist\SkinSharpPro.zip`。
- `-Test` 测试两种位数的 Release 静态库和 DLL。检查文件、内存和资源加载、密码验证、控件绘制、手动和自动接管、拖动开关、标题栏命中、关闭按钮、卸载、反复换肤后的 GDI 对象数量和真实窗口像素。
- `-ReferenceDir` 包含上述测试，并分别启动独立进程调用原版 DLL 和本项目 DLL。目录中应包含原版 x64 DLL、两份原始 SHE 以及前期分析工具输出的 `SkinH-Research/out/<皮肤名>/skin.json` 和 `payload.bin`。
- 发布包只含接入文件和示例。测试、分析记录、原始代码与截图保留在源工程内。

## 标题栏如何避免露出 Basic 边框

系统在处理改标题、换图标和激活消息时，可能在默认窗口过程中直接画出原生边框。单独接管 `WM_NCPAINT` 仍会留下按钮底边，尤其容易出现在系统标题栏比皮肤标题栏高的窗口。

| 原版 x64 的函数地址 | 本项目对应处理 |
| --- | --- |
| `0x180028230`、`0x180028630` | `Frame.cpp` 的 `captionDefault` 在可见窗口上暂时去掉 `WS_DLGFRAME` 和已有的 `WS_THICKFRAME`。通过重入标记挡住嵌套绘制，调用原窗口过程，再恢复改动过的样式位并重画皮肤。 |
| `0x180028360`、`0x18002A6C0` | `frameMessage` 和 `frameChange` 根据皮肤边宽、标题栏高度和菜单行高划分非客户区。首次挂载和卸载普通窗口时尽量保持客户区大小，直接换肤时保持外框大小。 |
| `0x18002BEE0` | `shapeFrame` 只绘制边缘条带，逐行裁去色键透明像素。卸载时恢复接管前的窗口区域。 |
| `0x1800293E0`、`0x180029930` | 标题栏和普通菜单分别用内存 DC 绘制，再一次性复制到窗口 DC。 |

本机比较记录位于 `docs/frame-comparison.json`。真实窗口截图由 `tests/frame.cpp` 通过 `GetWindowDC` 获取。浅绿色由测试宿主主动填充，整个客户区都应维持这个颜色。修复前的画面保存在 `docs/before-*.png`，修复后保存在 `docs/frame-*.png`。示例程序的 `docs/banner.png`、`docs/black.png` 由离屏打印生成。

## 已验证范围与差异

- 两个架构的 DLL 均保持原来的 43 个导出名称和序号，另加 44 至 46 号扩展接口，依次为标题字体、平滑渐变和双缓冲。跨架构验证以原版 x64 的接口和画面为基准，未取得原版 32 位 DLL。
- 兼容采样下每款皮肤核对 25 个整数指标。302 个槽位、2 种尺寸、4 种调色状态和 2 份皮肤共 4,832 组九宫格输出，含空槽，比较 RGB 不含 alpha。两种架构的输出均与基准一致，详细统计见 `docs/comparison.json`。
- 以下窗口对比记录来自本次菜单外形和按钮状态调整之前。可缩放、固定大小和带普通菜单的窗口各测 6 个状态，包括修改标题、失活、重新激活、换肤、缩放和更新图标。与原版逐像素对比时显式启用 SkinSharp 粗体，系统默认字体另行验证。粗体模式下每组原版与新版实窗有 192 个 RGB 差异像素，全部位于原版的蓝色小图标区域。本项目没有该附加图标。其余可见像素、窗口样式和换肤时的客户区尺寸一致。卸载后原版在本机保留复杂区域，本项目恢复宿主初始区域。
- 文件解析针对 `.SHE 00 03`、LZMA1 和底部朝上的 24/32 位 BI_RGB 图集，输入与解压数据分别限制为 64 MiB。验证覆盖两份真实样本及一个已知测试密码的合成样本。其他版本和非标准图集尚未验证。
- `SkinH_Auth` 和 `SkinH_VerifySign` 不提供原厂授权或签名服务，均返回 `SRET_ERROR_INVALID` 并设置 `ERROR_NOT_SUPPORTED`。依赖这两个接口成功的程序无法直接替换。
- 常用按钮、进度条、选项卡、标题栏和基础菜单有独立绘制逻辑。工具栏、复杂菜单、滚动条、部分日期和列表控件会保留系统绘制。Aero 阴影是独立近似实现。多显示器 DPI、最大化、MDI、多 UI 线程和第三方自绘控件仍需按宿主程序验证。上述结果不代表所有控件和应用完全兼容。

## 代码位置

`SkinSharpPro.cpp` 提供 C 接口，`SkinH_VC.def` 定义导出表。`Theme.cpp` 读取皮肤表和位图、验证所提供的密码并调色。`Nine.cpp` 处理拉伸、平铺、色键和叠加图。`Windows.cpp` 管理 UI 线程、子类化和生命周期。`Popup.cpp` 负责弹出菜单的测量、绘制和还原。`Frame.cpp`、`Chrome.cpp`、`Controls.cpp` 负责窗口和其他控件的绘制与交互。`examples/demo.cpp` 为可运行示例。

`third_party/lzma` 来自 7-Zip 24.09 的 C 解码器，保留 Igor Pavlov 的公有领域声明。两份示例皮肤来自本地提供的项目文件。
