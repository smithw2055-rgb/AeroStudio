# AeroStudio XAML Designer V6 收口状态

**状态日期：2026-12-17（UTC+08:00）** · [原审查与路线图](STUDIO_XAML_DESIGNER_V6_NOESIS_AUDIT_AND_PLAN.md) · [工作树快照与提交建议](STUDIO_XAML_DESIGNER_V6_WORKTREE.md)

本文记录 Windows 工作树已经实现的能力、验证证据和交付边界。原路线图保留了审查时的基线与对标目标；不能把路线图里的完整目标或旧行号当成当前现状。V6 不是 Noesis Studio 或 Blend 全量对齐声明。

## 分波次现状

| 波次 | 已实现的范围 | 限制或后续工作 |
| --- | --- | --- |
| **A0：防破坏与诚实语义** | Binding 编辑保留未改的语义和文本（包括显式 Source、Mode、未知/复杂选项等）；不为属性元素形式的 Binding 写入重复属性。加固画布/大纲选中、重排及锁定。设计样本与文档、预设隔离，生成拒绝覆盖，预览不写文件，JSON 编辑保存检查磁盘原始版本。 | 不把所有复杂 Binding 或属性元素形式都声明为可视化可编辑。无法安全改写的表达式保留源码入口。 |
| **A1：画布、Path 和时间轴视口** | Palette 的 Rectangle/Ellipse/Line 生成真实形状。单选 Canvas 元素可用 Alt+拖拽克隆并整体撤销，Grid 保留原有 Alt 换格。Z 独立缩放、F 适配选区、横竖屏、间距辅助线。时间轴视口缩放和平移不改 Duration。[Path 端点无损编辑](XAML_PATH_AUTHORING_LIMITS.md) 支持明确、受限的语法和坐标映射。 | Path 只在已验证的固定尺寸 Canvas 子元素中编辑明确的 M/L/C/Q/Z 端点，不改贝塞尔控制点或其他字节；相对指令、弧线、拟合、绑定和额外变换等情况仍用源码。**XAML 9-slice 未实现**：AeroGUI2 的 Image/Border 无对应 XAML 属性和九区采样契约，已移除误导的画板/Inspector 入口；精灵图集的 9-slice 是另一能力。 |
| **B：本地诊断、Live Tree、Locale / RTL** | 安全区，以及 Interactive / 本地 Standalone Play 的原生节点、记录三角形等指标和布局边界。Live Tree 可拾取实际运行实例、查看值和定位已验证的源位置，重载/Stop 后重新解析或清除失效身份。[Locale/RTL](XAML_LOCALE_PREVIEW.md) 只影响当前设计画板，保留源码和运行态语言/方向。 | 布局边界**不是** GPU 三角网格；没交付 GPU Wireframe、Batches、Overdraw、真实 GPU draw-call / LayoutPass 耗时。90%/95% 辅助线不是设备挖孔/系统 inset。Live Tree 只读、只针对可信本地运行树；重建运行树不等于通用保留 VM、导航、焦点与动画状态。镜像预览尊重显式 LTR，可选中和导航，不拖改布局。 |
| **C：交互、过渡、作用域资源及组件** | 真实 Toolkit 的 Event/KeyTrigger、有限的有序 ChangePropertyAction 和 MouseDragElementBehavior，可保留未知条目。可区分 VSM 默认、通配和 From/To 状态对、调参数、改一个受支持关键帧的缓动，不重写其他关键帧或自定义过渡 Storyboard。作用域明确的 Brush 可拖到选中元素的 Inspector Brush 插槽写入 StaticResource，只改使用者，允许安全的本地色值编辑/资源提取。[组件属性](XAML_COMPONENT_PROPERTIES.md) 可编辑已有公开 string 的实例值/绑定、打开 .rs 默认值，并让已解析组件参与真实编译/Play。 | 不包含完整 Behaviors 库、多条件/动作库或任意类型反射，也没有完整多关键帧框选、缩放、剪贴、分组和 Mute/Lock Dope Sheet。资源拖拽不是任意目标/类型；绑定、属性元素、歧义和未加载作用域拒写。共享定义在此只读，未实现跨文件批量改名、回写与合并字典重排。组件未自动生成 DependencyProperty，静态画板不执行项目组件代码。 |
| **D：绘制、结构化 FX、焦点及无代码数据** | Gradient 工具在映射可验证的 Border 内联线性渐变上添加、拖动和删除色标；钢笔在受支持 Canvas 上以点击直线段生成真实开放或闭合 Path，Esc 取消不写；不含自由贝塞尔拉柄。Inspector 支持结构化模糊、投影、双停靠点线性透明度遮罩，以及 Aero 平面投影旋转/Z 偏移。Focus Graph 读本地原生焦点树、TabIndex 和方向链接，可注入原生模拟 D-pad，不抢焦点。[Data Panel](XAML_VISUAL_DATA_PANEL.md) 支持字符串、数值、布尔和嵌套对象/列表的草稿、单独预览及原子保存。 | 不代表完整贝塞尔控制柄或 SVG 编辑；径向、引用和坐标映射未证明的渐变不允许直操。未知/绑定 FX 保留源码；无任意 ShaderEffect 反射编辑、几何 Clip、图像遮罩、完整三维枢轴/录制或富文本。Data Panel 无拖放生成绑定、运行时 Struct/Enum 建模；Focus Graph 的软件注入不是物理 HID 或外接运行时验证。 |

