"""Generate RGB565 sprite planes, 12px glyphs, and validated pet action assets (Pillow required).

Rebuild UI glyphs + sprites:
  python3 tools/generate_sakura_assets.py --font path/to/NotoSansSC.ttf

Validate manifest and generate pet action header (+ optional contact sheet):
  python3 tools/generate_sakura_assets.py --actions-only \
    --actions-output firmware/src/ui/assets/sakura_actions.h \
    --contact-sheet firmware/build/sakura-preview/actions_contact_sheet.png
"""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'firmware/src/ui/assets/sakura_assets.h'
DEFAULT_MANIFEST = ROOT / 'assets/concepts/sakura-green/actions/manifest.json'
UI_TEXT = '''剩余额度我在，慢慢来。你写代码，我陪你。安静陪你开会。明天也一起加油。
在线陪着你连接中离线休息时间专注有个好消息晚安演示过期等待数据额度已用尽确认提醒
请在客户端确认静音收到新通知做好啦辛苦了构建通过任务完成失败需要处理秒双击长按打开关闭
测试中文成功警告正在等待网络同步更新额度设备服务本地时间不可用通知详细摘要请查看客户端…□·'''
ACTION_ORDER = ('idle', 'coding', 'meeting', 'cheer', 'sigh', 'alert', 'sleep')
VALID_MODES = {'loop', 'entry_hold', 'entry_loop'}


def array(name: str, ctype: str, values: list[int], width: int = 16) -> str:
    rows = [
        ', '.join(f'0x{v:04x}' if ctype == 'uint16_t' else f'0x{v:02x}' if ctype == 'uint8_t' else str(v) for v in values[i:i + width])
        for i in range(0, len(values), width)
    ]
    return f'static const {ctype} {name}[{len(values)}] = {{\n' + ',\n'.join(rows) + '\n};\n'


def pack_mask_1bit(alpha_values: list[int], width: int, height: int) -> bytes:
    expected = (width * height + 7) // 8
    out = bytearray(expected)
    for idx, alpha in enumerate(alpha_values):
        if alpha >= 128:
            out[idx >> 3] |= 1 << (idx & 7)
    return bytes(out)


def verify_mask_length(mask_bytes: bytes, width: int, height: int, pose_name: str = '') -> None:
    expected = (width * height + 7) // 8
    if len(mask_bytes) != expected:
        raise ValueError(f'Mask length mismatch for pose {pose_name!r}: got {len(mask_bytes)}, expected {expected}')


