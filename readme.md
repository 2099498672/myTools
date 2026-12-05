此系统开发工具(未添加到系统环境变量):D:\software\msys64

# mTools

Windows 桌面工具合集，Qt 6 Widgets + QSS 深色界面。

## 构建

```bash
D:\software\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64

cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/ucrt64
cmake --build build
```

产物 `build/mTools.exe`。`scripts/deploy.ps1` 会用 `windeployqt6` 收集 Qt 依赖，并补上 `windeployqt` 不会自动拷贝的 MinGW 运行库（`libgcc_s_seh-1.dll` / `libstdc++-6.dll` / `libwinpthread-1.dll`）。

## 运行

```powershell
powershell -ExecutionPolicy Bypass -File scripts/deploy.ps1
```

部署后 `build/mTools.exe` 可直接双击运行，不依赖系统 PATH。

## 调试参数

- `--open <tool-id>`：启动后直接打开工具（json / base64 / timestamp / uuid）
- `--shot <path>`：700ms 后截图并退出，用于 UI 验证

## 目录

- `src/`：Qt 源码（core / ui / tools）
- `resources/`：QSS、图标、资源
- `design/`：可交互 HTML 视觉原型与截图
- `docs/DECISIONS.md`：技术决策记录
