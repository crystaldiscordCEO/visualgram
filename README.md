# VisualGram

Неофициальный клиент на основе [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) 7.5.4 (коммит `ee5819bf3913f9e61cb4135c07bb37f58798711e`). К Telegram отношения не имеет.

## Что умеет

- `Ctrl+Alt+K` открывает меню мода.
- Звёзды, TON, юзернеймы и телефон меняются только на твоём экране.
- Визуальный подарок уходит обычным сообщением. В VisualGram оно выглядит как подарок с меткой «мод», в других клиентах остаётся текстом.
- Настоящие звёзды и TON мод не тратит и не начисляет.

## Сборка

1. Получи `api_id` и `api_hash` на [my.telegram.org](https://my.telegram.org).
2. Добавь их в Settings, Secrets and variables, Actions под именами `TDESKTOP_API_ID` и `TDESKTOP_API_HASH`.
3. Запусти workflow `Windows`. Установщик появится в артефактах запуска.

Лицензия GPLv3 с исключением для OpenSSL, см. [LICENSE](LICENSE) и [LEGAL](LEGAL).