## 自动验证证据

- **最终 CTest 证据：73 个不同的注册项均有通过记录**。原 72 项 = 先前专项 28/28 + 补集 44/44，另加新增 Inspector 渐变专项 1/1；各批 CTest 顶层无失败或跳过。结果横跨不同 Windows Release 构建，不是对同一套最终产物一键完成的 73 项复跑。
- **此前的 28/28 原生专项**：原 72 个注册项中的 XAML、Designer、基础和 M0/M3 选择器，分批通过。涉及 21:25 和 21:31 的两份 Windows Release 产物；其间修订了 Drawing 实现和对应断言，不能写成“同一套最终构建产物 72/72”。有证据的回归包括组件实际 Play/default 回读、资源命中与撤销、阿拉伯语 RTL 和 Play 隔离、Live Tree 挂载/销毁和 Data Panel 实际预览/过期保护。
- **本轮补跑原 72 项的补集 44/44**：21:31 收口前的 Release 产物上，6/6 非 Shell 核心用例通过（57.01 秒），8/8 原生 Motion 用例通过（0.99 秒）。22:33 最终 Release 构建成功，其余 30/30（含主 Bridge、Workbench、CLI）通过（536.12 秒）。
- **最终 Release 收口增量**：Windows 原生 `XamlInspectorGradientSafety` 1/1 通过（34.45 秒）。Inspector 中受限的内联相对线性渐变支持 Stop 颜色/偏移编辑；已显式给出数字轴且可保持原中心、长度并落在边界内时，支持调整角度。只从已验证的空槽或简单实色开始新建 Linear；绑定、共享资源、径向及复杂写法继续只读。这个新入口不等于此前的画布色标测试；该用例使 CTest 注册总数由 72 增为 73。
- **尚未证明**：同一套最终构建产物的全 73 项复跑、独立 Unified Workbench 运行器的 217 个验收规格、机器/显卡矩阵、混合 DPI 和物理 HID。独立套件见 [Unified Workbench README](../tests/unified_workbench_e2e/README.md)；按当前 `specs/**/*.e2e.json` 清点为 217 项，本轮未用 `run_e2e.ps1` 运行。该文档的规格校验 / dry run、CTest 的 Workbench E2E、以及窗口/实机验收是不同证据。
- **语言**：从工作树与 HEAD 的四份字典解析比较，en/zh/jp/ar 新增的 34 个键集合一致，没有删除已有键；日语/阿拉伯语各保留一个原有的 `PaneTilemapPalette` 重复键（不是本轮新增）。这不是完整 UI 无缺键/无截断验收。

Windows Release 复跑命令（在仓库根目录、使用已配置的构建目录）：

~~~powershell
cmake --build .\build\motion-abi --config Release --parallel
ctest --test-dir .\build\motion-abi -C Release --output-on-failure
~~~

只复跑专项可追加 `-R "^(authoring_controllers_tests|editorkit_workbench_tests|foundation_and_schema_dom_tests|studio_workbench_e2e_tests\.Xaml.*)$"`。记录产物时间、选择器、注册/执行/通过/失败/跳过数，跨产物按批记录；不把 `ctest -N`、冒烟启动或旧产物的结果混成最终全绿。

