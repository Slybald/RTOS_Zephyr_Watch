# RTOS Zephyr Watch

Depot minimal de livraison du projet de montre connectee pour l'UE
`Systemes embarques communicants`.

Le contenu conserve ici est limite au strict necessaire pour :

- recompiler le firmware ;
- lancer les tests host ;
- flasher la carte cible ;
- verifier les fonctionnalites implementees.

## Cible materielle

- carte : `nrf5340dk/nrf5340/cpuapp/ns`
- shield affichage/tactile : `adafruit_2_8_tft_touch_v2`
- shield capteurs : `x_nucleo_iks01a3`
- RTC externe : `RV-8263-C8`

## Cablage RTC attendu

- `SDA` -> Arduino `D14`
- `SCL` -> Arduino `D15`
- `VCC` -> `IOREF`
- `GND` -> `GND`
- `INT` -> `P0.12`

## Contenu du depot

- `src/` : firmware applicatif
- `tests/host/` : tests C hors Zephyr
- `boards/` : configuration cible
- `dts/` : bindings DeviceTree specifiques
- `app.overlay`, `prj.conf`, `Kconfig`, `sample.yaml` : configuration runtime

## Build firmware

Depuis un environnement Nordic nRF Connect SDK / Zephyr configure :

```sh
west build --build-dir build -p always -b nrf5340dk/nrf5340/cpuapp/ns . -- -DSHIELD="adafruit_2_8_tft_touch_v2;x_nucleo_iks01a3"
```

Flash :

```sh
west flash --build-dir build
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

## Fonctionnalites principales

- acquisition capteurs environnement, mouvement et magnetometre ;
- interface LVGL multi-ecrans avec navigation boutons et tactile ;
- rotation automatique de l'affichage ;
- mise a l'heure BLE securisee ;
- reglage manuel local de la date et de l'heure ;
- persistance du theme, des pas journaliers et de la derniere heure connue ;
- restauration depuis RTC externe avec tick materiel via `INT` quand disponible.
