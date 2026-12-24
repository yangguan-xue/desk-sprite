"""Build and test the shared C UI, scheduler, touch logic, and export real pixels.

Run in Linux/macOS (or WSL) with a C99 compiler and Pillow:
  python3 tools/test_sakura_ui.py --cc cc --sanitize
Outputs are ignored under firmware/build/sakura-preview/.
"""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess

ROOT=Path(__file__).resolve().parents[1]

HOST_TESTS=[
    (
        'test_sakura_ui',
        ['firmware/tests/test_sakura_ui.c','firmware/src/ui/ui_sakura.c'],
        ['-lm'],
    ),
    (
        'test_alert_scheduler',
        [
            'firmware/tests/test_alert_scheduler.c',
            'firmware/src/engine/alert_filter.c',
            'firmware/src/engine/alert_queue.c',
        ],
        [],
    ),
    (
        'test_touch_gestures',
        [
            'firmware/tests/test_touch_gestures.c',
            'firmware/src/hal/touch_button.c',
            'firmware/src/engine/action_reporter.c',
            'firmware/src/engine/touch_action.c',
            'firmware/src/engine/alert_filter.c',
            'firmware/src/engine/alert_queue.c',
        ],
        [],
    ),
    (
        'test_pet_animator',
        [
            'firmware/tests/test_pet_animator.c',
            'firmware/src/engine/pet_animator.c',
        ],
        [],
    ),
]

def main():
    p=argparse.ArgumentParser();p.add_argument('--cc',default=os.environ.get('CC','cc'));p.add_argument('--sanitize',action='store_true');args=p.parse_args()
    output=ROOT/'firmware/build/sakura-preview';output.mkdir(parents=True,exist_ok=True)
    cc=shlex.split(args.cc)
    if not cc or shutil.which(cc[0]) is None:
        raise SystemExit(f'Missing C compiler: {args.cc}')
    flags=[
        '-Wall','-Wextra','-Werror','-std=c99','-g',
        '-I'+str(ROOT/'firmware/src/include'),
        '-I'+str(ROOT/'firmware/tests'),
    ]
    if args.sanitize:flags+=['-fsanitize=address,undefined','-fno-omit-frame-pointer']
    for name,sources,extra in HOST_TESTS:
        subprocess.run(cc+flags+[str(ROOT/s) for s in sources]+extra+['-o',str(output/name)],check=True)
        subprocess.run([str(output/name)],check=True)
    renderer=str(ROOT/'firmware/src/ui/ui_sakura.c')
    subprocess.run(cc+flags+[str(ROOT/'firmware/sim/sakura_export.c'),renderer,'-lm','-o',str(output/'sakura_export')],check=True)
    states=['idle','focus','meeting','night','done','alert','stale','empty','blink','invalid-utf8']
    for state in states:subprocess.run([str(output/'sakura_export'),state,str(output/f'{state}.ppm')],check=True)
    try:
        from PIL import Image,ImageDraw
    except ImportError:
        print(f'C tests passed; PPMs exported to {output}. Install Pillow for PNG previews.');return
    for state in states:
        with Image.open(output/f'{state}.ppm') as img:
            img.save(output/f'{state}.png')
            img.resize((720,720),Image.Resampling.NEAREST).save(output/f'{state}-720.png')
    gallery=Image.new('RGB',(768,560),'#f7ebf2');draw=ImageDraw.Draw(gallery)
    for i,state in enumerate(['idle','focus','night','done','alert','empty']):
        x=12+(i%3)*252;y=12+(i//3)*276
        gallery.paste(Image.open(output/f'{state}.png'),(x,y));draw.text((x,y+245),state,fill='#63384f')
    gallery.save(output/'states.png')
    frames=[]
    for state in ['idle']*6+['blink']+['idle']*2:
        frames.append(Image.open(output/f'{state}-720.png').convert('RGB'))
    frames[0].save(output/'idle.gif',save_all=True,append_images=frames[1:],duration=300,loop=0)
    print(f'Passed; previews: {output}')
if __name__=='__main__':main()