复现本轮 30 个原注册项的固定补集（不包含已单跑的 Inspector 增量，顺序仍由 CTest 决定）：

~~~powershell
$cases = @(
  'Anim2DAssetMove','Anim2DKeyframes','Anim2DPhase4','AssetBrowser','CLI','M1','M2','M4','M5',
  'MotionAdvancedImport','MotionArtboardAndPaintStack','MotionDesigner','MotionMultiTrackCurveKeys',
  'MotionPlayback','MotionPublishedBundle','MotionSvgImportAndTimeline','MotionSvgPaintedMasks',
  'MotionVectorAppearance','MotionVectorPenEdit','MotionVectorPointEdit','MotionVectorSkinning','MotionVectorTransforms',
  'OutlinerSelection','ProjectSwitchOverlay','SceneOpenCamera','StudioShapeListenerPreview',
  'TilemapPolygonDrag','TM','VisibleThumbnails'
)
$re = '^(bridge_spi_and_ipc_host_tests|studio_workbench_e2e_tests\.(' + ($cases -join '|') + '))$'
ctest --test-dir .\build\motion-abi -C Release --output-on-failure --timeout 300 -R $re
~~~

## Windows 手工验收（待执行）

使用工程**副本**或专用测试工程，不在日常资产上试写。可先复制 `tests/unified_workbench_e2e/fixtures/ui_motion_composition`，再参照 `tests/xaml_*.inl` 准备对应小用例。记录 **Windows 版本、GPU/驱动、实际后端、屏幕缩放、输入设备、预期/实际及重现步骤**；对应 XAML/JSON 记录前后 SHA-256。需要回退时只撤销测试副本中的编辑，不动原工程。

~~~powershell
$testProject = Join-Path ([IO.Path]::GetTempPath()) ("AeroStudio-V6-manual-" + [guid]::NewGuid())
Copy-Item -LiteralPath ".\tests\unified_workbench_e2e\fixtures\ui_motion_composition" -Destination $testProject -Recurse
& ".\build\motion-abi\Release\aero_studio.exe" --project $testProject --ui-backend sw
# 完成且正常关窗后，在另一份工程副本中用 --ui-backend d3d11 重跑；记录是否实际回退到 Software。
~~~

