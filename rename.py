import sys

with open("main.cpp", "r") as f:
    content = f.read()

replacements = [
    ("STAGE_WELD_END", "STAGE_WRAP_END"),
    ("WELD_X", "WRAP_X"),
    ("WELD_Y", "WRAP_Y"),
    ("WELDING", "WRAPPING"),
    ("weldSafeStart", "wrapSafeStart"),
    ("weldLightIntensity", "wrapLightIntensity"),
    ("weldLightActive", "wrapLightActive"),
    ("camWeld", "camWrap"),
    ("RAW_PART", "UNWRAPPED_PART"),
    ("WELDED_PART", "WRAPPED_PART"),
    ("rawPartTex", "unwrappedTex"),
    ("weldedPartTex", "wrappedTex"),
    ("Stage 4: Welding", "Stage 4: Shrink Wrapping"),
    ("drawWeldingTerminal", "drawShrinkWrapTunnel"),
    ("makeWeldedPartTex", "makeWrappedPartTex")
]

for old, new in replacements:
    content = content.replace(old, new)

with open("main.cpp", "w") as f:
    f.write(content)

print("Renames complete.")
