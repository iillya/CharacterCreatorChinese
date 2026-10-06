# 内容资源显示词典核对

版本保持 1.0.0。只读查询本机 CC5 内容数据库的 tblContentItem、tblContent、tblFolderCategory 和 tblCategory，包含尚未下载的目录资源，不修改数据库或资源文件。

本次生成 2059 条精确资源显示词条（含数据库确认的连字符别名）。人工核对的基础短语和整句见 resource_phrases_zh.tsv、resource_name_additions_zh.json；生成结果见 content_resource_additions_zh.json。数字、分辨率、型号和变体编号保留。生成工具只展开已审核短语，不调用机器翻译服务，也不在运行时进行分词替换。

截图所在睫毛组件全部 22 项已核对为非空中文，包括上睫毛、下睫毛和未出现在截图内的组件。Dropping_Up 是本机目录原名；同时收录 Drooping_Up 拼写。HD Teeth、HD Eyes、HD Eyelash 和眉毛文件夹已补充。

修复 Qt Quick 文本对下划线名称的统一排除：下划线名称支持完整词条及受保护的模糊匹配；路径和带格式扩展名的未知工程文件名保持原样。模型原值与绑定不修改，中英切换恢复英文。

Qt 5.12.5 / 5.15.2 的 21 组回归通过；新增案例验证 Bushy_Up 精确显示、英文恢复和未知 My_Project_01.ccProject 不误译。实际启动器/DLL 在两套 Qt 下的模型切换和完整高度内容绘制测试通过。无新增轮询、磁盘扫描或后台翻译请求。

全库资源还有原始纹理通道名、变形参数标识、人物名、品牌及未审核的名称；不能把本次睫毛组的 22/22 覆盖率说成全库覆盖率。后续缺项盘点由 audit_content_resources.py 生成 content_resource_pending_zh.json，尚未审核的条目不会填入伪译文或被统计为已翻译。

本轮校正 Cloth 分类为“服装”，Cloth_A 至 Cloth_I 道具资源为“布料 A”至“布料 I”，避免资源词典生成时覆盖分类含义。最新盘点包含 9057 个资源/分类标签，6758 个没有精确译文，包含品牌、参数标识及未审核名称；这是待审核数，不是已确认的可见 UI 缺项数。

Top 的“上衣”译文移入 dictionary_ui_zh.json 的 resource_translations 字段，仅用于 CCContentManager2 QML 上下文；全局 Top 保持“顶视图”。官方参考词典不参与发布覆盖率统计。