| 手工步骤 | 通过标准 |
| --- | --- |
| **Split + 混合 DPI + 鼠标**：Windows 显示器 A 设 100%，B 设 150%（若用 125% 则记录）。在 Split 里用 A 选受支持 Path，画板分别 100%/200% 倍率，拖端点、单击、Esc、Undo/Redo；在 B 重复。拖拽中改变画板缩放；若 Windows 快捷键可用，按住鼠标时用 Win+Shift+左/右键移到另一屏。若只能单独换屏，分别记录换屏前后结果。对照有 Arc 或 Stretch=Uniform 的 Path；最后验证切换 XAML / Split .rs 返回时所选行。 | 不混淆 DPI 与画板倍率；只动所选端点数字。单击和映射失效不写，撤销恢复精确源。反例没有假句柄。只有一台屏幕时写明仅验证系统缩放切换，跨屏未验证。 |
| **画布结构与绘制手势**：在 A/B 各做一次 Canvas Alt+拖拽；对照 Grid 换格，切横竖屏和间距辅助线。用 D 在受支持 Border 线性渐变上添加/移动/删除色标，在共享 Brush/绑定上做反例。在 Inspector 核对颜色、偏移与角度的增量改写，给定不允许旋转出框的轴做反例。按 P 后钢笔点击取点，Enter 提交开放路径，点回首点闭合，Esc 取消；也试退化轴。 | 克隆一次 Undo，布局附注只影响设计视图；不修改无关绑定。失败/退化手势不改源，受支持 Path 和 Gradient 可精确撤销。 |
| **键盘与实体 HID**：Windows 先确认物理控制器可识别（可用 joy.cpl）；在 Interactive 和 Standalone Play 打开 Focus Graph，跑 Tab/Shift+Tab、方向键，再用实体 D-pad 四方向与 A 确认。用两个模板实例、IsTabStop=False、显式 XYFocus 和无邻居节点，对照菜单 Simulated D-pad，重载后复测再 Stop。 | 实际焦点、方向链接和高亮一致，跳过禁用对象，不串实例；覆盖层不吞输入、不重复触发。没有实体手柄时只能写“模拟已跑，物理 HID 待验”。 |
| **Software、D3D11 与外接诊断**：两后端分别运行同一副本，确认**实际**后端；依次开 Live UI Render HUD / Safe Area Guides / Layout Bounds / Live Tree，仍按正常控件，反复重载/Stop。可用外接运行桥时核对不可用提示。 | 指标对应当前本地树，不冒充 GPU DrawCalls，布局框不是线框；关闭后不留过期覆盖层。外接无数据时诚实禁用。 |
| **Locale、RTL 与数据/资源隔离**：用英语/中文/日语/阿拉伯语实际切换新的菜单入口；打开 Locale/RTL，检查显式 LTR 子树，Play 后确认使用原工程。用两个同名不同目录 XAML，在一页选择预设、编辑草稿、仅预览，换页/预设后只保存一个；旁路改磁盘后尝试 Save。拖唯一 Brush 到支持的 Inspector 插槽，再试同名遮挡、已有 Binding 的槽。 | 语言/预览不污染 XAML 和运行时；草稿不写文件；保存只改所属 JSON 且过期拒写。Brush 作用域正确、共享字典不变，Undo 恢复源码。 |
| **动画、组件和 FX**：时间轴 Ctrl+滚轮、平移、Fit，不改 Duration/KeyTime；实际修改一个 From/To 过渡和单帧缓动，在设计与 Play 对照。为两个组件实例设不同值与父 VM 绑定，打开 .rs 改默认值再运行。结构化效果分别放到支持对象和绑定/非标准对象上。 | 视口动作零写入，编辑只改相关行；组件默认值只写权威 .rs，不抹掉实例覆盖与父 VM；不理解的 FX 继续只读。 |

## 发布前优先顺序

1. 先完成物理设备、混合 DPI、后端与项目副本检查；保留失败场景，不用软件探针代签人工门禁。
2. 需要 9-slice 或真实性能诊断时，先补 AeroGUI2 的运行时属性/采样或 GPU 计数契约，并验证 Software 与目标后端。不要先加只能画出来的编辑器入口。
3. 外接运行时的 Live Tree、跨资源字典写入，以及保 VM/导航/动画的热重载，先确定身份、作用域、回滚与版本契约；之后再扩展通用交互库、全套 Path/FX 和数据建模。

锚点、窗体事件与实际测试 ID 对照：`XamlCanvasA1`、`XamlPathVertexEditing`、`XamlNativeDrawingTools`、`XamlInspectorGradientSafety`、`XamlStoryboardViewport`、`XamlTransitionAuthoring`、`XamlFocusGraph`、`XamlLiveTree`、`XamlRenderDiagnostics`、`XamlLocalePreview`、`XamlVisualDataPanel`、`XamlScopedResourceApplication`、`XamlComponentProperties`、`XamlVisualEffects`。

## Stage 0–3 增量收口记录（2026-12-17）

在 2026-12-16 外部基线之上，已完成 Stage 0（安全止血与多语言对齐）、Stage 1（画布/绘制/过渡/FX/焦点效率升级）、Stage 2（缓动/Dope Sheet/交互动作库/画板资源拖放/组件属性暴露）与 Stage 3（Data Panel 撤销与绑定插入、Live Tree 运行时摘要、Diagnostics 防重叠与上限标注、Clip 快捷几何、PlaneProjection 全轴偏移、TextBlock 富文本 Run）全部落地：

