"""Build the same native co-op tab for Peacock and the 3.300 local hub."""
import json
from pathlib import Path

PAUSE = '003EAC72BD9402A6'
PAUSE_PATH = '/children/0/children/0/children/1/children/$if $not $isludeocloud/$then/1'
HUB = '006431586DD52311'
PATH = '/$datacontext/do/children/$mergearrays/3/children/$mergearrays/1'
ROOT = Path(__file__).resolve().parents[1]
NAME = 'WorldOfCooperation.plugin.js'
TRANSLATIONS = json.loads((ROOT/'tools/NativeText.json').read_text('utf8'))


def tab(ru=False, pause=False):
    def label(en, other):
        # Resolve inside the game, including Peacock's shared HubPageData.
        # Keep every action, menu id and user input outside the expression.
        if ru is None:
            result=en
            for code, mapping in reversed(TRANSLATIONS.items()):
                if mapping[en]!=en:
                    result = {'$if $eq($currentlocaletext,'+code+')': {'$then': mapping[en], '$else': result}}
            return {'$if $eq($currentlocaletext,ru)': {'$then': other, '$else': result}}
        if isinstance(ru,str):
            return TRANSLATIONS[ru][en]
        return other if ru else en

    # Match the stock 10 by 3 grid. Settings and controls are independent
    # targets in the hub and in the standard pause page, even before hosting.
    prefix = 'WocP29Pause_' if pause else 'WocP29Hub_'
    def pin(name):
        return {'fire-page-pin': {'name': prefix + name}}

    def dialog(title, text, rows):
        # Stock generic dialogs close on cancel. Only the selected button
        # can publish a signal. There is deliberately no command on Back.
        assert 1 <= len(rows) <= 3 or (len(rows)==4 and rows[-1][1]==pin('leave'))
        buttons = [{'label': caption, 'icon': 'arrowright'} for caption, _ in rows]
        buttons.append({'label': label('Back', 'Назад'), 'type': 'cancel'})
        return {'show-modal': {
            'config': {'view': 'menu3.modal.ModalDialogGeneric', 'buttons': buttons,
                       'data': {'title': title, 'description': text}},
            'onbutton': [action for _, action in rows]}}

    def option(key, title, description):
        return title, dialog(title, description, [
            (label('On', 'Включить'), pin(key+'_on')),
            (label('Off', 'Выключить'), pin(key+'_off'))])

    together = label('Playing together', 'Совместная игра')
    display = label('HUD and privacy', 'Интерфейс и приватность')
    settings = dialog(label('Co-op settings', 'Настройки кооператива'),
                      label('Changes apply on this PC.', 'Изменения действуют на этом компьютере.'), [
        (together, dialog(together, label('Mission start and connection', 'Загрузка задания и связь'), [
            option('follow', label('Follow the host', 'Загрузка за хостом'),
                   label('Try to open the mission the host starts. If the menu stays open, select it manually.',
                         'Попытаться открыть задание хоста. Если меню осталось открытым, выберите задание вручную.')),
            option('wait', label('Wait for partner', 'Ожидание напарника'),
                   label('Wait up to 90 seconds for your partner to load the mission.',
                         'Ждать до 90 секунд, пока напарник загружает задание.')),
            option('auto', label('Auto reconnect', 'Переподключение'),
                   label('Try to rejoin after a connection loss.', 'Восстанавливать связь после разрыва.'))])),
        (display, dialog(display, label('Choose what appears on screen.', 'Выберите, что показывать на экране.'), [
            option('hud', label('Co-op HUD', 'Панель кооператива'),
                   label('Show partner and connection status.', 'Показывать состояние напарника и связи.')),
            option('radar', label('Team map', 'Карта группы'),
                   label('Show the team map during a mission.', 'Показывать карту группы во время задания.')),
            option('stream', label('Streamer mode', 'Режим стримера'),
                   label('Mask session codes and addresses in the co-op interface.',
                         'Скрывать коды и адреса в интерфейсе кооператива.'))])),
        (label('All settings', 'Все настройки'), pin('settings'))])

    invite = label('Invite partner', 'Пригласить напарника')
    team = label('Team actions', 'Команды группы')
    session = dialog(label('My session', 'Мой сеанс'),
                     label('Check the connection or get ready together.', 'Проверьте связь или подготовьтесь к старту.'), [
        (label('Session and bot', 'Сеанс и бот'), dialog(label('Session and bot', 'Сеанс и бот'),
            label('Start ECHO in solo play. Use F5 for /stay, /follow, /mark and /down.',
                  'Добавьте ECHO в одиночной игре. Команды в чате F5 — /stay, /follow, /mark и /down.'), [
                (label('Session details', 'Сведения о сеансе'), pin('play')),
                (label('Add test bot', 'Добавить бота'), pin('addbot')),
                (label('Remove test bot', 'Убрать бота'), pin('removebot'))])),
        (invite, dialog(invite, label('Only the host can send an invitation.', 'Приглашения доступны хосту.'), [
            (label('Copy LAN address', 'Копировать локальный IP'), pin('lan')),
            (label('Copy relay code', 'Копировать код сеанса'), pin('copy')),
            (label('Invite via Steam', 'Пригласить через Steam'), pin('invite'))])),
        (team, dialog(team, label('Coordinate with your partner.', 'Согласуйте действия с напарником.'), [
            (label('Connection status', 'Состояние связи'), pin('status')),
            (label('Ready check', 'Проверить готовность'), pin('ready')),
            (label('Countdown', 'Обратный отсчёт'), pin('countdown'))])),
        (label('End session', 'Закрыть сеанс'), pin('leave'))])

    def tile(key, title, prompt, icon, image, col, row, shape):
        width, height = {'Large': (4, 3), 'Tall': (2, 3), 'Small': (2, 1.5)}[shape]
        # Native command used by the game for one-shot page actions.
        # Nothing fires on navigation, focus, page expansion or localization.
        command = {'settings': settings, 'play': session}.get(key, pin(key))
        headline = {'view': 'menu3.basic.HeadlineElement', 'selectable': False, 'pressable': False,
                    'data': {'header': prompt, 'title': title, 'typeicon': icon}}
        return {'view': 'menu3.basic.MenuTile'+shape,
                'id': ('pause_woc_' if pause else 'woc_') + key,
                'row': row, 'col': col, 'nrows': height, 'ncols': width, 'selectable': True, 'pressable': True,
                'data': {'title': title, 'header': prompt, 'icon': icon, 'image': '$res images/'+image},
                'actions': {'accept': command,
                            'select': {'replace-children': {'target': 'headline_container', 'children': [headline]}},
                            'deselect': {'replace-children': {'target': 'headline_container', 'children': []}}}}

    tiles = [
        tile('host', label('Create session', 'Создать сеанс'), label('Invite a partner', 'Пригласить напарника'),
             'arrowright', 'gamemodes/tile_multiplayer_invite.jpg', 0, 0, 'Large'),
        tile('join', label('Join session', 'Подключиться'), label('Code or IP', 'Код или IP'),
             'location', 'gamemodes/tile_multiplayer_matchmaking.jpg', 4, 0, 'Tall'),
        tile('play', label('My session', 'Мой сеанс'), label('Team', 'Команда'),
             'profile', 'gamemodes/presets/tile_invite_category.jpg', 6, 0, 'Small'),
        tile('mission', label('Mission', 'Задание'), label('Progress', 'Прогресс'),
             'location', 'woc/mission.png', 6, 1.5, 'Small'),
        tile('settings', label('Settings', 'Настройки'), label('Co-op', 'Кооператив'),
             'settings', 'gamemodes/briefing_ghostmode.jpg', 8, 0, 'Small'),
        tile('controls', label('Controls', 'Управление'), label('Bindings', 'Клавиши'),
             'settings', 'woc/controls.png', 8, 1.5, 'Small'),
    ]
    page = {'id': 'category_woc_pause' if pause else 'category_woc_p29', 'controller': 'categoryitem',
            'view': 'menu3.basic.CategoryElement', 'data': {'title': label('Co-op', 'Кооператив'), 'icon': 'challenge'},
            'children': [{'controller': 'group', 'row': 1, 'nrows': 3, 'ncols': 10, 'layoutchildren': True,
                          'children': tiles}]}
    if not pause:
        page['actions'] = {'activated': {'set-value': {'target': '$.@global.CurrentBackgroundImage',
                                                       'value': 'images/backgrounds/menu_bg.jpg'}}}
    return page


