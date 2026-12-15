"""Pass generated SMF menu callbacks to the real C++ parser. Requires CheckHubDispatch.exe."""
import json
from pathlib import Path
import subprocess
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
import NativeMenu

root = Path(__file__).resolve().parents[1]
for lang in ('en', 'ru', 'auto'):
    generated = NativeMenu.files(lang)
    for name, text in generated.items():
        if (root / 'NativeMenu' / lang / name).read_bytes() != text.encode():
            raise ValueError(f'Stale generated file {lang}/{name}')
    for surface,resource,count,args in (('hub', NativeMenu.HUB, 6, []), ('pause', NativeMenu.PAUSE, 6, ['pause'])):
        patch = json.loads(next(text for name, text in generated.items() if name.endswith(resource+'.JSON.patch.json')))
        page = patch['patch'][0]['value']
        cases = []
        commands = set()

        prefix='WocP29Pause_' if surface=='pause' else 'WocP29Hub_'
        def follow(action):
            if 'show-modal' in action:
                modal=action['show-modal']
                cases.extend([('ignore', action), ('ignore', modal), ('ignore', modal['config']),
                              ('ignore',modal['onbutton'])])
                for child in modal['onbutton']:
                    follow(child)
                return
            pin = action['fire-page-pin']
            key = pin["name"].removeprefix(prefix)
            if key in commands or not pin["name"].startswith(prefix):
                raise ValueError(f'Bad or repeated command {key}')
            commands.add(key)
            cases.extend([(key, action), (key, [action]), ('ignore', {'accept': action}),
                          ('ignore', [action, action]), (key,pin),(key,[pin]),(key,pin["name"]),(key,[pin["name"]]),
                          ("ignore",dict(pin,extra="discard")),
                          ("ignore",{"fire-page-pin":dict(pin,extra="discard")}),
                          ("ignore",{"nested":action})])
        tiles=page['children'][0]['children']
        for tile in tiles:
            cases.extend([('ignore',tile['actions'][name]) for name in ('select','deselect')])
            follow(tile['actions']['accept'])
        if len(tiles)!=count or len(commands)!=27 or 'leave' not in commands:
            raise ValueError(f'Unexpected menu commands {commands}')
        data = ''.join(key+' '+json.dumps(obj, separators=(',', ':'))+'\n' for key,obj in cases)
        run = subprocess.run([sys.argv[1], *args], input=data, text=True, capture_output=True, check=True)
        print('PASS', lang, surface, 'distinct_commands='+str(len(commands)), run.stdout.strip())