| 阶段 | 新增与修复内容 |
| --- | --- |
| **Stage 0：阻断修复与四语对齐** | 修复 `XamlInspectorGradient.hpp` 导致命名色/Shape/样式 Border 误锁为 `ReadOnly` 的回归；修复 Pen (`P`) / Gradient (`D`) 视口缩放平移时令牌失效与重复 `(P)` 提示；补齐 `xaml_edit_interaction` 与 `HostResetInteractions` 的 Play 态写保护；补齐热重载/手动重载的 Live Tree + Focus Graph 失效通知；限定 `"Data Panel"` 菜单入口仅在 XAML 设计器生效；修正 `NineSlice` 守卫目标判断；`XamlLocalePreview` 支持读取未保存内存缓冲区；修复 `Language-jp/ar.xaml` 的 `PaneTilemapPalette` 重复键并补齐全部缺失与新增 V6 键（四语 `1061/1061` 唯一键完全一致、0 重复、有效 XML）。 |
| **Stage 1：高频交互与绘制效率** | `XamlPathVertexEdit` 新增防科学计数法格式化与绝对 `H`/`V` 顶点编辑（含偏轴自动升级 `L x,y`）；`PathChamfer`（保留 `H220` 签名）与 `PathHex` 改为 `Stretch="None"` 内缩坐标即时可编辑；Pen (`P`) 支持选中/祖先/根/直属 `<Canvas>` 自动解析；Gradient (`D`) 扩展至带边框 `Border`（自动扣除 `BorderThickness`）及 `Rectangle`/`Ellipse` 内联渐变，支持 `Shift+Drag` 拖动起点/终点轴柄；Palette 新增 9 个常用控件（`RadioButton`、`ToggleButton`、`ComboBox`、`ListBox`、`ItemsControl`、`TabControl`、`Expander`、`UniformGrid`、`Viewbox`）与顶栏 `[⇄]` 横竖屏一键切换；VSM 过渡补齐 `From ▾`/`To ▾` 状态选择器与 `DeleteTransition` 删除；FX 扩展容器支持并新增 `Enter` 提交、色块点击切换、`−`/`+` 微调；Focus Graph 新增 `[No XY]` 死胡同高亮与不自动关闭的浮动 `D-pad Test Pad`。 |
| **Stage 2：动画、交互、资源与组件** | 过渡与关键帧缓动新增 AeroGUI2 原生编译支持的 `BackEase`、`BounceEase`、`ElasticEase`、`ExponentialEase`；Dope Sheet 新增框选多关键帧、`Shift+Click` 增减选、批量拖拽与 `Alt+Drag` 时间缩放、`Ctrl+C`/`Ctrl+V`/`Delete`、轨道 `[M]` 静音与 `PingPong` (`AutoReverse`) 切换；Resources 面板新增实时过滤框；交互系统扩展 `ChangePropertyAction`（`Visibility`/`Content`/Hex 画刷）并新增 AeroGUI2 原生 `@GoToState`、`@PlaySound`、`@ControlStoryboard`、`@InvokeCommand` 与 `TranslateZoomRotateBehavior`；`xaml_brush_resource` 支持直接拖放到画板 `XamlAdornerCanvas` 元素写入 `Fill`/`Background`；组件属性扩展 `string`/`int`/`float`/`double`/`bool`/`Brush`/`Color`/`Visibility` 发现并新增 `+ Expose` 一键回写 `.rs` 公开属性。 |
| **Stage 3：数据、诊断、Clip/3D 与富文本** | Data Panel 新增草稿 `Undo` 历史栈（最多 32 步）与 `+ Bind Control`（按类型自动插入带 `{Binding ...}` 的 `CheckBox`/`ProgressBar`/`ItemsControl`/`TextBlock`）；Live Tree 选中栏新增运行时摘要（`Op=%`、`Disabled`、`Focusable`、`RTL`、`3D`、`Text`）；Render Diagnostics 在 128 边界上限时显式标注 `Bounds 128+ (capped)` 并在 Focus Graph 开启且矮视口时自动切换防重叠紧凑底栏；FX 新增 `PlaneProjection` 的 `GlobalOffsetX/Y` 与 `LocalOffsetX/Y/Z` 参数及 `Clip` 的 `+ Rect Clip` / `+ Circle Clip` 快捷添加；`TextBlock` Inspector 新增 `+ Rich Run`（自动迁移已有 `Text` 并插入高亮 `<Run>`）。 |

### Stage 0–3 最终单产物自动验证证据（2026-12-17）