def files(lang):
    locale = None if lang == 'auto' else lang == 'ru'
    page = tab(locale)
    patch = {'file': HUB, 'type': 'JSON', 'patch': [{'op': 'add', 'path': PATH, 'value': page}]}
    manifest = {'id': 'CrystalMaze.WorldOfCooperation.Menu', 'name': 'World of Cooperation - Hub ('+lang.upper()+')',
                'version': '1.7.2', 'frameworkVersion': '2.32.3', 'authors': ['Crystal Maze'],
                'description': 'Offline Co-op tab. Leave HUB disabled when playing through Peacock.',
                'contentFolders': ['content']}
    plugin = '''// World of Cooperation. Install one language only. GPL-3.0.
module.exports = function WorldOfCooperation(controller) {
    const manager = controller && controller.configManager
    if (!manager || typeof manager.getConfig !== "function") return
    const raw = manager.getConfig("HubPageData", false)
    const hub = typeof raw === "string" ? JSON.parse(raw) : raw
    const nodes = children => Array.isArray(children) ? children : children?.$mergearrays
    const pages = nodes(hub?.$datacontext?.do?.children)
    if (!Array.isArray(pages)) return
    const panel = pages.find(node => node?.controller === "category" &&
        nodes(node.children)?.some(tab => tab?.id === "category_featured"))
    if (!panel) return
    const tabs = nodes(panel.children)
    const existing = tabs.findIndex(tab => tab?.id === "category_woc_p29")
    const coop = '''+json.dumps(page, ensure_ascii=False, indent=4).replace('\n', '\n    ')+'''
    if (existing >= 0) tabs.splice(existing, 1, coop)
    else tabs.splice(tabs.findIndex(tab => tab?.id === "category_featured") + 1, 0, coop)
    if (typeof raw === "string") manager.configs.HubPageData = JSON.stringify(hub)
    else if (manager.configs && manager.configs.HubPageData !== hub) manager.configs.HubPageData = hub
}
'''
    # Both menu providers resolve these images from the single installed pause package.
    pause_manifest = dict(manifest, blobsFolders=['blobs'], id='CrystalMaze.WorldOfCooperation.Pause',
                          name='World of Cooperation - Pause ('+lang.upper()+')',
                          version='1.6.2', description='Co-op in the 3.300 pause menu. Enable this module on both PCs.')
    if locale is None:
        manifest.update(description='Adds the Co-op tab to the offline menu. Leave HUB disabled when playing through Peacock.')
        pause_manifest.update(description='Use local game text for the pause tab. Enable this module on both PCs.')
    pause_patch = {'file': PAUSE, 'type': 'JSON',
                   'patch': [{'op': 'add', 'path': PAUSE_PATH, 'value': tab(locale, pause=True)}]}
    return {'SMF/WorldOfCooperationPause/manifest.json': json.dumps(pause_manifest, indent=2)+'\n',
            'SMF/WorldOfCooperationPause/content/chunk0/'+PAUSE+'.JSON.patch.json':
                json.dumps(pause_patch, ensure_ascii=False, indent=2)+'\n',
            'Peacock/plugins/'+NAME: plugin,
            'SMF/WorldOfCooperationMenu/manifest.json': json.dumps(manifest, indent=2)+'\n',
            'SMF/WorldOfCooperationMenu/content/chunk0/'+HUB+'.JSON.patch.json':
                json.dumps(patch, ensure_ascii=False, indent=2)+'\n'}


if __name__ == '__main__':
    for lang in ('auto', 'en', 'ru'):
        for name, text in files(lang).items():
            file = ROOT/'NativeMenu'/lang/name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(text.encode())
