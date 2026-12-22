# Sakura 桌宠动作资源目录

本目录存放 [SPEC-011](../../../../specs/011-pet-action-system.md) 与 [TASK-026 PA-02](../../../../tasks/026-pet-action-system.md) 的统一新画风动作源图与描述表 `manifest.json`。

## 组成与现状

- `manifest.json`：唯一动作描述表，定义 22 幅去重姿态（上限 48）与 7 个动作枚举的时间线、锚点与会议安静变体。
  - 常规动作画布为 `67×120`；`cheer` 为 `80×120`（实屏 `93×140`，落在舞台 `x=60..179` 内，避免飘发裁剪并对齐站立身高）。
  - `meeting_open` 与 `meeting_blink` 同时供 `idle`、`meeting` 与 `alert` 入场帧复用，无重复像素存储。
  - 各子目录中标记为 `approved` 的版本（`meeting v2`、`coding v1`、`cheer v3`、`alert v3`）已获用户视觉确认；`sigh v1`、`sleep v1` 仍保留 `draft` 标记。

## 资源校验与生成

无需字体即可校验并生成动作头文件与接触表：

```sh
python3 tools/generate_sakura_assets.py \
  --actions-only \
  --actions-output firmware/src/ui/assets/sakura_actions.h \
  --contact-sheet firmware/build/sakura-preview/actions_contact_sheet.png
```

运行资源校验单元测试：

```sh
python3 -m unittest discover -s tests/tools -p 'test_pet_assets.py' -v
```

完整重建含字库的 `sakura_assets.h` 仍使用 `--font firmware/build/sakura-font/NotoSansSC.ttf`（可同时传 `--actions-output`）。设备端仅编译 `static const` RGB565 与 1-bit 透明遮罩数组，不包含任何 PNG/JSON 解码器。