- **构建产物**：`build/motion-abi` Windows Release（`aero_studio.exe`、`Aero.UI.Workbench.aeropkg`、全部 5 个核心与 E2E 测试程序，0 编译错误）。
- **单产物 CTest 验证结果**：执行 `-R "^(foundation_and_schema_dom_tests|editorkit_workbench_tests|authoring_controllers_tests|bridge_spi_and_ipc_host_tests|studio_workbench_e2e_tests\.Xaml.*)$"`，**23/23（100%）通过，0 失败，0 跳过**（总耗时 611.65s），涵盖：
  - 核心 4 项：`foundation_and_schema_dom_tests`、`editorkit_workbench_tests`、`authoring_controllers_tests`、`bridge_spi_and_ipc_host_tests`
  - XAML E2E 全部 19 项：`XamlDocumentSafety`、`XamlStateTransitions`、`XamlTransitionAuthoring`、`XamlStoryboardViewport`、`XamlCanvasIntegrity`、`XamlCanvasA1`、`XamlNativeDrawingTools`、`XamlInspectorGradientSafety`、`XamlScopedResourceApplication`、`XamlRenderDiagnostics`、`XamlLiveTree`、`XamlFocusGraph`、`XamlInteractivity`、`XamlVisualEffects`、`XamlSampleDataSafety`、`XamlVisualDataPanel`、`XamlLocalePreview`、`XamlComponentProperties`、`XamlPathVertexEditing`
- **明确维持的 AeroGUI2 运行时契约边界**（未越界修改 `C:\Projects\AeroGUI2`、未伪造编辑器假功能）：XAML `NineSlice`、自定义 `ShaderEffect` 反射、GPU `Wireframe`/`Batches`/`Overdraw` 与真实 GPU DrawCall/LayoutPass 计时、以及跨重载保留 VM/导航/动画状态的热重载。

## Phase 1–2 XAML Designer 工具栏重整与全量体验补缺收口（2026-12-17）

在 Stage 0–3 基础上完成针对 Blend / Noesis Studio 体验落差的全面重整与补缺：

| 模块 | 已落地的核心改进 |
| --- | --- |
| **工具栏与信息架构重整** | 顶栏拆分为 32px 主舞台栏（无硬限宽面包屑、专有 `rotate` 横竖屏图标、去重 Grid/Backdrop、`Canvas / Split / XAML` + `Split .rs` 零溢出）+ 26px 动态上下文工具/预览栏（按工具动态切换 Shape 快捷条、Pen 目标与操作按钮、多选内联对齐/分布、修复真 8px Grid Snap 切换，右侧收纳 3D Backdrop/Data/Theme/Locale/RTL）；左侧工具条移除混淆的双钢笔模板位，重组为 4 组，修正 Flyout 为“未激活单击直选、已激活再点或右键展开”。 |
| **真基本形状与画布绘制** | 默认形状由 `<Border>` 改为真 `<Rectangle>`，`Border` 归位 Layout Containers，`R/O/L` 直达 `Rectangle/Ellipse/Line` 并补齐 `+ Assets` 库；`Gradient (D)` 支持直接在实色 `Border/Rectangle/Ellipse` 上拖拉新建内联 `LinearGradientBrush` 及无遮挡直接拖轴端。 |
| **Blend/Noesis 级 Pen 与 Path (A)** | `Pen (P)` 自动定位光标下/选中/任意深层嵌套 `<Canvas>`，无 Canvas 时直接落入 `<Grid>`（写 `Margin`），支持按住拖拽拉出三次贝塞尔曲线、`Alt` 断柄、双击/Enter/右键结束、点击首点拖动闭合切线、`Backspace` 撤点、目标容器青框高亮及缩放平移保草稿；`Direct Selection (A)` 补齐 `C`/`Q` 贝塞尔控制柄直拖与 `<Grid>` 内 Path 支持。 |
| **Interactions / VFX / Clip** | Interactions 废除手敲 `@` 语法，升级为 `Property / State / Sound / Storyboard / Command` 结构化选择器与 `+ Behavior ▾`（`MouseDragElementBehavior` + `TranslateZoomRotateBehavior`）；VFX 去除逐行 `Apply` 按钮改为失焦/回车即时提交 + 16 色透明调色浮层；`Geometry Clip`（`RectangleGeometry` / `EllipseGeometry`）支持完整参数编辑与删除。 |
| **Resources / Component / VSM** | Resources 面板新增顶部 `+ Token`（`SolidColorBrush` / `Double` / `String`）与安全删除按钮，支持 `Style` 拖拽/应用并修复画板拖放未选中目标被拒缺陷；`UserControl` `+ Expose` 新增类型切换（`string`/`bool`/`int`/`float`/`double`/`Visibility`）；VSM 过渡弹窗 `From`/`To` 回车/失焦自动加载配对。 |

