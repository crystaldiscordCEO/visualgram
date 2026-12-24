import time

FRIEND = 5000000002
GIFT = '🎁 Визуальный подарок из мода VisualGram\nvg-gift:5170000000000000007\nЭто тебе'
STARS = '🌟 Визуальные звёзды из мода VisualGram: 700\nvg-stars:700'
TON = '💎 Визуальные TON из мода VisualGram: 3.25\nvg-ton:3250000000\nНа новый год'
PREMIUM = '🎁 Визуальный Telegram Premium из мода VisualGram, месяцев: 6\nvg-premium:6'


def close(screen):
    for _ in range(4):
        screen.keys('esc')


def main_menu(screen):
    close(screen)
    screen.click(10 + 38, 10 + 24 + 28)
    time.sleep(0.7)


def by_class(screen, cls):
    return [w for w in screen.server.list() if cls in w['cls'] and w['w'] > 1]


def first_row(screen):
    w = by_class(screen, 'PeerListContent')[0]
    print('list', w, flush=True)
    screen.click(w['x'] + 120, w['y'] + 34)


def start(screen, server):
    screen.shot('start')
    screen.dump('start')


def menu(screen, server):
    screen.keys('ctrl', 'alt', 'k')
    time.sleep(1)
    screen.dump('menu')
    screen.text('5000')
    screen.keys('tab')
    screen.text('12,5')
    screen.keys('tab')
    screen.text('crystal, visual')
    screen.keys('tab')
    screen.text('+888 1234 5678')
    screen.press('^Telegram Premium$')
    screen.shot('menu')
    screen.press('^(Сохранить|Save)$')
    time.sleep(1)


def drawer(screen, server):
    main_menu(screen)
    screen.shot('drawer')
    screen.dump('drawer')


def settings(screen, server):
    main_menu(screen)
    screen.press('^Settings$')
    time.sleep(1.5)
    screen.shot('settings')
    screen.dump('settings')
    screen.press('^Telegram Premium')
    time.sleep(2)
    screen.shot('premium')


def wallet(screen, server):
    main_menu(screen)
    screen.press('^Money')
    time.sleep(4)
    screen.shot('wallet')
    screen.dump('wallet')
    screen.keys('esc')


def gift(screen, server):
    close(screen)
    screen.keys('ctrl', 'alt', 'k')
    screen.press('^Подарить подарок$')
    time.sleep(2)
    screen.shot('recipients')
    screen.dump('recipients')
    first_row(screen)
    time.sleep(3)
    screen.shot('gifts')
    screen.dump('gifts')
    buttons = by_class(screen, 'GiftButton')
    print('gifts', buttons, flush=True)
    w = buttons[4]
    screen.click(w['x'] + w['w'] / 2, w['y'] + w['h'] / 2)
    time.sleep(2)
    screen.text('С праздником!')
    screen.shot('gift-send')
    screen.dump('gift-send')
    screen.press('Подарить визуально')
    time.sleep(3)
    screen.shot('gift-sent')
    screen.dump('gift-sent')


def balance(screen, server):
    close(screen)
    screen.keys('ctrl', 'alt', 'k')
    screen.press('^Отправить TON$')
    time.sleep(2)
    first_row(screen)
    time.sleep(1.5)
    screen.text('2,5')
    screen.keys('tab')
    screen.text('На кофе')
    screen.shot('balance')
    screen.dump('balance')
    screen.press('^(Send|Отправить)$')
    time.sleep(2)
    screen.shot('balance-sent')


def incoming(screen, server):
    for text in (GIFT, STARS, TON, PREMIUM):
        server.receive(FRIEND, text)
        time.sleep(1)
        screen.shot('incoming-' + text.split('vg-')[1].split(':')[0])


def profile(screen, server):
    screen.click(700, 10 + 24 + 28)
    time.sleep(2)
    screen.shot('profile')
    screen.dump('profile')


STEPS = [start, menu, drawer, settings, wallet, gift, balance, incoming, profile]
