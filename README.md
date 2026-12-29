# RTOS Zephyr Watch

Prototype de montre connectée sur nRF5340 DK, écrit en C avec Zephyr, LVGL et Bluetooth Low Energy.
C'est un projet universitaire (UE « Systèmes embarqués communicants »), monté sur carte de développement et shields. Ce n'est pas un produit porté au poignet.

## Fonctions

- Lecture de la température, de l'humidité, de la pression, de l'accéléromètre, du gyroscope et du magnétomètre.
- Interface LVGL à cinq écrans (capteurs, horloge, boussole, podomètre, diagnostic), pilotée par quatre boutons et par le tactile.
- Rotation automatique entre les deux orientations paysage.
- Podomètre avec remise à zéro chaque jour.
- Publication des mesures par BLE (service GATT binaire et service texte lisible depuis une application générique).
- Mise à l'heure par BLE ou à la main, RTC externe avec interruption chaque seconde.
- Sauvegarde du thème, du nombre de pas et de la dernière heure connue en mémoire non volatile.
- Mise en veille de l'écran en cas d'inactivité.

## Matériel

| Élément | Référence |
|---|---|
| Carte | `nrf5340dk/nrf5340/cpuapp/ns` |
| Écran et tactile | shield `adafruit_2_8_tft_touch_v2` (ILI9341, TSC2007) |
| Capteurs | shield `x_nucleo_iks01a3` (HTS221, LPS22HH, LSM6DSO, LIS2MDL) |
| Horloge | RTC `RV-8263-C8` |

Câblage de la RTC :

| RTC | Carte |
|---|---|
| `SDA` | Arduino `D14` |
| `SCL` | Arduino `D15` |
| `VCC` | `IOREF` |
| `GND` | `GND` |
| `INT` | `P0.12` |

## Architecture

Le firmware est découpé en threads qui communiquent par une file d'événements. Le contrôleur décide de l'état de la montre.

```mermaid
flowchart LR
    IRQ[Boutons et timers] --> IN[input_mgr, prio 3]
    IN --> BUS[(file d'événements)]
    TOUCH[Tactile] --> BUS
    BLE[Écriture BLE de l'heure] --> BUS
    SENS[sensors, prio 7] --> BUS
    BUS --> CTRL[controller, prio 5]
    CTRL -->|sémaphore| SENS
    CTRL -->|drapeaux atomiques| DISP[display, prio 9, LVGL]
    CTRL --> NVS[(NVS)]
    CTRL --> NOTIF[Notifications BLE]
```

Une partie des décisions (états, alimentation, sauvegarde, validation des trames) est isolée dans des fichiers `*_policy.c` sans dépendance à Zephyr, ce qui permet de les tester sur PC.

```
src/          firmware
tests/host/   tests C exécutés sur PC
boards/       configuration de la carte
dts/          bindings DeviceTree (tactile TSC2007, routeur tactile)
```

## Compilation

Depuis un environnement nRF Connect SDK configuré :

```sh
west build --build-dir build -p always -b nrf5340dk/nrf5340/cpuapp/ns . -- -DSHIELD="adafruit_2_8_tft_touch_v2;x_nucleo_iks01a3"
west flash --build-dir build
```

## Tests

Les tests s'exécutent sur PC, sans SDK ni carte :

```sh
cmake -S tests/host -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

Ils couvrent le temps, la trame BLE de mise à l'heure, le podomètre, le stockage, le routage tactile et la logique du contrôleur. La CI les lance à chaque push. Les pilotes, l'interface, la pile BLE et les threads ne sont pas testés automatiquement, et la CI ne compile pas le firmware.

## Sécurité BLE

Le lien qui sert à l'écriture de l'heure est chiffré, mais pas authentifié.

- L'écriture de l'heure exige un lien chiffré (`BT_GATT_PERM_WRITE_ENCRYPT`, niveau de sécurité 2).
- L'appairage se fait en mode « Just Works » : aucun code n'est affiché ni vérifié. N'importe quel appareil à portée peut s'appairer et changer l'heure, et une attaque de l'homme du milieu pendant l'appairage n'est pas détectée.
- `CONFIG_BT_SMP_ALLOW_UNAUTH_OVERWRITE=y` autorise un nouvel appairage non authentifié à remplacer une clé existante.
- Les mesures des capteurs sont lisibles sans appairage.

## Limites connues

- Après 30 s d'inactivité, les capteurs ne sont lus que toutes les 2 s : presque tous les pas sont perdus jusqu'à la prochaine activité.
- Le cap envoyé par BLE est faux au-delà de 327,67° (dépassement d'un entier 16 bits signé).
- Les pas ne sont pas comptés pendant la veille (après 120 s sans pas détecté, bouton ni toucher, et sans connexion BLE) : la lecture des capteurs est arrêtée jusqu'au réveil.
- Le podomètre est un seuil sur la norme de l'accélération. Il est testé sur un signal synthétique, pas validé sur des marches réelles.
- La boussole n'a ni calibration ni compensation d'inclinaison.
- Le watchdog n'est pas activé.
- La consommation n'a pas été mesurée.

## Licence

Apache 2.0, voir [LICENSE](LICENSE).