### 最终单产物自动验证证据（2026-12-17）

- **四语字典一致性**：`ui/Language-{en,zh,jp,ar}.xaml` 全部通过 XML 解析校验，**`1061/1061` 唯一键完全一致、0 重复**。
- **单产物 CTest 验证结果**：`build/motion-abi` Windows Release 全量重跑 `-R "^(foundation_and_schema_dom_tests|editorkit_workbench_tests|authoring_controllers_tests|bridge_spi_and_ipc_host_tests|studio_workbench_e2e_tests\.Xaml.*)$"`，**23/23（100%）通过，0 失败，0 跳过**（总耗时 497.04s），覆盖新增的贝塞尔 Pen（嵌套 Canvas / 纯 Grid / 缩放保草稿 / Backspace）、真 Shape 默认、画布拖建渐变、`Direct Select (A)` 贝塞尔控制柄、结构化 Clip 编删、Local Token 创建与安全删除回归用例。

## Phase 3 Path 二次编辑、停靠式 Design Data 与工作流打磨（2026-12-17）

对照 Blend / Noesis Studio 继续打通高频操作链路，消除“画完无法二次编辑”“设计数据藏在弹窗里难添加难绑定”“单选时顶栏空荡”三大痛点：

| 模块 | 已落地的核心改进 |
| --- | --- |
| **Path 完整二次编辑（Blend/Noesis 标准）** | 双击画布任意 `<Path>` 或点击顶栏 `Edit Path (A)` 即进入 `Direct Selection (A)` 顶点编辑态；支持选中顶点高亮环、悬停线段绿色 `+` 预览点击精确插点（对 `C`/`Q` 执行严格 de Casteljau 曲线细分保形）、`Delete`/`Backspace` 删点、双击顶点或点顶栏 `Smooth/Corner` 切换尖角/平滑贝塞尔、顶栏一键 `Close Path (Z) / Open Path` 开关闭合；对 `Stretch="Fill"/"Uniform"` 等非直接编辑 Path 提供一键 `Make Editable (Stretch=None)` 转换；双击画布空白处或按 `Esc`/`Enter` 平滑退出。全部操作由后端命令 `xaml_edit_path_geometry` 执行并完整接入 Undo/Redo。 |
| **停靠式 Design Data 面板与拖拽绑定** | 左侧 XAML 工作台下栏升级为 `States | Triggers | Data` 三页签，提供常驻停靠的 Design Data 编辑器（无需再反复开关顶部弹窗）：内置单步 `+ Add` 添字段（支持 `String`/`Number`/`Boolean`/`List`/`Object` 且默认开启实时画布预览 `autoPreview`）、行内改值、一键 `[Bind]` 绑定当前选中控件主属性（`Text`/`Content`/`IsChecked`/`Value`/`ItemsSource`/`Source`/`Header`）、一键 `[+]` 插入已绑定控件，并支持**直接从 Data 面板拖拽字段到画布控件上即刻绑定**（拖到容器空白处则自动在落点生成已绑定控件）。 |
| **Binding Builder 2.0 联动与单选上下文条** | 打开任意属性的 Binding Builder 2.0 时自动拉取并置顶展示当前文档的 `DESIGN DATA (SAMPLE JSON)` 字段候选，零配置一键点击绑定；Row 2 上下文栏在单选元素时直接展示 `<Tag>` 徽章、`Edit Path (A)` / `Make Editable`、`Bind <主属性>`、`Wrap Grid` 与 `Data` 快捷入口。 |

- **Phase 3 自动回归验证**：在 `tests/xaml_path_vertex_editing_tests.inl` 补齐 `insert_vertex`（细分插点）、`toggle_smooth`、`delete_vertex`、`toggle_close`、`make_editable` 及全套 Undo 断言；在 `tests/xaml_visual_data_panel_tests.inl` 补齐 `bind_selected` + `autoPreview` + Undo 断言；Windows Release 编译通过（`build/motion-abi/Release/aero_studio.exe` + `Aero.UI.Workbench.aeropkg`），23/23 回归全绿。
