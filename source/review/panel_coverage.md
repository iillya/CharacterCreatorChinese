# 面板覆盖核对

本次针对本机 Character Creator 5 资源核对，版本保持 1.0.0。

- 430 个 .ui 文件：仅核对 text、title、windowTitle、toolTip、statusTip、whatsThis、placeholderText，排除样式与对象名称。7145 个属性值已有翻译，未解决的用户界面文字为 0；保留项及所属面板见 ui_panel_coverage.json。
- 263 个 QML 文件：741 个 qsTr 记录，681 个翻译，60 个数字、格式、品牌和链接保留；见 qml_panel_coverage.json。源 ID 翻译限定 QML，防止普通 Qt 控件切换英文时残留中文。
- QML 模型文字：监听 QQuickText 的 textChanged(QString)，更新显示而保留原模型与绑定；分类树、面包屑、下拉选项和动态加载的委托均走此路径。资源文件名保持原样。
- 与 substance3d_chinese_translator 对比：8 个 QPainter 文本入口、原生组合框绘制和弹出委托、菜单/按钮的文字度量已覆盖。本次补充 Qt Quick 场景图文字及无边框换行 QLabel。Designer 节点图端口、Painter 专有资源控件逻辑属于其他宿主，未直接复制。
- 没有新增持续轮询：新控件显示和子项创建触发合并扫描，已有文字使用变更信号处理。词典查询为内存映射，源 ID 文件仅保留 681 条实际 QML 引用。
- 两套 Qt 5.12.5 / 5.15.2 均验证：12 项显示/布局/切换回归、QML 源目录翻译和绑定持续更新。安装关联测试验证新增、升级、用户另改默认应用、取消关联以及 Unicode 工程路径。

资源核对与测试覆盖的是本机安装资源和已实现控件路径，不等于人工逐个打开所有授权插件或联网内容页面；在线服务新增文字仍可能出现遗漏。Shift + ~ 采集已补充可见 QML 标签，排除输入框内容，便于继续补充。

## 内容目录补充核对

资源中的固定文字核对不包含内容数据库/目录分类；这次根据用户采集的 241 条记录，并只读盘点 Reallusion Templates 中 385 个目录名称，新增 101 条分类和提示翻译，修正 Pack、Item、Cloth、Nail。目录来源见 content_folder_inventory.json，首批精译记录见 content_panel_additions_zh.json。保留品牌、相机型号、资源文件名、骨骼标识和调试占位文字。

Total、Item tally、VRam Consumption 和 Sign Out 动态文字使用完整消息规则，避免给每个数值或账号写死词条。Qt 5.12.5 / 5.15.2 的 13 项显示回归测试验证 0、11、4232 三种动态计数、中英恢复、模型原值与文件名不误匹配。安装包保持 1.0.0，安装结果已按构建输出核验哈希。
