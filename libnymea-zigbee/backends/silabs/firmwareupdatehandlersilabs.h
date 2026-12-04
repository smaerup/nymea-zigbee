// SPDX-License-Identifier: LGPL-3.0-or-later

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
*
* nymea-zigbee
* Zigbee integration module for nymea
*
* Copyright (C) 2026, nymea-zigbee contributors
*
* This file is part of nymea-zigbee.
*
* nymea-zigbee is free software: you can redistribute it and/or
* modify it under the terms of the GNU Lesser General Public License
* as published by the Free Software Foundation, either version 3
* of the License, or (at your option) any later version.
*
* nymea-zigbee is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
* GNU Lesser General Public License for more details.
*
* You should have received a copy of the GNU Lesser General Public License
* along with nymea-zigbee. If not, see <https://www.gnu.org/licenses/>.
*
* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */


#ifndef FIRMWAREUPDATEHANDLERSILABS_H
#define FIRMWAREUPDATEHANDLERSILABS_H

#include <QObject>
#include <QFileInfo>

/* Firmware update provider for Silicon Labs EmberZNet NCPs.

   The provider is configured with zigbee-update-provider-silabs.conf in the settings directory:

   [UpdateProvider]
   # GBL image to flash, e.g. the stock zigbee_ncp_uart_hw.gbl of the adapter
   firmwareFile=/usr/share/nymea-zigbee/firmware/zigbee_ncp_uart_hw.gbl
   # EmberZNet version of the image (major.minor.patch.special), compared with the running NCP
   firmwareVersion=7.4.4.0
   # Baud rate of the Gecko bootloader, optional (default 115200)
   bootloaderBaudrate=115200
   # Set to false to flash the image on the next start, for adapters which are waiting in the
   # bootloader or do not run an EmberZNet NCP firmware yet. Optional (default true).
   initiallyFlashed=true
*/

class FirmwareUpdateHandlerSilabs : public QObject
{
    Q_OBJECT
public:
    explicit FirmwareUpdateHandlerSilabs(const QFileInfo &configurationFileInfo, QObject *parent = nullptr);

    bool isValid() const;
    QString firmwareFile() const;
    QString availableFirmwareVersion() const;
    qint32 bootloaderBaudrate() const;

    bool initiallyFlashed() const;
    void setInitiallyFlashed(bool initiallyFlashed);

    // True if the running firmware (as reported by the controller, e.g. "7.4.4.0 build 123")
    // differs from the available firmware version
    bool updateAvailable(const QString &currentVersion) const;

    QByteArray readFirmware() const;

private:
    QFileInfo m_configurationFileInfo;
    QString m_firmwareFile;
    QString m_firmwareVersion;
    qint32 m_bootloaderBaudrate = 115200;
    bool m_initiallyFlashed = true;
    bool m_valid = false;
};

#endif // FIRMWAREUPDATEHANDLERSILABS_H
