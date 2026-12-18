# AeroStudio 矢量与骨骼动画工作台

## 新建动画画板

1. 在「文件」菜单或资产面板选「新建骨骼与矢量动效 (.amob)」，打开资产后进入 Design。新建资产带示例图层，若要从空白开始可先删除它们。
2. 激活钢笔（P）。单击放置直线锚点，按住拖动拉出贝塞尔手柄。点回第一个锚点闭合；Enter 提交开放路径；Esc 放弃草稿。Backspace 可移除草稿中的最后一个锚点。路径提交后加入图层树，可与原有图形共用时间轴。 收笔后自动切到节点编辑并选中新路径；再次按 P 可继续绘制。
3. 一次路径提交是一条撤销记录；保存后路径、骨骼权重和蒙版关系仍在原 `.amob` 资产内。

## 选择、变换和重新编辑

- **V** 选择图形：直接点击填充区域或描边。**G** 移动、**E** 缩放、**R** 旋转。画布滚轮缩放的是视图，不会改变图形尺寸。
- **P** 智能钢笔：点选中路径的线段或锚点可直接编辑；点画板空白立即新画，不必先取消选择。**Shift+单击** 可在选中轮廓上强制起笔。**A** 仍是只编辑锚点的专用工具。
- 单击曲线加点（A 模式下用 **Ctrl+单击**）；**Ctrl+单击锚点**，或选中锚点后按 **Delete** 删除。加点精确分割原曲线，不改变原轮廓。已蒙皮或带逐顶点动画的路径不会直接改拓扑。
- 拖动锚点移动，单击锚点后可拖控制手柄。**Alt+单击锚点**切换角点/平滑点；**Alt+拖锚点**拉出镜像手柄，**Alt+拖已有手柄**断开联动。**S** 平滑，**C** 转角点。圆形为平滑点，方形为角点，菱形为独立手柄点。**Esc** 取消正在进行的拖动。
- 锚点编辑适用于已有的点路径，包括保存并重新打开的钢笔图形；参数化矩形、椭圆等继续以图形变换编辑，不自动转为贝塞尔路径。

## 给填充和描边做动画

选中有单层纯色填充或描边的形状。在 Design 的 Vector Appearance 中修改底色或线宽，不会写入动画。在 Animate 选好动画片段，把播放头移到目标位置，修改 Vector Appearance (Keyframe) 中的填充色、描边色或宽度。首次在非零时间打关键帧时，零秒会保留原样式。继续在原时间轴调整关键帧和缓动即可。渐变、多重画笔和形变不在此流程内。

## 编辑数值曲线

在 Animate 中点击底部的 **Keyframes / Value Curves** 切换视图，左侧选位置、旋转、缩放、透明度或线宽等数值轨道。拖动关键帧调整时间和值，移动贝塞尔手柄调整该段缓动；Shift+单击曲线网格插入关键帧，Del Key 删除选中项。曲线编辑和 Keyframes 共用关键帧，拖动松手只产生一条撤销记录。颜色和帧序列仍在原时间轴编辑。

**Easing** 单独打开插值及弹簧编辑器，不改变动画片段、播放头或当前视图。可使用 **Frames / Sec** 切换时间刻度。状态机使用 Stage 上的 **State Machine**，不需要它占用关键帧区；2D 精灵帧仍从自身的帧工作区编辑。

## 路径形变关键帧

在 Animate 里选中含有贝塞尔路径的形状并按 **A**，定位播放头后拖动锚点或手柄，松手会写入路径的数值轨道。第一次在非零时间打关键帧会保留零秒的原样；原始轮廓留在 Design 里。多个坐标变化作为一次撤销，曲线可单独调节各轴。已蒙皮的路径、参数形状以及存在独立子节点变换的导入路径暂不支持此工具。要增加或删除节点，请先移除该路径的形变轨道。 AeroEngine 游戏世界与工作台使用同一套矢量轮廓生成器：按当前姿态绘制路径、描边与裁剪，再作为透明图层合成到世界中。精灵图集帧继续使用原有通道。当前游戏世界矢量图层使用软件光栅化和纹理缓存，单图层最长边 512 像素。

## 骨骼和形变

