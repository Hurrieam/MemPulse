# MemPulse

MemPulse 是一个 Windows 原生内存分配工具。可以在当前进程中申请和释放 **0–2048 MiB** 内存，用于观察任务管理器中的内存变化，或测试应用在可用内存减少时的表现。

![MemPulse 已分配 128 MiB 的窗口](docs/preview.png)

## 使用

1. 启动 MemPulse，初始分配量为 0。建议从 128 MiB 开始。
2. 输入目标总量，或点击 128、256、512、1024 预设。也可以用 − / + 每次调整 1 MiB。
3. 点击「应用目标」或在输入框中按 Enter。上方显示当前已分配量，进度条表示它占 2048 MiB 上限的比例。
4. 再次应用可调整总量。例如从 128 改为 32 会释放 96 MiB。点击「全部释放」、应用 0 或关闭窗口均可释放内存。

用 Tab / Shift + Tab 切换控件，按钮获得焦点后可以按空格或 Enter。修改输入和选择预设只更新目标值，分配期间仍可应用新目标或全部释放。

> 大额分配可能导致系统换页、卡顿或其他程序申请内存失败。请先保存工作，检查系统可用内存并逐步增加目标值。2048 MiB 是输入上限，实际可分配量取决于系统资源和进程地址空间。

## 构建

使用 Windows 10（1703 或更新版本）或 Windows 11。安装 Visual Studio 2026 或对应的 Build Tools，选择「使用 C++ 的桌面开发」、MSVC v145 和 Windows SDK。项目使用 C++20、Win32 和 GDI+，无需额外的第三方库。

在 Visual Studio 打开 [MemPulse.sln](MemPulse.sln)，选择 Release 和 x64，生成解决方案。也可以在项目根目录的 Developer PowerShell 中运行：

```powershell
msbuild .\MemPulse.sln /m /p:Configuration=Release /p:Platform=x64
.\x64\Release\MemPulse.exe
```

| 解决方案平台 | 项目平台 | Release 输出 | Debug 输出 |
| --- | --- | --- | --- |
| x64（推荐） | x64 | `x64\Release\MemPulse.exe` | `x64\Debug\MemPulse.exe` |
| x86 | Win32 | `Release\MemPulse.exe` | `Debug\MemPulse.exe` |

在其他电脑上运行 Release 版本时，如提示缺少 MSVC 运行库，请安装与程序架构匹配的 Microsoft Visual C++ Redistributable。

## 如何理解内存读数

- 1 MiB = 1,048,576 字节。程序使用 `VirtualAlloc` 按 1 MiB 分块保留并提交内存，每批最多处理 16 块。新分配的每个系统内存页都会被写入一次。
- 窗口只统计工具成功分配且尚未释放的块。Windows 可以将页面移出工作集，进程本身也有额外开销，因此任务管理器中的工作集可能与窗口读数不同。在「详细信息」中查看进程的「提交大小」相对启动时的变化，可用于核对分配量。
- 若分配或释放失败，程序停止调整，显示 Windows 错误码并保留实际分配量。可降低目标后重试或点击「全部释放」。x86 进程可用地址空间较小，较大目标建议使用 x64。

## 手动验证

- 应用 128 MiB，确认读数达到 128，再输入 32 并按 Enter，确认降至 32。
- 清空输入或输入 2049 后应用，确认出现范围提示，已分配量保持不变。
- 调整过程中点击「全部释放」，确认读数回到 0，关闭窗口后进程退出。
