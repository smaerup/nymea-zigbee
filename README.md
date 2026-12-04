# nymea-zigbee
----------------------

nymea-zigbee provides a reusable ZigBee coordinator library that can be embedded
in nymea-based products or standalone gateway projects. It provides a clean Qt
API to handle network management, ZCL data types, and manufacturer specific
extensions.

## Highlights

* Modular backend architecture with native implementations for TI, NXP, deCONZ and Silicon Labs (EmberZNet EZSP) adapters.
* Full ZigBee Cluster Library implementation with HVAC, lighting, smart energy and security clusters.
* QML/Qt-friendly C++ API, including a pkg-config file for downstream projects.
* Optional QCA2 integration for TI adapters (enabled automatically when the dependency is available).

For a full featured ZigBee coordinator/gateway implementation based on this
library, please see https://github.com/nymea/nymea.

## Building from source

nymea-zigbee builds with qmake against either Qt 5.15 or newer Qt 6 releases.
Typical build dependencies on Debian/Ubuntu are: `qtbase5-dev` (or `qt6-base-dev`),
`qtserialport`, `libudev-dev`, and optionally `libqca2-dev` for TI adapter
support. A minimal build looks like this:

```bash
mkdir build
cd build
qmake ..
make -j$(nproc)
```

You can install the resulting library with `make install` or by using the
packaging rules under `debian/`.

## Supported ZigBee adapters

## TI z-Stack

All USB and serial port adapters based on the Texas Instruments CC1352/CC2652
chipset are supported, provided they are flashed with the z-Stack coordinator firmware.

Pre-built binaries of the firmware are provided by Koenkk:
https://github.com/Koenkk/Z-Stack-firmware/tree/master/coordinator

## NXP

The following NXP chip based adapters are supported, provided they are flashed with
the nymea coordinator firmware found in this repository.

* JN5168 (SoM)
* JN5169 (USB Stick)

## deCONZ

All deCONZ based adapters are supported, with the standard firmware preinstalled.
It is recommended to update to the latest firmware.

* ConBee
* RaspBee
* ConBee II
* RaspBee II


## Silicon Labs EmberZNet (EZSP)

Adapters based on Silicon Labs EFR32 chips running the EmberZNet Zigbee NCP firmware
(EZSP over the ASH UART protocol, EZSP protocol versions 8 to 18) are supported. The
backend type is `ZigbeeBackendTypeSilabs`.

| Adapter | Baud rate |
|---|---|
| ZBC-M2 (EFR32MG26), with the `zigbee_ncp_uart_hw.gbl` firmware | 460800 |
| Home Assistant SkyConnect / Connect ZBT-1 | 115200 |
| Sonoff Zigbee 3.0 USB Dongle Plus V2 (ZBDongle-E) | 115200 |

The ZBC-M2 ships with a Thread RCP firmware by default, the Zigbee NCP firmware has to be
flashed first (see below). The adapter detection uses the USB description and manufacturer
strings. Other EmberZNet NCPs work as well when the backend type is selected manually.

The outgoing network frame counter is stored next to the network database
(`zigbee-network-<uuid>-silabs.conf`). If the NCP loses its network, for example after a
firmware update erased its NVM, the network is formed again with the stored PAN ID,
channel and network key, continuing with the stored frame counter plus a safety margin,
so that the paired devices keep working.

### Firmware updates

GBL firmware images can be flashed with the Gecko standalone UART bootloader (XMODEM). The
update is configured with `zigbee-update-provider-silabs.conf` in the settings directory:

```ini
[UpdateProvider]
firmwareFile=/usr/share/nymea-zigbee/firmware/zigbee_ncp_uart_hw.gbl
# EmberZNet version of the image, compared with the version reported by the NCP
firmwareVersion=7.4.4.0
# Optional, the baud rate of the bootloader (default 115200)
bootloaderBaudrate=115200
# Optional, set to false to flash the image on the next start, for adapters waiting in the bootloader
initiallyFlashed=true
```

If the running firmware differs from `firmwareVersion`, the NCP is restarted into the
bootloader and the image is flashed before the network starts. Adapters which run a
different firmware (e.g. the Thread RCP firmware of the ZBC-M2) must be put into the
bootloader by other means before setting `initiallyFlashed=false`.

## Hidden base groups

Each sensor/remote cluster will be bound automatically to the sensors group in order to receive commands from the device. The lights group can be used to switch all lights within the network with one command.

- Sensors: `0xfff0`
- Light: `0xfff1`

## License

nymea-zigbee is licensed under the terms of the GNU Lesser General Public
License version 3 or (at your option) any later version. See the SPDX headers in
each source file and `LICENSE.LGPL3` for the complete text.