使用现有的骨骼和 IK 工具搭建骨架。选中需要形变的闭合矢量形状，在节点菜单选「Auto Bind to Bones」。画布上的锚点和曲线随骨骼变形；切换 Animate，为骨骼设置关键帧并拖动时间轴预览。自动绑定是起点，不是逐点权重绘制器。先解绑，再删除有绑定的骨骼。

## 做一个动态蒙版

1. 画一个闭合形状，右键选「Pick as mask source」。
2. 在另一个形状上右键选「Apply picked mask」。可用「Clear mask」取消。
3. 若只想用作裁剪，把蒙版源的不透明度设为 0，不要把图层隐藏。为蒙版源的位置或旋转打关键帧，拖动时间轴即可预览遮罩移动。

蒙版支持几何裁剪、同轮廓渐变、不同轮廓填充合成及父子遮罩在同一目标的叠加。SVG 可在蒙版源轮廓上再引用一个蒙版；支持有限深度、循环检测和工作预算，超限会明确降级或拒绝。暂不支持跨目标兄弟组的任意离屏合成，以及描边、文字、位图目标的任意复杂合成。

## 交互监听与状态机预览

1. 先在 `.amob` 状态机中创建输入和过渡。例如用布尔输入记录悬停，用触发器进入点击后的状态。
2. 在层级树里右键单击封闭矢量图形，选择 **Listener: Hover Enter**、**Listener: Hover Exit**、**Listener: Pointer Down**、**Listener: Pointer Up** 或 **Listener: Click**，再选要驱动的输入。布尔输入可设为真或假，触发器会被触发；数字输入的菜单提供 0 / 1 快选。
3. 点击舞台上的 **Interactive Preview**，在图形上悬停、移出或按下并松开左键。按钮会显示第一层当前状态；**Reset** 重置预览，**Stop** 或 **Esc** 退出，不会改动动画关键帧。
4. 保存 `.amob` 后，把同一文件用作 AeroGUI `MotionView` 的 `Source`。不需要另写按钮鼠标事件，也不需要转换旧资产格式。

Studio 交互预览和 MotionView 共用矢量命中：支持填充、普通开放或闭合描边、几何遮罩，以及当前姿态下的矢量蒙皮和路径变形。只有当前状态机里配置了有效监听的图形才会接收交互；未绑定的装饰图形仍可在 Design 里选取。特殊画笔效果和位图网格不属于普通矢量命中；嵌套支持按下文的组件范围。

## 画板、组件与宿主输入

- 在 Motion 舞台工具栏用 **Artboard / Machine** 切换工作范围。切换不改变文件的默认项，也不把其他画板的轨道带进当前时间轴；同一会话的撤销/重做保持当前范围。
- 用 **Component** 放置同文件中的另一个画板；可为该放置实例选择默认、剪辑或状态机驱动，并调整播放和速度。两个同源实例分别保存运行状态，可分别接收悬停和点击。不允许直接或间接引用成环；导入的时间重映射组件仍由父时间线采样。
- 用 **Host Inputs** 创建简单名称（例如 `PanelHovered`）映射当前状态机输入。保存后，MotionView、宿主代码可通过同一个 Number / Bool / FireTrigger 接口使用别名；不写入项目文件路径，也不覆盖原有直接输入名。预览可查看最近的状态切换。
- 嵌套状态机和指针输入按实例独立。父级和组件自身的遮罩会沿组件继承，同一画板的遮罩会合并，不再受三张限制。独立占用模板缓冲的嵌套画板层级仍有限制；超出时会隐藏整个分支，明确禁用模板缓冲的备用路径也不显示被遮罩的内容。时间重映射组件的姿态由父剪辑控制，子组件的默认状态机仍可接收指针并更新输入。

## 画笔栈、导入与导出

