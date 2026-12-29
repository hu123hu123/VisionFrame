# 打包与部署

## 只需要打 App 目录

构建一次后 `App/` 就是**自包含**的，整个目录拷走即可运行：

```
App/
├─ VisionFrame.exe
├─ Qt5*.dll / Frame*.dll / opencv_world*.dll   ← 第三方与自有 DLL
├─ Examples/                      ← 示例工程（直接维护，构建时自动同步）
│  ├─ 01_2D图像处理/  02_2D定位与测量/  03_3D点云检测/  04_流程与通信/（共 13 个，覆盖全部工具）
│  ├─ images/  data3d/  README.md
│  └─ out/                        ← 运行结果图（可删）
└─ Bin/
   ├─ plugins/                    ← 工具与界面插件 DLL
   └─ ScriptHost/                 ← C# 脚本宿主（构建时自动发布）
```

三样东西都由 `POST_BUILD` 自动处理，不需要手工拷贝：

| 内容 | 由谁负责 |
|---|---|
| `App/Examples/` | **直接维护在这里**（源码树里不另存一份） |
| `App/Bin/ScriptHost/` | `dotnet publish`（没装 SDK 时自动跳过） |
| 第三方运行时 DLL | 原有的 `Copy third-party runtime DLLs` |
| `.pdb` 调试符号 | `cmake/strip_pdb.cmake`：**Release 删除，Debug 保留** |

Release 构建后 `App/` 里不会有 `.pdb`（省约 40MB）；需要符号调试时构建 Debug。

## 帮助菜单怎么找示例

按顺序找，命中即用：

```
<exe目录>/Examples
<exe目录>/../Examples
<exe目录>/../../Examples
```

示例放在 `App/Examples/<分类>/` 下（帮助菜单按文件夹分组列出），改完不用重新构建（下次打开菜单就是新的）。

> ⚠️ `App/` 是构建输出目录，`cmake --clean` 不会删它，但**手工删掉 App 就等于删了示例**。
> 建议把 `App/Examples/` 纳入版本管理（或在验收包里单独留一份）。

## C# 脚本工具的额外要求

`ScriptHost` 是 framework-dependent 的 .NET 程序，**目标机需要装 .NET 运行时**（目标框架 net9.0；工程已配置 `RollForward=Major`，装 .NET 9 或更高的运行时均可）。

不想让客户装运行时，改成自包含发布（体积 +60MB 左右）：

```bash
cd ScriptHost
dotnet publish -c Release -r win-x64 --self-contained true -o ../App/Bin/ScriptHost
```

自包含之后 CMake 的自动发布仍然会覆盖它，所以要长期保持自包含，可以：

- 构建时加 `-DVF_PUBLISH_SCRIPT_HOST=OFF`，改由安装脚本负责
- 或者把上面的 `dotnet publish` 参数写进 `VisionFrame/CMakeLists.txt` 的对应命令

## 不想要脚本工具？

```bash
cmake --preset <preset> -DVF_PUBLISH_SCRIPT_HOST=OFF
```

`App` 里就不会有 `Bin/ScriptHost`，「C# 脚本」节点执行时报"找不到脚本宿主"，其它功能不受影响。
