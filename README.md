# LuckyUninstaller

轻量 Windows 卸载工具，简体中文界面，单文件 exe。C++ 原生 Win32 编写，不依赖 MFC 和 .NET。

无更新检查、无遥测、无多语言包。除了你主动点击「网上搜索」或项目主页，程序不会联网。

## 功能

- 列出桌面已安装程序：名称、大小、安装日期、发布者、版本，带图标；大小缺失时后台实际统计安装目录
- 商店应用视图：名称、大小（后台统计包目录）、安装日期、发布者、版本，带应用图标，可卸载商店应用；系统组件、框架和资源包不列出
- 搜索过滤（ESC 清空）、点击表头排序、刷新、重置列宽；7 天内安装的程序绿色高亮；底部状态栏显示程序数与占用合计
- 卸载（运行程序自带卸载程序并等待完成，MSI 自动转卸载模式）
- 批量卸载（Ctrl/Shift 多选后右键或操作菜单，逐个正常卸载，失败不中断整批，结束后汇总成功/失败并统一检查残留）
- 修改、强制删除、批量强制删除（多选；先结束安装目录内进程，删除指向安装目录的开机启动项，停止并删除安装目录下的 Windows 服务，再删目录和条目，删不掉的会明确报告）、删除条目、批量删除条目（多选，只删卸载条目不删文件）
- 卸载或强制删除后必须检查残留：桌面程序等卸载条目真正消失后自动扫描（最长等待约 3 分钟，可取消等待，超时可选择仍然扫描），商店应用卸载后同样扫描；范围包括安装目录、商店应用的 AppData\Local\Packages 包数据目录、Program Files、ProgramData、AppData、注册表 Software 键（含 Microsoft 子键）、桌面和开始菜单快捷方式；没有残留也会明确提示，弹窗勾选确认后才删除，扫描和删除都可停止
- 打开安装目录、定位注册表项、网上搜索、导出 HTML 列表
- 深色模式：跟随系统 / 浅色 / 深色，菜单栏同步变色
- 管理员权限、Per-Monitor DPI、Common Controls v6

## 安全说明

- 残留删除前必须在弹窗中确认；高置信项默认勾选，低置信项（如仅发布者名匹配）默认不勾。
- 受保护路径永不删除：Windows 目录、Program Files 根目录、用户目录根、AppData 根等，删除前做路径规范化校验。
- 强制删除不运行程序自带卸载程序，可能留下服务、驱动等组件，请优先使用正常卸载。
- 本程序未做代码签名，首次运行 Windows 可能提示未知发布者。

## 构建

需要 CMake 和 Visual Studio（MSVC）；图标由 `tools/make_icon.py` 在构建时生成，需要 Python 3（没有 Python 时自动降级为无自定义图标，其余功能不变）：

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

产物为 `build\Release\LuckyUninstaller.exe`，静态链接 CRT，单文件运行。

版本号固定为 1.0.0。每次推送 main，Actions 会自动在 Windows 上重新构建并发布：发布前删除所有旧 Release 及标签，Release 始终只有 v1.0.0 一个，附最新构建的 exe。在 [Releases](https://github.com/QDwbd/LuckyUninstaller/releases) 下载即可。

## 许可证

MIT，见 [LICENSE](LICENSE)。
