import time

FRIEND = 5000000002


def start(screen, server):
    screen.shot('start')
    screen.dump('start')


def menu(screen, server):
    screen.keys('ctrl', 'alt', 'k')
    time.sleep(1)
    screen.shot('menu')
    screen.dump('menu')
    screen.text('5000')
    screen.keys('tab')
    screen.text('12,5')
    screen.keys('tab')
    screen.text('crystal, visual')
    screen.keys('tab')
    screen.text('+888 1234 5678')
    screen.press('^Telegram Premium$')
    screen.shot('menu-filled')
    screen.press('^(Сохранить|Save)$')
    time.sleep(1)
    screen.shot('saved')


def gift(screen, server):
    screen.keys('ctrl', 'alt', 'k')
    screen.press('^Подарить подарок$')
    time.sleep(2)
    screen.shot('recipients')
    screen.dump('recipients')


STEPS = [start, menu, gift]
