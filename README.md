# SEIRO FLAG

![SEIRO FLAG](media/seiro-flag.png)

**SEIRO FLAG** — индикатор гоночных флагов для симрейсинга: матрица RGB 8×8 под затемнённым стеклом.
Показывает флаги, передачу и отсечку, питлимитер и пит-лейн, подсказки споттера. Работает с
[SimHub](https://www.simhubdash.com): устройство определяется автоматически, драйверы не нужны.

* 📘 [Инструкция пользователя](docs/Инструкция_покупателя.md)
* 🎮 [Профиль SimHub](simhub/SEIRO%20FLAG%20-%20Race.ledsprofile) (SimHub → Devices → SEIRO FLAG → Import profile)
* 🧪 [Сценарий тестирования](docs/Сценарий_тестирования.md) · 🏭 [Производство](docs/Производство.md)
* 🕹 [Какие игры что передают](docs/Телеметрия_по_играм.md) · ⚖ [Лицензии и коммерция](docs/Лицензии_и_коммерция.md)

## English summary

SEIRO FLAG is an open-source sim-racing flag display: an ATmega32U4 (Pro Micro) driving a WS2812B 8×8 matrix
behind smoked glass. The firmware is an independent, non-blocking implementation of SimHub's "Standard Serial"
device protocol (auto-detected by SimHub), with a per-frame current limiter for USB power, link-loss handling,
EEPROM-stored orientation and a branded power-on animation. Firmware and tools: MIT. Hardware
(wiring, BOM): CERN-OHL-P-2.0 — see [hardware/](hardware/README.md).

## Прошивка 1.0.0

| | |
|---|---|
| Плата | ATmega32U4 16 МГц 5 В (Pro Micro), загрузчик Caterina |
| Матрица | WS2812B 8×8 на D6, питание 5 В от USB |
| Протокол | SimHub Standard Serial `SIMHUB_1.4`, независимая неблокирующая реализация, автоопределение (USB-имя `SHd,SEIRO FLAG`, тип «матрица») |
| Заставка | «S-Trace», около 3,4 с: буква S прописывается световым пером, вспышка, блик, уход красным «хвостом» |
| Ток | Динамический ограничитель для **каждого** кадра, включая заставку: оценка по модели «статика + ток каналов», бюджет 450 мА, калибровка по реальным замерам (`seiro_tool.py calibrate`) |
| Связь | Плавное гашение при закрытии порта (спад DTR), USB-suspend или таймауте 8 с; автоматическое восстановление по первому кадру |
| Ориентация | Поворот, зеркало и раскладка (построчно / змейка) хранятся в EEPROM, заводские значения в `config.h` |
| Служебное | RX/TX-светодиоды платы отключены; уникальный USB-серийник из заводского ID чипа; защита от случайной перепрошивки (по 1200 бод) через 15 с после старта |
| Память | flash 18 200 / 28 672 Б (63 %), ОЗУ 1 216 / 2 560 Б (47 %) |

## Структура

```
firmware/SEIRO_FLAG/      прошивка (Arduino)
hardware/                 схема подключения, перечень компонентов (CERN-OHL-P-2.0)
build_env/                закреплённая платформа сборки: USB-идентификаторы, variant без RX/TX LED
tools/                    build.ps1, flash_seiro_flag.ps1 (серийная прошивка), seiro_tool.py (тест, калибровка),
                          setup_build_env.ps1, Set-DeviceManagerName.ps1
simhub/                   профиль SimHub и его генератор
design/                   модель и превью заставки, картинка устройства
media/seiro-flag.png      картинка устройства для SimHub (ссылка зашита в прошивку: путь не менять)
docs/                     документация
```

## Сборка и прошивка

```powershell
powershell -ExecutionPolicy Bypass -File tools\setup_build_env.ps1   # один раз
powershell -ExecutionPolicy Bypass -File tools\build.ps1
powershell -ExecutionPolicy Bypass -File tools\flash_seiro_flag.ps1  # SimHub должен быть закрыт
```

## Лицензия

Прошивка, инструменты и документация — [MIT](LICENSE), © 2026 SEIRO. Аппаратная часть (схема, перечень
компонентов) — [CERN-OHL-P-2.0](hardware/LICENSE), см. [hardware/](hardware/README.md). Сторонние компоненты —
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). SimHub — продукт другого правообладателя. SEIRO FLAG —
независимое совместимое устройство, оно не связано с SimHub и не одобрено им.
