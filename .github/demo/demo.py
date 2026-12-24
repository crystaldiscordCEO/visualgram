import base64
import ctypes
import io
import json
import os
import pathlib
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import traceback
from ctypes import wintypes

from tl import Schema

ROOT = pathlib.Path(__file__).resolve().parents[2]
WORK = ROOT / 'demo'
TL = Schema(ROOT / 'Telegram/SourceFiles/mtproto/scheme/api.tl')
UPDATE, LOGIN, WIDGETS = -1, -2, -3
ME, FRIEND, OTHER = 5000000001, 5000000002, 5000000003
NOW = int(time.time())


def user(id, name, **fields):
    return 'user', dict(
        id=id,
        access_hash=id * 7,
        first_name=name,
        status=('userStatusRecently', {}),
        **fields)


USERS = [
    user(ME, 'Моя', last_name='Учётка', self=True, username='real_name', phone='380441112233'),
    user(FRIEND, 'Друг', last_name='Из мода', contact=True, mutual_contact=True, username='friend_test', phone='380445556677'),
    user(OTHER, 'Второй', last_name='Друг', contact=True, mutual_contact=True, phone='380448889900'),
]

FILES = ['cake', 'diamond', 'star_reaction/appear', 'gram', 'greeting', 'robot', 'phone', 'palette', 'sleep']
ANIMATIONS = ROOT / 'Telegram/Resources/animations'
STICKERS = {}
for index, name in enumerate(FILES):
    path = ANIMATIONS / (name + '.tgs')
    if path.exists():
        STICKERS[9000 + index] = path.read_bytes()


def document(id):
    return 'document', dict(
        id=id,
        access_hash=1,
        file_reference=b'ref',
        date=NOW,
        mime_type='application/x-tgsticker',
        size=len(STICKERS[id]),
        dc_id=2,
        attributes=[
            ('documentAttributeImageSize', dict(w=512, h=512)),
            ('documentAttributeCustomEmoji', dict(alt='🎁', stickerset=('inputStickerSetEmpty', {}))),
            ('documentAttributeFilename', dict(file_name='AnimatedSticker.tgs')),
        ])


GIFTS = []
for index, id in enumerate(STICKERS):
    price = [15, 25, 50, 100, 100, 200, 500, 1000, 2500][index]
    extra = {}
    if index == 4:
        extra = dict(limited=True, availability_remains=1200, availability_total=5000)
    if index == 5:
        extra = dict(
            limited=True, sold_out=True, availability_remains=0, availability_total=2000,
            first_sale_date=NOW - 900000, last_sale_date=NOW - 800000)
    if index == 6:
        extra = dict(require_premium=True, limited=True, availability_remains=10, availability_total=500)
    GIFTS.append(('starGift', dict(
        id=5170000000000000000 + index,
        sticker=document(id),
        stars=price,
        convert_stars=price * 85 // 100,
        **extra)))

SETTINGS = ('peerNotifySettings', {})
STATE = dict(pts=1, message=100)
MESSAGES = {ME: [], FRIEND: [], OTHER: []}


def peer(id):
    return 'peerUser', dict(user_id=id)


def message(chat, text, out):
    STATE['message'] += 1
    value = 'message', dict(
        id=STATE['message'],
        peer_id=peer(chat),
        date=int(time.time()),
        message=text,
        out=out)
    MESSAGES[chat].append(value)
    return value


message(FRIEND, 'Привет! Поставил мод, жду подарок', False)
message(OTHER, 'Как дела?', False)


def dialog(chat):
    last = MESSAGES[chat][-1][1]['id'] if MESSAGES[chat] else 0
    return 'dialog', dict(
        peer=peer(chat), top_message=last, read_inbox_max_id=last, read_outbox_max_id=last,
        unread_count=0, unread_mentions_count=0, unread_reactions_count=0, unread_poll_votes_count=0,
        notify_settings=SETTINGS)


def state():
    return 'updates.state', dict(pts=STATE['pts'], qts=1, date=int(time.time()), seq=1, unread_count=0)


def dialogs(chats):
    return dict(
        dialogs=[dialog(chat) for chat in chats],
        messages=[MESSAGES[chat][-1] for chat in chats if MESSAGES[chat]],
        chats=[],
        users=USERS)


def input_id(value):
    name, fields = value
    return ME if name in ('inputPeerSelf', 'inputUserSelf') else fields.get('user_id', 0)


def full_user(id):
    return 'users.userFull', dict(
        full_user=('userFull', dict(
            id=id,
            settings=('peerSettings', {}),
            notify_settings=SETTINGS,
            common_chats_count=0,
            can_pin_message=True,
            display_gifts_button=True,
            stargifts_count=1 if id == FRIEND else None)),
        chats=[],
        users=USERS)


