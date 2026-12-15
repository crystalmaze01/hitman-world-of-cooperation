"""Check the real deployable menu packages, including the shared UI images."""
import json
import struct
import unittest

from NativeMenu import ROOT, files


class MenuArt(unittest.TestCase):
    def test_pause_owns_the_shared_images_once(self):
        names = ('mission', 'controls')
        master = {}
        for lang in ('auto', 'ru', 'en'):
            base = ROOT/'NativeMenu'/lang
            pause = base/'SMF/WorldOfCooperationPause'
            hub = base/'SMF/WorldOfCooperationMenu'
            self.assertEqual(json.loads((pause/'manifest.json').read_bytes())['blobsFolders'], ['blobs'])
            self.assertNotIn('blobsFolders', json.loads((hub/'manifest.json').read_bytes()))
            self.assertEqual(set(base.rglob('*.png')), {pause/'blobs/images/woc'/f'{key}.png' for key in names})
            for key in names:
                data = (pause/'blobs/images/woc'/f'{key}.png').read_bytes()
                self.assertEqual(data[:8], b'\x89PNG\r\n\x1a\n')
                self.assertEqual(struct.unpack_from('>II', data, 16), (1024, 576))
                self.assertEqual(master.setdefault(key, data), data)
            for path, text in files(lang).items():
                self.assertEqual((base/path).read_text('utf-8'), text, path)
                if path.endswith('manifest.json'):
                    continue
                for key in names:
                    self.assertEqual(text.count(f'$res images/woc/{key}.png'), 1, path)
        self.assertNotEqual(master['mission'], master['controls'])
