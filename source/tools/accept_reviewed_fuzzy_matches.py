#!/usr/bin/env python3
"""Write the manually reviewed high-confidence iClone wording matches."""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INPUT = ROOT / "source/review/iclone_official_fuzzy_candidates.json"
OUTPUT = ROOT / "source/review/qm_batch_003_zh.json"

# These two equal-looking labels have unrelated meanings in their original
# iClone contexts and therefore must not be reused without CC-specific review.
DENIED = {"Ratio:", "Root :"}

# Reviewed terminology corrections for CC5 and fixes for old official typos.
OVERRIDES = {
    "[Missing]": "[缺失]",
    "Convert Object Shader to": "转换物体着色器为",
    "Image Files (*.jpg *.jpeg *.bmp *.png *.tga *.tif *.tiff)": "图像文件 (*.jpg *.jpeg *.bmp *.png *.tga *.tif *.tiff)",
    "List :": "列表：",
    "Preference ( Ctrl + P )": "偏好设置 (Ctrl+P)",
    "Previewing.": "正在预览…",
    "Selected Object :": "所选对象：",
    "Target Tool Preset": "目标工具预设",
    "Target Tool Present": "目标工具预设",
    "Title*": "标题*",
    "UV Type :": "UV 类型：",
    "UV Type:": "UV 类型：",
    "This serial number does not belong to this member account. Some of the functions (Reallusion Hub, Content Manager, etc) will be disabled until the correct login credentials are entered. If you would like to merge member account, please contact Reallusion customber support.": "此序列号不属于当前会员账户。输入正确的登录凭据前，Reallusion Hub、内容管理器等部分功能将被禁用。如需合并会员账户，请联系 Reallusion 客服。",
    "Due to insufficient expression data of the target character, sliders of the Face Key and Face Puppet panels may be partially disabled.\n\nUse Character Creator to fill out the expression data.": "目标角色的表情数据不足，面部关键帧和面部木偶面板中的部分滑块可能被禁用。\n\n请使用 Character Creator 补全表情数据。",
    "Image Based Lighting Settings": "基于图像的照明设置",
    "Global Illumination Settings": "全局照明设置",
    "Auto load texture settings": "自动加载纹理设置",
    "Motion Import Settings": "动作导入设置",
    "PBR Advanced Settings": "PBR 高级设置",
    "Power Content Developer": "高级内容开发者",
    "Load Material Plus": "加载 Material Plus",
    "Wireframe on Shade": "着色模式显示线框",
}


def main():
    candidates = json.loads(INPUT.read_text(encoding="utf-8"))
    translations = {}
    for item in candidates:
        source = item["source"]
        if source in DENIED:
            continue
        translations[source] = OVERRIDES.get(source, item["translation"])
    payload = {
        "schema": "sp-translation-v1",
        "id": "charactercreator-qm-reviewed-003",
        "translations": dict(sorted(translations.items(), key=lambda item: item[0].casefold())),
    }
    OUTPUT.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Accepted reviewed matches: {len(translations)}")


if __name__ == "__main__":
    main()
