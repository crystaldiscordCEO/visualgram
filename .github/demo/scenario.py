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
    found = [w for w in screen.server.list() if cls in w['cls'] and w['w'] > 1]
    return sorted(found, key=lambda w: (w['y'], w['x']))


def row(screen, offset):
    w = by_class(screen, 'PeerListContent')[0]
    print('list', w, flush=True)
    screen.click(w['x'] + 120, w['y'] + offset)
    time.sleep(1.5)


def both(screen, name):
    screen.shot(name)
    screen.dump(name)


def start(screen, server):
    both(screen, 'start')


def menu(screen, server):
    screen.keys('ctrl', 'alt', 'k')
    time.sleep(1)
    screen.text('5000')
    screen.keys('tab')
    screen.text('12,5')
    screen.keys('tab')
    screen.text('crystal, visual')
    screen.keys('tab')
    screen.text('+888 1234 5678')
    screen.press('^Telegram Premium$')
    both(screen, 'menu')
    screen.press('^(Сохранить|Save)$')
    time.sleep(1)


def drawer(screen, server):
    main_menu(screen)
    both(screen, 'drawer')


def settings(screen, server):
    main_menu(screen)
    screen.press('^Settings$')
    time.sleep(1.5)
    screen.wheel(600, 600, 4)
    both(screen, 'settings')
    screen.press('^Telegram Premium')
    time.sleep(2.5)
    both(screen, 'premium')


def stars(screen, server):
    main_menu(screen)
    screen.press('^Settings$')
    time.sleep(1.5)
    screen.wheel(600, 600, 4)
    screen.press('^(My Stars|Your Stars|Telegram Stars)')
    time.sleep(2)
    both(screen, 'stars')


def ton(screen, server):
    main_menu(screen)
    screen.press('^Settings$')
    time.sleep(1.5)
    screen.wheel(600, 600, 4)
    screen.press('^TON')
    time.sleep(2)
    both(screen, 'ton')


def give(screen, name, who, index, only_me=False):
    close(screen)
    screen.keys('ctrl', 'alt', 'k')
    screen.press('^Подарить подарок$')
    time.sleep(2)
    frequent = by_class(screen, 'PeerListContent')[0]['h'] > 240
    row(screen, dict(me=34, friend=130 if frequent else 193, other=227 if frequent else 137)[who])
    time.sleep(2)
    screen.shot(name + '-list')
    buttons = by_class(screen, 'GiftButton')
    print('gifts', len(buttons), flush=True)
    w = buttons[index]
    screen.click(w['x'] + w['w'] / 2, w['y'] + w['h'] / 2)
    time.sleep(2)
    screen.text('С праздником!')
    if only_me:
        screen.press('^Показать только у меня')
    both(screen, name)
    screen.press('Подарить визуально')
    time.sleep(3)
    both(screen, name + '-sent')


def gift(screen, server):
    give(screen, 'gift', 'friend', 3)


def gift_me(screen, server):
    give(screen, 'gift-me', 'other', 5, True)


def gift_self(screen, server):
    give(screen, 'gift-self', 'me', 1)


def gift_premium(screen, server):
    give(screen, 'gift-premium', 'friend', 1)


def balance(screen, title, name, amount):
    close(screen)
    screen.keys('ctrl', 'alt', 'k')
    screen.press(title)
    time.sleep(1.5)
    screen.shot(name + '-list')
    row(screen, 90 if by_class(screen, 'PeerListContent')[0]['h'] > 150 else 34)
    screen.text(amount)
    screen.keys('tab')
    screen.text('На кофе')
    both(screen, name)
    screen.press('^(Send|Отправить)$', 'RoundButton')
    time.sleep(2)
    both(screen, name + '-sent')


def send_stars(screen, server):
    balance(screen, '^Отправить звёзды$', 'send-stars', '250')


def send_ton(screen, server):
    balance(screen, '^Отправить TON$', 'send-ton', '2,5')


def wallet(screen, server):
    main_menu(screen)
    screen.press('^Money')
    time.sleep(3)
    both(screen, 'wallet')
    screen.press('^Send$', 'RoundButton')
    time.sleep(1.5)
    both(screen, 'wallet-send')


def incoming(screen, server):
    close(screen)
    screen.click(200, 120)
    time.sleep(1.5)
    for text in (STARS, TON, PREMIUM, GIFT):
        name = text.split('vg-')[1].split(':')[0]
        server.receive(FRIEND, text)
        time.sleep(1.5)
        both(screen, 'incoming-' + name)
        screen.click(661, 855)
        time.sleep(1.5)
        both(screen, 'claimed-' + name)
    close(screen)


def friend(screen, server):
    close(screen)
    screen.click(200, 120)
    time.sleep(1)
    both(screen, 'friend')
    screen.press('(?i)gift', 'SettingsButton')
    time.sleep(2)
    both(screen, 'friend-gifts')
    for index in range(5):
        screen.shot(f'repeat-{index}')


def own(screen, server):
    main_menu(screen)
    screen.press('^My Profile')
    time.sleep(2.5)
    both(screen, 'own')
    screen.press('^Gifts$', 'SettingsButton')
    time.sleep(2)
    both(screen, 'own-gifts')


def final(screen, server):
    main_menu(screen)
    screen.press('^Settings$')
    time.sleep(1.5)
    screen.wheel(600, 600, 4)
    both(screen, 'final')


STEPS = [
    start, menu, drawer, settings, stars, ton, gift, gift_me, gift_self, gift_premium, send_stars, send_ton, incoming, friend, own, wallet, final]
