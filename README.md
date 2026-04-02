# Connected Watch

Application Zephyr pour une montre connectee de demonstration basee sur `nrf5340dk/nrf5340/cpuapp/ns`, avec ecran LVGL, BLE, RTC externe, capteurs environnementaux et persistance NVS.

## Materiel cible

- `nrf5340dk/nrf5340/cpuapp/ns`
- Shield `adafruit_2_8_tft_touch_v2`
- Shield `x_nucleo_iks01a3`
- RTC externe `RV-8263-C8` via `app.overlay`

## Contenu du depot

- `src/` : firmware principal
- `tests/host/` : tests unitaires et d'integration hors Zephyr
- `boards/` : configuration carte cible
- `dts/` : bindings DeviceTree specifiques

## Build firmware

Depuis un workspace NCS/Zephyr configure :

```sh
west build --build-dir build -p always -b nrf5340dk/nrf5340/cpuapp/ns . -- -DSHIELD="adafruit_2_8_tft_touch_v2;x_nucleo_iks01a3"
```

Si le repertoire `build/` est deja configure :

```sh
ninja -C build
```

## Tests host

```sh
cmake -S tests/host -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

## Notes utiles

- Le temps interne est gere en UTC avec offset local persistant.
- La synchro BLE de l'heure utilise un payload fixe de `6` octets.
- Les pas journaliers sont persistants et remis a zero lors du changement de jour local.