def _require_pos_int(value: Any, label: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
        raise ValueError(f'{label} must be a positive integer, got {value!r}')
    return value


def _require_nonneg_int(value: Any, label: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < 0:
        raise ValueError(f'{label} must be a non-negative integer, got {value!r}')
    return value


def _c_ident(name: str) -> str:
    ident = re.sub(r'[^a-zA-Z0-9_]', '_', name)
    if not ident or ident[0].isdigit():
        raise ValueError(f'Invalid identifier derived from {name!r}')
    return ident


def load_and_validate_manifest(manifest_path: Path) -> dict[str, Any]:
    data = json.loads(manifest_path.read_text(encoding='utf-8'))
    if data.get('schema_version') != 1:
        raise ValueError(f'Unsupported manifest schema_version: {data.get("schema_version")!r}')

    budget = data.get('budget') or {}
    max_poses = _require_pos_int(budget.get('max_poses', 48), 'budget.max_poses')
    max_bytes = _require_pos_int(budget.get('max_bytes', 1024 * 1024), 'budget.max_bytes')

    poses_cfg = data.get('poses')
    if not isinstance(poses_cfg, dict) or not poses_cfg:
        raise ValueError('manifest.poses must be a non-empty object')
    if len(poses_cfg) > max_poses:
        raise ValueError(f'Pose count {len(poses_cfg)} exceeds budget.max_poses ({max_poses})')

    base_dir = manifest_path.parent
    image_cache: dict[Path, Image.Image] = {}
    poses: list[dict[str, Any]] = []
    pose_index: dict[str, int] = {}
    total_bytes = 0

    for idx, (pose_name, spec) in enumerate(poses_cfg.items()):
        if not isinstance(spec, dict):
            raise ValueError(f'Pose {pose_name!r} must be an object')
        rel_file = spec.get('file')
        if not isinstance(rel_file, str) or not rel_file:
            raise ValueError(f'Pose {pose_name!r} missing file path')
        img_path = (base_dir / rel_file).resolve()
        if not img_path.is_file():
            raise ValueError(f'Pose {pose_name!r} file not found: {img_path}')

        if img_path not in image_cache:
            image_cache[img_path] = Image.open(img_path).convert('RGBA')
        sheet = image_cache[img_path]

        crop = spec.get('crop')
        if not isinstance(crop, list) or len(crop) != 4:
            raise ValueError(f'Pose {pose_name!r} crop must be [x, y, w, h]')
        cx = _require_nonneg_int(crop[0], f'{pose_name}.crop[0]')
        cy = _require_nonneg_int(crop[1], f'{pose_name}.crop[1]')
        cw = _require_pos_int(crop[2], f'{pose_name}.crop[2]')
        ch = _require_pos_int(crop[3], f'{pose_name}.crop[3]')
        if cx + cw > sheet.width or cy + ch > sheet.height:
            raise ValueError(
                f'Pose {pose_name!r} crop {(cx, cy, cw, ch)} out of bounds for sheet {sheet.size}'
            )

        anchor_x = _require_nonneg_int(spec.get('anchor_x', cw // 2), f'{pose_name}.anchor_x')
        anchor_y = _require_nonneg_int(spec.get('anchor_y', ch - 1), f'{pose_name}.anchor_y')
        if anchor_x >= cw or anchor_y >= ch:
            raise ValueError(f'Pose {pose_name!r} anchor {(anchor_x, anchor_y)} outside {(cw, ch)}')

        tile = sheet.crop((cx, cy, cx + cw, cy + ch))
        pixels = list(tile.get_flattened_data() if hasattr(tile, 'get_flattened_data') else tile.getdata())
        rgb565 = [((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) for r, g, b, _ in pixels]
        mask_bytes = pack_mask_1bit([a for _, _, _, a in pixels], cw, ch)
        verify_mask_length(mask_bytes, cw, ch, pose_name)

        # Binary rodata accounting: RGB565 (2B/px) + 1-bit mask + pose descriptor (~16B aligned)
        pose_bytes = len(rgb565) * 2 + len(mask_bytes) + 16
        total_bytes += pose_bytes
        pose_index[pose_name] = idx
        poses.append({
            'name': pose_name,
            'ident': _c_ident(pose_name),
            'width': cw,
            'height': ch,
            'anchor_x': anchor_x,
            'anchor_y': anchor_y,
            'rgb565': rgb565,
            'mask': list(mask_bytes),
            'tile': tile,
            'bytes': pose_bytes,
            'source_status': spec.get('source_status', 'draft'),
        })

    actions_cfg = data.get('actions')
    if not isinstance(actions_cfg, dict) or not actions_cfg:
        raise ValueError('manifest.actions must be a non-empty object')

    missing_actions = [name for name in ACTION_ORDER if name not in actions_cfg]
    if missing_actions:
        raise ValueError(f'manifest.actions missing required actions: {missing_actions}')

    actions: list[dict[str, Any]] = []
    frames_table: list[tuple[int, int]] = []
    for action_name in ACTION_ORDER:
        ac = actions_cfg[action_name]
        if not isinstance(ac, dict):
            raise ValueError(f'Action {action_name!r} must be an object')
        mode = ac.get('mode')
        if mode not in VALID_MODES:
            raise ValueError(f'Action {action_name!r} invalid mode: {mode!r}')

        segments: dict[str, tuple[int, int]] = {}
        for seg_name in ('entry', 'loop', 'quiet_loop'):
            seq = ac.get(seg_name, [])
            if not isinstance(seq, list):
                raise ValueError(f'Action {action_name!r}.{seg_name} must be a list')
            start = len(frames_table)
            for item_idx, item in enumerate(seq):
                if not isinstance(item, dict):
                    raise ValueError(f'{action_name}.{seg_name}[{item_idx}] must be an object')
                p_name = item.get('pose')
                if p_name not in pose_index:
                    raise ValueError(f'{action_name}.{seg_name}[{item_idx}] unknown pose: {p_name!r}')
                dur = _require_pos_int(item.get('duration_ms'), f'{action_name}.{seg_name}[{item_idx}].duration_ms')
                frames_table.append((pose_index[p_name], dur))
            segments[seg_name] = (start, len(seq))

        if segments['entry'][1] == 0 and segments['loop'][1] == 0:
            raise ValueError(f'Action {action_name!r} must have non-empty entry or loop frames')

        enum_id = _require_nonneg_int(ac.get('enum_id'), f'{action_name}.enum_id')
        expected_enum = ACTION_ORDER.index(action_name)
        if enum_id != expected_enum:
            raise ValueError(f'{action_name}.enum_id must match sprite_types.h ({expected_enum}), got {enum_id}')
        actions.append({
            'name': action_name,
            'mode': mode,
            'enum_id': enum_id,
            'entry': segments['entry'],
            'loop': segments['loop'],
            'quiet_loop': segments['quiet_loop'],
        })

    # Descriptor table accounting: frame entry (4B) + action entry (28B)
    total_bytes += len(frames_table) * 4 + len(actions) * 28
    if total_bytes > max_bytes:
        raise ValueError(f'Total action asset bytes {total_bytes} exceeds budget.max_bytes ({max_bytes})')

    return {
        'poses': poses,
        'actions': actions,
        'frames_table': frames_table,
        'total_bytes': total_bytes,
        'max_bytes': max_bytes,
        'max_poses': max_poses,
    }


def render_actions_header(bundle: dict[str, Any]) -> str:
    poses = bundle['poses']
    actions = bundle['actions']
    frames_table = bundle['frames_table']
    mode_map = {'loop': 0, 'entry_hold': 1, 'entry_loop': 2}

    parts = [
        '/* Generated deterministically by tools/generate_sakura_assets.py. */\n',
        '#ifndef PET_ACTION_ASSETS_H\n#define PET_ACTION_ASSETS_H\n\n',
        '#include <stdint.h>\n\n',
        f'#define PET_ACTION_POSE_COUNT {len(poses)}\n',
        f'#define PET_ACTION_COUNT {len(actions)}\n',
        f'#define PET_ACTION_FRAME_REF_COUNT {len(frames_table)}\n',
        f'#define PET_ACTION_ASSETS_BYTE_COUNT {bundle["total_bytes"]}u\n\n',
        'typedef struct {\n',
        '    uint16_t width;\n',
        '    uint16_t height;\n',
        '    uint16_t anchor_x;\n',
        '    uint16_t anchor_y;\n',
        '    const uint16_t *rgb565;\n',
        '    const uint8_t *mask_1bit;\n',
        '} pet_pose_asset_t;\n\n',
        'typedef struct {\n',
        '    uint16_t pose_index;\n',
        '    uint16_t duration_ms;\n',
        '} pet_action_frame_ref_t;\n\n',
        'typedef struct {\n',
        '    uint8_t mode;\n',
        '    uint8_t reserved;\n',
        '    uint16_t entry_start;\n',
        '    uint16_t entry_count;\n',
        '    uint16_t loop_start;\n',
        '    uint16_t loop_count;\n',
        '    uint16_t quiet_start;\n',
        '    uint16_t quiet_count;\n',
        '} pet_action_desc_t;\n\n',
    ]

    for pose in poses:
        parts.append(array(f'pet_pose_{pose["ident"]}_rgb', 'uint16_t', pose['rgb565'], 16))
        parts.append(array(f'pet_pose_{pose["ident"]}_mask', 'uint8_t', pose['mask'], 24))

    parts.append(f'static const pet_pose_asset_t pet_pose_assets[{len(poses)}] = {{\n')
    for pose in poses:
        parts.append(
            f'    {{{pose["width"]}, {pose["height"]}, {pose["anchor_x"]}, {pose["anchor_y"]}, '
            f'pet_pose_{pose["ident"]}_rgb, pet_pose_{pose["ident"]}_mask}},\n'
        )
    parts.append('};\n\n')

    parts.append(f'static const pet_action_frame_ref_t pet_action_frames[{len(frames_table)}] = {{\n')
    for p_idx, dur in frames_table:
        parts.append(f'    {{{p_idx}, {dur}}},\n')
    parts.append('};\n\n')

    parts.append(f'static const pet_action_desc_t pet_action_descs[{len(actions)}] = {{\n')
    for act in actions:
        es, ec = act['entry']
        ls, lc = act['loop']
        qs, qc = act['quiet_loop']
        parts.append(
            f'    {{{mode_map[act["mode"]]}, 0, {es}, {ec}, {ls}, {lc}, {qs}, {qc}}}, /* {act["name"]} */\n'
        )
    parts.append('};\n\n#endif /* PET_ACTION_ASSETS_H */\n')
    return ''.join(parts)


def export_contact_sheet(bundle: dict[str, Any], out_path: Path) -> None:
    poses = bundle['poses']
    cols = 6
    rows = (len(poses) + cols - 1) // cols
    cell_w, cell_h = 92, 144
    pad = 10
    sheet = Image.new('RGB', (pad + cols * (cell_w + pad), 32 + rows * (cell_h + pad)), (244, 240, 242))
    draw = ImageDraw.Draw(sheet)
    draw.text(
        (pad, 10),
        f'Pet Action Poses ({len(poses)}/{bundle["max_poses"]}, {bundle["total_bytes"]} / {bundle["max_bytes"]} bytes)',
        fill=(80, 48, 64),
    )
    tile = Image.new('RGB', (12, 12), (228, 226, 230))
    td = ImageDraw.Draw(tile)
    td.rectangle([0, 0, 5, 5], fill=(252, 250, 252))
    td.rectangle([6, 6, 11, 11], fill=(252, 250, 252))

    for i, pose in enumerate(poses):
        r, c = divmod(i, cols)
        x = pad + c * (cell_w + pad)
        y = 32 + r * (cell_h + pad)
        im = pose['tile']
        bx = x + (cell_w - im.width) // 2
        by = y + 4 + (120 - im.height)
        for cy in range(by, by + im.height, 12):
            for cx in range(bx, bx + im.width, 12):
                crop_t = tile.crop((0, 0, min(12, bx + im.width - cx), min(12, by + im.height - cy)))
                sheet.paste(crop_t, (cx, cy))
        sheet.paste(im, (bx, by), im)
        draw.rectangle([bx - 1, by - 1, bx + im.width, by + im.height], outline=(198, 184, 192))
        draw.text((x + 2, y + 126), f'{pose["name"]} ({im.width})', fill=(90, 55, 70))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)


def generate_legacy_ui_assets(font_path: Path) -> None:
    font = ImageFont.truetype(str(font_path), 12)
    if hasattr(font, 'set_variation_by_axes'):
        font.set_variation_by_axes([500])
    source = (ROOT / 'firmware/src/ui/ui_sakura.c').read_text(encoding='utf-8')
    extra = ''.join(re.findall(r'[\u3000-\u9fff\uff00-\uffef]', source))
    chars = sorted(set(chr(cp) for cp in range(32, 127)) | set(UI_TEXT.replace('\n', '') + extra))
    parts = ['/* Generated by tools/generate_sakura_assets.py; Noto Sans SC, SIL OFL 1.1. */\n#include <stdint.h>\n']
    for kind in ['open', 'blink']:
        image = Image.open(ROOT / f'assets/concepts/sakura-green/idle-demo/idle-{kind}-128-source.png').convert('RGBA')
        assert image.size == (67, 120)
        rgb = []
        mask = []
        for r, g, b, a in list(image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()):
            rgb.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
            mask.append(1 if a >= 128 else 0)
        parts += [array(f'sakura_{kind}', 'uint16_t', rgb), array(f'sakura_{kind}_mask', 'uint8_t', mask, 32)]
    parts.append('typedef struct { uint32_t cp; uint8_t width; uint16_t rows[12]; } sakura_glyph_t;\nstatic const sakura_glyph_t sakura_glyphs[] = {\n')
    for ch in chars:
        width = 12 if ord(ch) > 255 else 7
        im = Image.new('L', (12, 12))
        d = ImageDraw.Draw(im)
        d.text((0, -3), ch, font=font, fill=255, stroke_width=0)
        rows = [sum(1 << x for x in range(width) if im.getpixel((x, y)) >= 100) for y in range(12)]
        parts.append('{0x%x, %d, {%s}},\n' % (ord(ch), width, ','.join(hex(v) for v in rows)))
    parts.append('};\n')
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(''.join(parts), encoding='utf-8')
    license_path = font_path.parent / 'OFL.txt'
    if license_path.exists():
        (OUT.parent / 'NotoSansSC-OFL.txt').write_bytes(license_path.read_bytes())
    print(f'{OUT}: {len(chars)} glyphs, original 67x120 sprites')


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--font', type=Path, help='Path to NotoSansSC.ttf for rebuilding sakura_assets.h')
    parser.add_argument('--manifest', type=Path, default=DEFAULT_MANIFEST, help='Path to action manifest JSON')
    parser.add_argument('--actions-output', type=Path, help='Output path for generated sakura_actions.h')
    parser.add_argument('--contact-sheet', type=Path, help='Optional output path for action pose contact sheet PNG')
    parser.add_argument('--actions-only', action='store_true', help='Validate/generate only action assets without font')
    args = parser.parse_args()

    if not args.actions_only:
        if not args.font:
            parser.error('--font is required unless --actions-only is passed')
        generate_legacy_ui_assets(args.font)

    if args.actions_output or args.contact_sheet or args.actions_only:
        bundle = load_and_validate_manifest(args.manifest)
        if args.actions_output:
            args.actions_output.parent.mkdir(parents=True, exist_ok=True)
            args.actions_output.write_text(render_actions_header(bundle), encoding='utf-8')
            print(
                f'{args.actions_output}: {len(bundle["poses"])} poses, '
                f'{len(bundle["actions"])} actions, {bundle["total_bytes"]} bytes'
            )
        if args.contact_sheet:
            export_contact_sheet(bundle, args.contact_sheet)
            print(f'{args.contact_sheet}: contact sheet exported')


if __name__ == '__main__':
    main()