def saved_gifts(id):
    gifts = [('savedStarGift', dict(
        from_id=peer(OTHER), date=NOW - 3600, gift=GIFTS[1], msg_id=5, convert_stars=20))]
    gifts = gifts if id == FRIEND else []
    return 'payments.savedStarGifts', dict(count=len(gifts), gifts=gifts, chats=[], users=USERS)


def history(fields):
    chat = input_id(fields['peer'])
    items = list(reversed(MESSAGES.get(chat, [])))
    offset = fields['offset_id']
    start = next((i for i, item in enumerate(items) if item[1]['id'] < offset), len(items)) if offset else 0
    start = max(0, start + fields['add_offset'])
    return 'messages.messages', dict(
        messages=items[start:start + fields['limit']], topics=[], chats=[], users=USERS)


def send(fields):
    chat = input_id(fields['peer'])
    print('SENT', chat, json.dumps(fields['message'], ensure_ascii=False), flush=True)
    value = message(chat, fields['message'], True)
    STATE['pts'] += 1
    if len(MESSAGES[chat]) % 2:
        return 'updates', dict(
            updates=[
                ('updateMessageID', dict(id=value[1]['id'], random_id=fields['random_id'])),
                ('updateNewMessage', dict(message=value, pts=STATE['pts'], pts_count=1)),
            ],
            users=USERS, chats=[], date=value[1]['date'], seq=0)
    return 'updateShortSentMessage', dict(
        id=value[1]['id'], pts=STATE['pts'], pts_count=1, date=value[1]['date'], out=True)


def stars_status(fields):
    amount = ('starsTonAmount', dict(amount=0)) if fields.get('ton') else ('starsAmount', dict(amount=0, nanos=0))
    return 'payments.starsStatus', dict(balance=amount, chats=[], users=[])


def file(fields):
    data = STICKERS.get(fields['location'][1].get('id'), b'')
    return 'upload.file', dict(
        type=('storage.fileUnknown', {}), mtime=NOW,
        bytes=data[fields['offset']:fields['offset'] + fields['limit']])


def gift_option(months, currency, amount):
    return 'premiumGiftCodeOption', dict(users=1, months=months, currency=currency, amount=amount)


PROMO = 'help.premiumPromo', dict(
    status_text='', status_entities=[], video_sections=[], videos=[], users=[],
    period_options=[
        ('premiumSubscriptionOption', dict(months=1, currency='USD', amount=499, bot_url='')),
        ('premiumSubscriptionOption', dict(months=12, currency='USD', amount=3599, bot_url='')),
    ])

def config(**values):
    return 'help.appConfig', dict(hash=1, config=('jsonObject', dict(value=[
        ('jsonObjectValue', dict(key=key, value=('jsonBool', dict(value=value)))) for key, value in values.items()])))


def country(iso, name, code, pattern):
    return 'help.country', dict(iso2=iso, default_name=name, country_codes=[
        ('help.countryCode', dict(country_code=code, patterns=[pattern]))])


ANSWERS = {
    'help.getAppConfig': lambda f: config(premium_purchase_blocked=False, stars_purchase_blocked=False),
    'help.getCountriesList': lambda f: ('help.countriesList', dict(hash=1, countries=[
        country('UA', 'Ukraine', '380', 'XX XXX XX XX'), country('FT', 'Anonymous Numbers', '888', 'XXXX XXXX')])),
    'messages.getScheduledHistory': lambda f: ('messages.messages', dict(messages=[], topics=[], chats=[], users=[])),
    'messages.search': lambda f: ('messages.messages', dict(messages=[], topics=[], chats=[], users=[])),
    'messages.getPeerSettings': lambda f: ('messages.peerSettings', dict(
        settings=('peerSettings', {}), chats=[], users=[])),
    'updates.getState': lambda f: state(),
    'updates.getDifference': lambda f: ('updates.differenceEmpty', dict(date=int(time.time()), seq=1)),
    'messages.getDialogs': lambda f: ('messages.dialogs', dialogs([FRIEND, OTHER] if not f['offset_id'] else [])),
    'messages.getPinnedDialogs': lambda f: ('messages.peerDialogs', dict(state=state(), **dialogs([]))),
    'messages.getPeerDialogs': lambda f: ('messages.peerDialogs', dict(state=state(), **dialogs(
        [id for id in (input_id(p[1]['peer']) for p in f['peers'] if 'peer' in p[1]) if id in MESSAGES]))),
    'messages.getHistory': history,
    'messages.sendMessage': send,
    'users.getFullUser': lambda f: full_user(input_id(f['id'])),
    'contacts.getContacts': lambda f: ('contacts.contacts', dict(
        contacts=[('contact', dict(user_id=id, mutual=True)) for id in (FRIEND, OTHER)], saved_count=0, users=USERS)),
    'contacts.getBirthdays': lambda f: ('contacts.contactBirthdays', dict(contacts=[], users=[])),
    'contacts.getTopPeers': lambda f: ('contacts.topPeersDisabled', {}),
    'payments.getStarGifts': lambda f: ('payments.starGifts', dict(hash=1, gifts=GIFTS, chats=[], users=[])),
    'payments.getSavedStarGifts': lambda f: saved_gifts(input_id(f['peer'])),
    'payments.getStarGiftCollections': lambda f: ('payments.starGiftCollections', dict(collections=[])),
    'payments.getStarsStatus': stars_status,
    'payments.getPremiumGiftCodeOptions': lambda f: [
        gift_option(3, 'USD', 1199), gift_option(6, 'USD', 1599), gift_option(12, 'USD', 2899),
        gift_option(3, 'XTR', 1000), gift_option(6, 'XTR', 1500), gift_option(12, 'XTR', 2500)],
    'help.getPremiumPromo': lambda f: PROMO,
    'upload.getFile': file,
}