- Design 模式右键图形，打开 **Paint Layers and Gradients**。可以添加、移动和删除填充或描边层，设置颜色、线宽和不透明度。线性、径向渐变使用图形本地坐标；两个点不能重合。色标格式示例：`0:#FFFFCC00;0.5:#FFDA6290;1:#FF304CFF`。
- **File > Import Vector Asset** 导入 SVG、Rive 或 AMOB。SVG 保留常见形状、变换、同文件 use/symbol、基础 CSS、可编辑文字和明确用户坐标区域内的硬裁剪。多轮廓 Alpha / 亮度遮罩可保留源填充的变换和叠放顺序；不支持的嵌套组、描边、滤镜等组合会告警。
- **File > Export Motion as Animated SVG / Lottie JSON** 导出当前画板和剪辑。矢量蒙皮可烘焙成路径关键帧。受支持的 ImageMesh 在 SVG 中内嵌项目 PNG / JPEG 并按 UV 三角形变形；Lottie 生成逐帧裁切的内嵌 PNG，保留位置和时序，但不保留骨架可编辑性。超出预算会告警；复杂软蒙版不承诺在交换格式中保真。

## 可编辑文字与原生交付

在 Design 添加菜单选 **Add Text** 或导入 SVG / Rive。SVG textPath 保留可编辑文字、导向路径和起始偏移。Inspector 的 Path offset 和 Reverse path direction 都可撤销；反向后偏移从另一端计算。SVG 支持原生沿路径文字导出。Lottie 可把普通文字（包括多行和字体已覆盖的中文）转为矢量轮廓，保留原生字距、行距和对齐，不依赖播放器字体。该模式限能确认实际 TrueType 字体和字形的单一常规体文本段；需要字体回退、混排样式或无法确认字形时会告警并省略。沿路径文字仍仅支持能可靠转换的单行 ASCII。轮廓不是可继续编辑的文字。

需要保留状态机、监听和绑定时，在 File 菜单选 **Export Motion as Interactive AMOB Copy**。它保存当前编辑数据，包括未保存修改，不覆盖原文件或改变编辑对象。外部纹理要和副本一起交付。SVG / Lottie 不承载原生状态机或宿主交互。

## 时间轴与网格

- Design 模式下，通过 **Add Image Mesh from Project Texture…** 从项目里的 PNG 或 JPEG 创建带纹理的网格。已有骨骼时，新网格会自动分配初始权重；可用 Points 工具细分网格并用权重笔刷调整。

- 左右键按片段 FPS 步进，Shift 一次三帧。曲线区可用 Ctrl 跨轨选中多个关键帧，拖动时统一改时间，不混改不同单位的数值；整组移动可以一次撤销。单个关键帧仍可修改本轨数值及插值手柄。
- Design 模式下按 **W** 调权重；Points 模式 Ctrl 点击插点、Alt 拖动改 UV。层级树的 **Optimize Mesh Triangulation** 保留边界和孔洞优化内部换边，**Planar Unwrap and Pack UVs** 按边连通分岛排布。Ctrl+Alt 点击能把网格分成两块的共享边，可拆接缝并重排 UV；保持位置和蒙皮权重，支持一次撤销。不会自动切割任意连通曲面。
- Trim Path 的起止与偏移、以及 MotionView 的拉伸方向，现在都纳入可见区域和鼠标命中规则。

## Windows 回归验证

在 AeroStudio 仓库根目录运行：

```powershell
.\tests\Run-MotionVerification.ps1
```

脚本使用 Studio 缓存中配置的 AeroGUI2 构建目录，依次构建并测试运行时和编辑器。传入 `-SkipBuild` 可以检查已冻结的二进制；不要把这种检查当作当前源码的构建验证。软件渲染通过不能代替实际 D3D11、OpenGL 或其他 GPU 后端验收。

端到端项目及后端对照使用独立构建的 `unified_e2e_driver.exe`：

```powershell
python tools/test_vector_release.py --driver build_unified_e2e/Release/unified_e2e_driver.exe --backends sw d3d11 gl
```

该用例覆盖 SVG 导入、动画、预览、AMOB 保存和 SVG/Lottie 导出。GPU 后端需要 MotionView 原生帧缓冲读回，软件回退不算通过。用 `--fixture masked` 验证纯色 Alpha，`--fixture layered-mask` 验证同轮廓渐变，`--fixture contour-mask` 验证不同轮廓和遮罩边界。
 
## 原生交付：Studio 编辑 → AeroGUI2 `MotionView`

原生交互作品交付的是 Studio 保存的 `.amob`，以及作品实际引用的资源。不要用 SVG/Lottie 代替 `.amob`。AeroGUI2 应用把 `MotionView.Source` 指向打包后的文件；保持纹理等资源的相对路径，再从宿主使用作品定义的 Number / Bool / Trigger 别名。运行时不需要 Studio 工程、资产索引或预览缓存。

