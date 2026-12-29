# Плагины Colert

Отсюда приложение [Colert](https://github.com/ByDIZION/Colert) берёт раздел «Плагины».
Всё, что появляется здесь, видят все пользователи. Менять репозиторий может только его владелец.

| Название | Что делает | Код |
|---|---|---|
| Battery Live | Заряд беспроводных мышей, клавиатур, наушников и геймпадов на панели задач | [plugins/battery-live](plugins/battery-live) |
| Windows 11 Стили Панели Задач | Стеклянная, цветная или парящая островом панель задач | [plugins/taskbar-styler](plugins/taskbar-styler) |
| Windows 11 Стили Меню | Стили меню «Пуск» и окна поиска | [plugins/start-menu-styler](plugins/start-menu-styler) |
| Windows 11 Стили Центра Уведомлений | Стили уведомлений, календаря и быстрых настроек | [plugins/notification-center-styler](plugins/notification-center-styler) |
| Windows 11 Стили Проводника | Стили окон папок: вкладки, строка адреса, меню | [plugins/file-explorer-styler](plugins/file-explorer-styler) |

## Как устроен репозиторий

```
plugins/
  my-plugin/          папка называется так же, как id
    main.cpp          весь код и паспорт
    icon.png          значок: квадратный PNG до 1 МБ
    photos/           снимки 1.png, 2.png…: PNG или JPG до 8 МБ
shared/                общий код четырёх плагинов со стилями, после правки запустите tools/bundle.py
tools/                 скрипты для владельца
index.json             список для приложения, GitHub собирает его сам
```

## Добавить или обновить

1. Положите файлы, как показано выше. Вместо `icon.png` и `photos` можно указать ссылки прямо в паспорте.
2. При обновлении поднимите `version` и допишите в начало поля `changes`, что изменилось: это видно в Colert по кнопке
   «Изменения».
3. Сохраните в ветку `main`. У пользователей всё появится через 5–10 минут.

Если в паспорте ошибка, список останется прежним, а причина будет во вкладке Actions.
Как писать код: [docs/CREATE.md](https://github.com/ByDIZION/Colert/blob/main/docs/CREATE.md).

## Доступ

Репозиторий должен быть открытым (Public), иначе приложения не смогут скачать код. Читать его могут все, изменять только
владелец. Прежде чем принять чужое предложение, прочитайте код: у пользователей он запустится с их правами.

## Лицензии

Лицензия каждого файла указана в его паспорте.
Идея плагинов со стилями и названия элементов Windows взяты у модов m417z для Windhawk, код написан заново.
Battery Live основан на [Wireless Device Battery Monitor](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)
автора krisgfx9, GPL-3.0-or-later. Обновить его из версии для Windhawk:
`python tools/port_battery_live.py battery-live.wh.cpp 1.0.4 "Что нового"`