class Server:
    def __init__(self):
        self.listener = socket.create_server(('127.0.0.1', 17171))
        self.lock = threading.Lock()
        self.widgets = None
        self.ready = threading.Event()
        self.logged_in = threading.Event()
        self.unknown = set()
        self.client = None
        threading.Thread(target=self.run, daemon=True).start()

    def push(self, id, data):
        with self.lock:
            self.client.sendall(struct.pack('<ii', id, len(data) // 4) + data)

    def exactly(self, size):
        data = b''
        while len(data) < size:
            part = self.client.recv(size - len(data))
            if not part:
                raise EOFError
            data += part
        return data

    def run(self):
        self.client, _ = self.listener.accept()
        try:
            while True:
                id, count = struct.unpack('<ii', self.exactly(8))
                data = self.exactly(count * 4)
                try:
                    self.handle(id, data)
                except Exception:
                    traceback.print_exc()
                    sys.stderr.flush()
        except (EOFError, OSError):
            print('The application closed the connection', flush=True)

    def handle(self, id, data):
        if id == LOGIN:
            self.push(LOGIN, TL.write(USERS[0], 'User'))
            self.logged_in.set()
            return
        if id == WIDGETS:
            self.widgets = json.loads(data.decode())
            self.ready.set()
            return
        try:
            (name, fields), _ = TL.read(data)
        except KeyError as error:
            print('NOT PARSED', error, flush=True)
            return
        while 'query' in fields and isinstance(fields['query'], tuple):
            name, fields = fields['query']
        if name not in ANSWERS:
            if name not in self.unknown:
                self.unknown.add(name)
                print('NO ANSWER', name, flush=True)
            return
        answer = ANSWERS[name](fields)
        kind = TL.by_name[name][3]
        if kind.startswith('Vector'):
            kind = 'Vector<' + kind[7:].strip('<>') + '>'
        self.push(id, TL.write(answer, kind))

    def update(self, *updates):
        self.push(UPDATE, TL.write(('updates', dict(
            updates=list(updates), users=USERS, chats=[], date=int(time.time()), seq=0)), 'Updates'))

    def receive(self, chat, text):
        STATE['pts'] += 1
        value = message(chat, text, False)
        self.update(('updateNewMessage', dict(message=value, pts=STATE['pts'], pts_count=1)))

    def list(self):
        self.ready.clear()
        self.push(WIDGETS, b'')
        if not self.ready.wait(15):
            raise RuntimeError('The application does not answer')
        return [dict(zip(('cls', 'name', 'x', 'y', 'w', 'h'), item)) for item in self.widgets]


class Input(ctypes.Structure):
    class Union(ctypes.Union):
        class Key(ctypes.Structure):
            _fields_ = [
                ('vk', wintypes.WORD), ('scan', wintypes.WORD), ('flags', wintypes.DWORD),
                ('time', wintypes.DWORD), ('extra', ctypes.c_size_t)]

        class Mouse(ctypes.Structure):
            _fields_ = [
                ('dx', wintypes.LONG), ('dy', wintypes.LONG), ('data', wintypes.DWORD),
                ('flags', wintypes.DWORD), ('time', wintypes.DWORD), ('extra', ctypes.c_size_t)]
        _fields_ = [('key', Key), ('mouse', Mouse)]
    _fields_ = [('type', wintypes.DWORD), ('u', Union)]


KEYS = dict(ctrl=0x11, alt=0x12, shift=0x10, esc=0x1b, tab=9, enter=13, end=0x23, home=0x24, delete=0x2e, down=0x28)


class Screen:
    def __init__(self, server):
        self.server = server
        self.user32 = ctypes.windll.user32

    def key(self, code, up=False, char=False):
        event = Input(type=1)
        event.u.key = Input.Union.Key(0 if char else code, code if char else 0, (4 if char else 0) | (2 if up else 0), 0, 0)
        self.user32.SendInput(1, ctypes.byref(event), ctypes.sizeof(event))

    def keys(self, *names):
        codes = [KEYS.get(name) or ord(name.upper()) for name in names]
        for code in codes:
            self.key(code)
        for code in reversed(codes):
            self.key(code, up=True)
        time.sleep(0.7)

    def text(self, value):
        for index in range(0, len(value.encode('utf-16-le')), 2):
            code = int.from_bytes(value.encode('utf-16-le')[index:index + 2], 'little')
            self.key(code, char=True)
            self.key(code, up=True, char=True)
        time.sleep(0.4)

    def click(self, x, y, right=False):
        self.user32.SetCursorPos(int(x) - 3, int(y) - 3)
        time.sleep(0.15)
        self.user32.SetCursorPos(int(x), int(y))
        time.sleep(0.25)
        for flags in ((8, 16) if right else (2, 4)):
            self.user32.mouse_event(flags, 0, 0, 0, 0)
            time.sleep(0.08)
        time.sleep(0.8)

    def wheel(self, x, y, steps):
        self.user32.SetCursorPos(int(x), int(y))
        for _ in range(abs(steps)):
            self.user32.mouse_event(0x800, 0, 0, ctypes.c_ulong(-120 if steps > 0 else 120), 0)
            time.sleep(0.05)
        time.sleep(0.6)

    def find(self, text, cls=''):
        found = [
            w for w in self.server.list()
            if re.search(text, w['name'] or '') and cls in w['cls'] and w['w'] > 1 and w['h'] > 1]
        return found

    def wait(self, text, cls='', seconds=8):
        end = time.time() + seconds
        while True:
            found = self.find(text, cls)
            if found:
                return found
            if time.time() > end:
                raise RuntimeError(f'No widget with {text!r}')
            time.sleep(0.5)

    def press(self, text, cls='', index=0, right=False):
        w = self.wait(text, cls)[index]
        print('press', w, flush=True)
        self.click(w['x'] + w['w'] / 2, w['y'] + w['h'] / 2, right)

    def window(self, pid):
        found = []

        @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        def check(hwnd, _):
            owner = wintypes.DWORD()
            self.user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pid and self.user32.IsWindowVisible(hwnd):
                rect = wintypes.RECT()
                self.user32.GetWindowRect(hwnd, ctypes.byref(rect))
                found.append((hwnd, rect.right - rect.left, rect.bottom - rect.top))
            return True
        self.user32.EnumWindows(check, 0)
        return max(found, key=lambda item: item[1] * item[2])[0]

    def shot(self, name):
        from PIL import ImageGrab
        stream = io.BytesIO()
        ImageGrab.grab().convert('RGB').save(stream, 'JPEG', quality=88)
        data = base64.b64encode(stream.getvalue()).decode()
        print(f'##[group]Screen {name}')
        for start in range(0, len(data), 1000):
            print(data[start:start + 1000])
        print('##[endgroup]', flush=True)

    def dump(self, title):
        print(f'##[group]Widgets {title}')
        for w in self.server.list():
            if w['name']:
                print(w['x'], w['y'], w['w'], w['h'], w['cls'].replace('class ', ''), '|', w['name'].replace('\n', ' / ')[:120])
        print('##[endgroup]', flush=True)


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')
    server = Server()
    (WORK / 'data').mkdir(exist_ok=True)
    app = subprocess.Popen([str(WORK / 'VisualGram.exe'), '-workdir', str(WORK / 'data')])
    if not server.logged_in.wait(60):
        raise RuntimeError('The application did not start')
    time.sleep(6)
    screen = Screen(server)
    window = screen.window(app.pid)
    screen.user32.MoveWindow(window, 10, 10, 1180, 940, True)
    screen.user32.SetForegroundWindow(window)
    time.sleep(1)
    import scenario
    failed = 0
    for step in scenario.STEPS:
        print('STEP', step.__name__, flush=True)
        try:
            step(screen, server)
        except Exception:
            failed += 1
            traceback.print_exc()
            sys.stderr.flush()
            if app.poll() is not None:
                break
            screen.shot('failed-' + step.__name__)
            screen.dump('failed-' + step.__name__)
        if app.poll() is not None:
            break
    if app.poll() is not None:
        print('::error::The application closed with code', app.returncode, flush=True)
        failed += 1
    else:
        time.sleep(2)
        app.kill()
    for file in (WORK / 'data').rglob('visualgram.json'):
        print('STORED', file.read_text(encoding='utf-8'), flush=True)
    for file in (WORK / 'data').glob('log*.txt'):
        text = file.read_text(encoding='utf-8', errors='replace')
        print('##[group]Log')
        print(text[-6000:])
        print('##[endgroup]', flush=True)
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