在 Windows 上，从 AeroStudio 根目录运行：

```powershell
.\tests\Run-MotionDelivery.ps1
```

门禁用 Studio 作者控制器写入图层、遮罩、监听器、文字、纹理和宿主绑定，并保存后重新打开 `.amob`。脚本将相同字节和测试纹理交给单独的 AeroGUI2 `aero-viewer` 进程。它从无关工作目录启动并禁用缓存，检查两份嵌套实例的 Idle / Hover / Pressed、遮罩内外、跨实例和空白处释放，以及宿主 `Progress` 别名是否改变实际画面。默认读取 Software、D3D11、OpenGL 的实际帧缓冲。失败会报告后端及期望/实际探针值。

使用 `-SkipBuild` 前要先确认两仓库的 Release 文件都是最新的。如已构建独立的 Studio E2E driver，可在同一次门禁中比较 Studio 实际预览与独立运行时的共同像素锚点：

```powershell
.\tests\Run-MotionDelivery.ps1 -SkipBuild `
  -PreviewDriver .\build_unified_e2e\Release\unified_e2e_driver.exe
```

通过后，日志显示 `report.json` 路径。报告同时记录被验证的 AMOB SHA-256、后端和独立示例所在的 `Standalone package`。可手动启动它：

```powershell
& C:\Projects\AeroGUI2\build\Release\aero-viewer.exe --dir '<报告中的 standalone_package>' --no-cache
```

这个夹具使用运行时默认字体；有自定义字体的产品应将项目字体随产品部署并在宿主注册，不依赖开发机中已安装的字体。

## 发布可搬运的 Motion Runtime Bundle

在 Studio 打开原生 `.amob`，选 **File → Publish Motion Runtime Bundle…**，然后选择一个父目录。Studio 在下面创建新的 `.motionbundle` 目录，不会覆盖旧包，也不会把当前未保存的修改写回原文件。它发布当前快照，包括画板、嵌套组件、状态机、监听器和宿主绑定。

- 交付目录里有 `Animation.amob` 和 `motion-bundle.json`。网格图片、精灵所需的导入元数据等源于 AMOB 的引用，保持项目相对路径。不需要交付 Studio 工程或缓存。
- 需要可复现字体时，为文字设置明确的 Font Family，再在项目根目录配置 `motion-fonts.json`。发布器不从开发机系统目录偷取字体；应使用有分发权限的项目文件。例如：

```json
{
  "Delivery Fixture": {
    "file": "fonts/Delivery.ttf",
    "license": "fonts/OFL-Inter.txt"
  }
}
```

- 缺图、命名字体缺映射或资源越出项目目录时，发布失败并在 Studio Console 显示原因，不留下最终包。未命名字体仍使用宿主默认字体；跨宿主字形一致性没有保证。着色器只收集直接引用，不递归收集 `include`，不作为本轮验收内容。

在另一处 Windows 目录，用 AeroGUI2 的发布版 `aero-viewer.exe` 和同版本 `aerogui_stdlib.dll` 启动：

```powershell
.\aero-viewer.exe --motion-bundle '.\Published.motionbundle' --no-cache
```

Viewer 在挂载 `MotionView` 前校验版本、AMOB、引用和字体，并使用包里的相对资源路径。原来的 **Export Motion as Interactive AMOB Copy** 仍只导出一个 `.amob`。两者都不是安装程序，不包含 Studio。

开发验证脚本：`tests/Run-PublishedMotionVerification.ps1`。它调用 Studio 的正式发布命令生成夹具，把包和两份运行时二进制复制到隔离目录，在 Software、D3D11、OpenGL 上读取实际帧缓冲，还检查故意缺失的资源和不支持的版本。

Beta 验收夹具用项目内明确映射的字体保存并重开 `中文` 标签，随后通过 Studio 发布两个带硬蒙版的独立按钮实例。发布验证搬移运行目录，在 Software、D3D11、OpenGL 上分别检查两个字的像素、悬停／按下／释放和宿主输入，并验证漏打包字体时加载失败。随附字体只含两个原创测试字形，不用于产品。
