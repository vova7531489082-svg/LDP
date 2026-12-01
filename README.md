# Level Devil — PS Vita Loader (v0.1 Diagnostic Prototype)

Загрузчик (`so_loader` + `vitaGL`) для запуска Android-версии **Level Devil** (`armeabi-v7a`) на прошитой PS Vita.
Репозиторий не содержит файлов самой игры — ресурсы и `.so` извлекаются из собственного APK.

## 1. Сборка `.vpk` через GitHub Actions (можно прямо с телефона)
1. Создай новый пустой репозиторий на GitHub (например, `leveldevil-vita`).
2. Загрузи в него все файлы из этого архива (сохраняя папки `.github/workflows/` и `src/`).
3. Перейди во вкладку **Actions** → дождись завершения **Build Level Devil Vita VPK** (~3–5 минут).
4. Открой завершённый запуск и скачай артефакт **`leveldevil-vpk`** (внутри лежит `leveldevil.vpk`).

## 2. Подготовка файлов на PS Vita (`ux0:data/leveldevil/`)
Убедись, что установлены плагины **`kubridge.skprx`**, **`fd_fix.skprx`** и **`ur0:data/libshacccg.suprx`**.
Собери папку **`ux0:data/leveldevil/`** из своего APK:
- `ux0:data/leveldevil/liblime.so` (из `lib/armeabi-v7a/liblime.so`)
- `ux0:data/leveldevil/libApplicationMain.so` (из `lib/armeabi-v7a/libApplicationMain.so`)
- `ux0:data/leveldevil/assets/` (вся папка `assets` целиком из корня APK)

## 3. Первый запуск и отладка
Установи `leveldevil.vpk` через VitaShell и запусти игру.
После запуска (даже если вылетит ошибка) забери файл **`ux0:data/leveldevil/debug.log`** — по нему мы увидим, какие именно символы, JNI-методы или шейдеры нужно дописать в v0.2.
