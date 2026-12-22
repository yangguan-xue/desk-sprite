#!/usr/bin/env python3
"""Single-Action Motion Preview Tool for Desk Sprite (Sakura).

Generates:
1. Contact sheet (all keyframes side-by-side with frame indices & timing).
2. 240x240 in-room animation GIF (pixel-exact hardware simulation).
3. 720x720 upscaled preview GIF (crisp nearest-neighbor for review).

Usage:
    python3 tools/preview_action.py --action coding --frames path/to/frame1.png path/to/frame2.png ...
    python3 tools/preview_action.py --action idle --test
"""
import argparse
import json
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = ROOT / "firmware/build/action-preview"

# RGB565 conversion matching firmware ui_sakura.c
def rgb(v):
    r = ((v >> 16) & 0xff) >> 3
    g = ((v >> 8) & 0xff) >> 2
    b = (v & 0xff) >> 3
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)

def get_clean_room_background(mode="coding", speech=None):
    """Procedurally renders the exact 240x240 room background without character."""
    night = (mode == "sleep")
    focus = (mode == "coding")

    # Palette matching ui_sakura.c
    if night:
        t = {
            "bg": rgb(0x29293f), "ink": rgb(0xfff0f8), "muted": rgb(0xc7b9d6),
            "accent": rgb(0xff92c3), "soft": rgb(0x3b334d), "line": rgb(0x564263),
            "floor": rgb(0x333044), "window": rgb(0x6c527f), "glass": rgb(0x37344f),
            "white": rgb(0x43364f)
        }
    else:
        t = {
            "bg": rgb(0xfff8fc), "ink": rgb(0x63384f), "muted": rgb(0x986079),
            "accent": rgb(0xef4287), "soft": rgb(0xffe4f0), "line": rgb(0xf2cfdf),
            "floor": rgb(0xffedf5), "window": rgb(0xffc6df), "glass": rgb(0xfff4fa),
            "white": rgb(0xffffff)
        }

    im = Image.new("RGB", (240, 240), t["bg"])
    draw = ImageDraw.Draw(im)

    # Header
    # Flower at (12, 11)
    draw.rectangle([15, 11, 17, 19], fill=t["accent"])
    draw.rectangle([12, 14, 20, 16], fill=t["accent"])
    draw.rectangle([15, 14, 17, 16], fill=rgb(0xffe2a0))

    # Status dot at (13, 29)
    draw.rectangle([13, 29, 15, 31], fill=t["accent"])

    # Floor at y=167..184, line at 166
    draw.rectangle([0, 167, 239, 184], fill=t["floor"])
    draw.rectangle([12, 166, 227, 166], fill=t["line"])

    # Window round_rect(60, 43, 120, 123, 52)
    # Using mask-based rounded rectangle
    win = Image.new("RGBA", (120, 123), (0, 0, 0, 0))
    wd = ImageDraw.Draw(win)
    wd.rounded_rectangle([0, 0, 119, 122], radius=52, fill=t["window"] + (255,))
    wd.rounded_rectangle([5, 5, 114, 117], radius=48, fill=t["glass"] + (255,))
    im.paste(win, (60, 43), win)

    # Window panes cross
    draw.rectangle([118, 49, 121, 162], fill=t["window"])
    draw.rectangle([66, 98, 173, 101], fill=t["window"])

    # Clouds
    if not night:
        draw.rounded_rectangle([77, 72, 104, 76], radius=2, fill=t["white"])
        draw.rounded_rectangle([83, 68, 96, 72], radius=2, fill=t["white"])
        draw.rounded_rectangle([136, 116, 161, 119], radius=2, fill=t["white"])
    else:
        # Moon
        draw.rounded_rectangle([145, 64, 156, 75], radius=6, fill=rgb(0xffe3ae))
        draw.rounded_rectangle([149, 61, 160, 72], radius=6, fill=t["glass"])

    # Window sill
    draw.rectangle([57, 163, 182, 166], fill=t["window"])

    # Left vase with flower
    draw.rectangle([28, 140, 45, 143], fill=t["accent"])
    draw.rectangle([31, 144, 42, 159], fill=rgb(0xad759a) if night else rgb(0xffb1d2))
    draw.rectangle([36, 123, 37, 139], fill=rgb(0x9f98b7) if night else rgb(0x82b09b))
    # small flower
    draw.rectangle([32, 116, 39, 122], fill=rgb(0xd9a3c1) if night else rgb(0xf774b0))

    # Right books
    draw.rectangle([186, 145, 216, 148], fill=t["window"])
    draw.rectangle([190, 149, 192, 166], fill=t["line"])
    draw.rectangle([211, 149, 213, 166], fill=t["line"])
    draw.rectangle([193, 136, 201, 143], fill=t["accent"])
    draw.rectangle([202, 138, 204, 141], fill=t["accent"])
    draw.rectangle([192, 134, 202, 135], fill=t["white"])

    # Ground shadow ellipse under character: (x-120)^2 * 9 + (y-177)^2 * 841 <= 7569
    for y in range(174, 180):
        for x in range(91, 149):
            if (x - 120)**2 * 9 + (y - 177)**2 * 841 <= 7569:
                im.putpixel((x, y), t["line"])

    # Speech bubble at y=187..211
    draw.rounded_rectangle([12, 187, 227, 211], radius=7, fill=t["white"])
    draw.rectangle([113, 184, 119, 187], fill=t["white"])

    # Quota bar at y=222..229
    draw.rounded_rectangle([82, 225, 178, 229], radius=2, fill=t["soft"])
    draw.rounded_rectangle([82, 225, 148, 229], radius=2, fill=t["accent"])

    # Optional text rendering if font available
    font_path = ROOT / "firmware/build/sakura-font/NotoSansSC.ttf"
    if font_path.exists():
        try:
            f12 = ImageFont.truetype(str(font_path), 12)
            f10 = ImageFont.truetype(str(font_path), 10)
            draw.text((28, 9), "SAKURA", font=f10, fill=t["ink"])
            draw.text((200, 9), "18:30", font=f10, fill=t["ink"])
            status_text = "陪你专注" if focus else "休息时间" if night else "在线 · 陪着你"
            draw.text((22, 24), status_text, font=f10, fill=t["muted"])

            speech_str = speech or ("你写代码，我陪你。" if focus else "明天也一起加油。" if night else "我在，慢慢来。")
            # center speech
            bbox = draw.textbbox((0, 0), speech_str, font=f12)
            tw = bbox[2] - bbox[0]
            draw.text((120 - tw // 2, 193), speech_str, font=f12, fill=t["ink"])
            draw.text((13, 221), "剩余额度", font=f10, fill=t["ink"])
            draw.text((200, 221), "68%", font=f10, fill=t["accent"])
        except Exception:
            pass

    return im

def composite_character_on_room(room_bg, char_sprite, anchor_x=120, anchor_y=178, breathe=0):
    """Composites a character sprite (RGBA) onto the 240x240 room background.

    Native sprite is 67x120. In hardware, it is scaled to 78x(140+breathe),
    with bottom foot anchored at anchor_y=178, centered horizontally around x=120.
    """
    canvas = room_bg.copy()

    # Target display dimensions
    orig_w, orig_h = char_sprite.size
    target_w = int(orig_w * 78 / 67 + 0.5)
    target_h = int(orig_h * 140 / 120 + breathe + 0.5)

    # Nearest neighbor scaling matching hardware LCD
    scaled_char = char_sprite.resize((target_w, target_h), Image.Resampling.NEAREST)

    # Position on canvas
    paste_x = anchor_x - target_w // 2
    paste_y = anchor_y - target_h

    canvas.paste(scaled_char, (paste_x, paste_y), scaled_char)
    return canvas

def make_contact_sheet(frames, labels, title="Action Keyframes"):
    """Creates a clean contact sheet with checkerboard alpha and labels."""
    n = len(frames)
    thumb_sizes = [(frame.width * 2, frame.height * 2) for frame in frames]
    max_thumb_h = max(h for _, h in thumb_sizes)
    pad = 16
    header_h = 40
    sheet_w = pad + sum(w + pad for w, _ in thumb_sizes)
    sheet_h = header_h + max_thumb_h + pad * 2 + 20

    sheet = Image.new("RGB", (sheet_w, sheet_h), (245, 243, 240))
    draw = ImageDraw.Draw(sheet)

    # Title
    draw.text((pad, 12), title, fill=(80, 50, 65))

    # Checkerboard tile
    tile = Image.new("RGB", (12, 12), (230, 230, 230))
    td = ImageDraw.Draw(tile)
    td.rectangle([0, 0, 5, 5], fill=(255, 255, 255))
    td.rectangle([6, 6, 11, 11], fill=(255, 255, 255))

    x = pad
    for frame, label, (thumb_w, thumb_h) in zip(frames, labels, thumb_sizes):
        y = header_h + pad + (max_thumb_h - thumb_h)

        # Draw background checkerboard
        for cy in range(0, thumb_h, 12):
            for cx in range(0, thumb_w, 12):
                sheet.paste(tile, (x + cx, y + cy))

        # Card border
        draw.rectangle([x - 1, y - 1, x + thumb_w, y + thumb_h], outline=(200, 190, 185))

        # Paste 2x nearest-neighbor frame
        scaled = frame.resize((thumb_w, thumb_h), Image.Resampling.NEAREST)
        sheet.paste(scaled, (x, y), scaled)

        # Label below
        draw.text((x + 4, y + thumb_h + 6), label, fill=(100, 70, 80))
        x += thumb_w + pad

    return sheet

def build_action_preview(action_name, frame_images, durations_ms, mode="coding", speech=None, output_dir=None):
    """Assembles contact sheet and animated GIF previews."""
    out_dir = Path(output_dir or BUILD_DIR / action_name)
    out_dir.mkdir(parents=True, exist_ok=True)

    # 1. Contact Sheet
    labels = [f"F{i+1}: {d}ms" for i, d in enumerate(durations_ms)]
    contact_sheet = make_contact_sheet(frame_images, labels, title=f"Action: {action_name.upper()} ({sum(durations_ms)}ms loop)")
    contact_sheet_path = out_dir / f"{action_name}_contact_sheet.png"
    contact_sheet.save(contact_sheet_path)

    # 2. Composite Frames in 240x240 Room
    room_bg = get_clean_room_background(mode=mode, speech=speech)
    room_frames_240 = []
    room_frames_720 = []

    for frame in frame_images:
        comp_240 = composite_character_on_room(room_bg, frame)
        comp_720 = comp_240.resize((720, 720), Image.Resampling.NEAREST)
        room_frames_240.append(comp_240)
        room_frames_720.append(comp_720)

    # 3. Export GIFs
    gif_240_path = out_dir / f"{action_name}_240.gif"
    gif_720_path = out_dir / f"{action_name}_preview_720.gif"

    room_frames_240[0].save(
        gif_240_path,
        save_all=True,
        append_images=room_frames_240[1:],
        duration=durations_ms,
        loop=0
    )

    room_frames_720[0].save(
        gif_720_path,
        save_all=True,
        append_images=room_frames_720[1:],
        duration=durations_ms,
        loop=0
    )

    # 4. Save metadata JSON
    meta = {
        "action": action_name,
        "mode": mode,
        "frame_count": len(frame_images),
        "durations_ms": durations_ms,
        "total_cycle_ms": sum(durations_ms),
        "contact_sheet": str(contact_sheet_path),
        "gif_240": str(gif_240_path),
        "gif_720": str(gif_720_path)
    }
    (out_dir / "meta.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")

    print(f"Action preview generated for '{action_name}':")
    print(f"  - Contact Sheet: {contact_sheet_path}")
    print(f"  - 240x240 GIF:   {gif_240_path}")
    print(f"  - 720x720 GIF:   {gif_720_path}")
    return meta

def main():
    parser = argparse.ArgumentParser(description="Desk Sprite Action Preview Tool")
    parser.add_argument("--action", default="idle", help="Action name (idle, coding, cheer, etc.)")
    parser.add_argument("--frames", nargs="+", help="Paths to frame PNG files")
    parser.add_argument("--durations", nargs="+", type=int, help="Durations per frame in ms")
    parser.add_argument("--mode", default="idle", help="Room mode (idle, coding, meeting, sleep)")
    parser.add_argument("--speech", help="Custom speech text")
    parser.add_argument("--test", action="store_true", help="Run self-test with existing idle frames")
    parser.add_argument("--output", help="Output directory")
    args = parser.parse_args()

    if args.test or not args.frames:
        # Self-test using existing idle open/blink
        open_p = ROOT / "assets/concepts/sakura-green/idle-demo/idle-open-128-source.png"
        blink_p = ROOT / "assets/concepts/sakura-green/idle-demo/idle-blink-128-source.png"
        if not open_p.exists() or not blink_p.exists():
            print("Cannot run self-test: idle assets not found.")
            return
        frames = [Image.open(open_p).convert("RGBA"), Image.open(blink_p).convert("RGBA")]
        # Idle cycle: 5300ms total, blink 225ms, open 5075ms
        durations = [5075, 225]
        build_action_preview("idle_selftest", frames, durations, mode="idle", speech="我在，慢慢来。")
        return

    frames = [Image.open(p).convert("RGBA") for p in args.frames]
    durations = args.durations or [500] * len(frames)
    if len(durations) != len(frames):
        durations = [durations[0]] * len(frames)
    build_action_preview(args.action, frames, durations, mode=args.mode, speech=args.speech, output_dir=args.output)

if __name__ == "__main__":
    main()
