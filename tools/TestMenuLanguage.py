"""Evaluate the one built-in condition generated for native co-op labels."""
import unittest
from NativeMenu import tab, TRANSLATIONS


def expand(value, locale):
    if isinstance(value, list):
        return [expand(v, locale) for v in value]
    if not isinstance(value, dict):
        return value
    cond = '$if $eq($currentlocaletext,'
    key=next((k for k in value if k.startswith(cond)),None)
    if key:
        code=key[len(cond):-1]
        branch=value[key]
        if code not in {'ru',*TRANSLATIONS} or set(value)!={key} or set(branch)!={'$then','$else'}:
            raise ValueError('Unexpected label expression')
        result=expand(branch['$then' if locale==code else '$else'],locale)
        if not isinstance(result,str) or not result:
            raise ValueError('Language selection must only affect text')
        return result
    return {k: expand(v, locale) for k, v in value.items()}


class NativeLanguage(unittest.TestCase):
    def test_auto_tiles_and_help(self):
        for pause in (False, True):
            auto = tab(None, pause)
            for code in ('ru', 'en', 'fr', 'it', 'de', 'es', 'mx', 'br', 'pl', 'cn', 'jp', 'tc', ''):
                with self.subTest(pause=pause, code=code):
                    self.assertEqual(expand(auto, code), tab(code if code in TRANSLATIONS else code == 'ru', pause))

    def test_one_screen_and_explicit_actions_on_both_pages(self):
        for pause in (True,False):
            group=tab(True,pause)['children'][0]
            self.assertEqual([x['data']['title'] for x in group['children']],
                             ['Создать сеанс','Подключиться','Мой сеанс','Задание','Настройки','Управление'])
            self.assertEqual(sum(x['ncols']*x['nrows'] for x in group['children']),30)
            for x in group['children']:
                prefix='WocP29Pause_' if pause else 'WocP29Hub_'
                key=x['id'].split('_')[-1]
                if key in ('settings','play'):
                    self.assertEqual(set(x['actions']['accept']),{'show-modal'})
                else:
                    self.assertEqual(x['actions']['accept'],{'fire-page-pin':{'name':prefix+key}})
                self.assertNotIn('fire-page-pin',str(x['actions']['select']))
                self.assertNotIn('fire-page-pin',str(x['actions']['deselect']))

    def test_native_branches_preserve_navigation(self):
        for pause in (True,False):
            prefix='WocP29Pause_' if pause else 'WocP29Hub_'
            def path(value):
                if 'fire-page-pin' in value:
                    name = value['fire-page-pin']['name']
                    self.assertTrue(name.startswith(prefix))
                    return name[len(prefix):]
                body = value['show-modal']
                self.assertEqual(set(body), {'config','onbutton'})
                buttons = body['config']['buttons']
                self.assertEqual(buttons[-1]['type'],'cancel')
                self.assertEqual(len(body['onbutton']),len(buttons)-1)
                self.assertLessEqual(len(buttons),5)
                if len(buttons)==5:
                    self.assertTrue(body['onbutton'][-1]['fire-page-pin']['name'].endswith('_leave'))
                return [path(b) for b in body['onbutton']]
            for lang in (False,True,None,*TRANSLATIONS):
                tiles = tab(lang,pause)['children'][0]['children']
                options = lambda names: [[k+'_on',k+'_off'] for k in names]
                self.assertEqual([path(t['actions']['accept']) for t in tiles],
                    ['host','join',[['play','addbot','removebot'],['lan','copy','invite'],['status','ready','countdown'],'leave'],
                     'mission',[options(('follow','wait','auto')),options(('hud','radar','stream')),'settings'],
                     'controls'])

    def test_two_clients_share_one_template(self):
        page = tab(None)
        self.assertEqual(expand(page, 'ru')['data']['title'], 'Кооператив')
        self.assertEqual(expand(page, 'en')['data']['title'], 'Co-op')
        self.assertEqual(expand(page, 'ru')['data']['title'], 'Кооператив')
