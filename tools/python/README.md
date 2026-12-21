# Registrator Python tools

Небольшой Python-проект для инструментов и вспомогательных приложений регистратора.

## Требования

- Python 3.11 или новее

## Запуск

Из этой папки выполните:

```sh
./run.sh
```

Скрипт создаст `.venv`, если окружения ещё нет, установит зависимости из
`requirements.txt` и запустит приложение.

## Разработка и тесты

```sh
.venv/bin/python -m pip install -r requirements-dev.txt
.venv/bin/python -m pytest
```

Исходный код находится в `src/registrator_tools`, тесты — в `tests`.
