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


#include "firmwareupdatehandlersilabs.h"
#include "interface/geckobootloader.h"
#include "loggingcategory.h"

#include <QFile>
#include <QSettings>

FirmwareUpdateHandlerSilabs::FirmwareUpdateHandlerSilabs(const QFileInfo &configurationFileInfo, QObject *parent) :
    QObject(parent),
    m_configurationFileInfo(configurationFileInfo)
{
    qCDebug(dcZigbeeController()) << "Initialize Silabs firmware update provider from" << configurationFileInfo.absoluteFilePath();

    QSettings configuration(configurationFileInfo.absoluteFilePath(), QSettings::IniFormat);
    configuration.beginGroup("UpdateProvider");
    m_firmwareFile = configuration.value("firmwareFile").toString();
    m_firmwareVersion = configuration.value("firmwareVersion").toString().trimmed();
    m_bootloaderBaudrate = configuration.value("bootloaderBaudrate", 115200).toInt();
    m_initiallyFlashed = configuration.value("initiallyFlashed", true).toBool();
    configuration.endGroup();

    if (m_firmwareFile.isEmpty() || m_firmwareVersion.isEmpty()) {
        qCWarning(dcZigbeeController()) << "Update provider configuration available but firmwareFile or firmwareVersion is missing in" << configurationFileInfo.absoluteFilePath();
        return;
    }

    if (m_bootloaderBaudrate <= 0) {
        qCWarning(dcZigbeeController()) << "Update provider configuration has an invalid bootloader baud rate" << m_bootloaderBaudrate;
        return;
    }

    QByteArray firmware = readFirmware();
    if (!GeckoBootloader::isGblFile(firmware)) {
        qCWarning(dcZigbeeController()) << "Update provider configuration available but the firmware file is missing or not a GBL file" << m_firmwareFile;
        return;
    }

    qCDebug(dcZigbeeController()) << "Firmware update provider available with version:" << m_firmwareVersion << "Initially flashed:" << m_initiallyFlashed;
    m_valid = true;
}

bool FirmwareUpdateHandlerSilabs::isValid() const
{
    return m_valid;
}

QString FirmwareUpdateHandlerSilabs::firmwareFile() const
{
    return m_firmwareFile;
}

QString FirmwareUpdateHandlerSilabs::availableFirmwareVersion() const
{
    return m_firmwareVersion;
}

qint32 FirmwareUpdateHandlerSilabs::bootloaderBaudrate() const
{
    return m_bootloaderBaudrate;
}

bool FirmwareUpdateHandlerSilabs::initiallyFlashed() const
{
    return m_initiallyFlashed;
}

void FirmwareUpdateHandlerSilabs::setInitiallyFlashed(bool initiallyFlashed)
{
    m_initiallyFlashed = initiallyFlashed;
    QSettings configuration(m_configurationFileInfo.absoluteFilePath(), QSettings::IniFormat);
    configuration.beginGroup("UpdateProvider");
    configuration.setValue("initiallyFlashed", initiallyFlashed);
    configuration.endGroup();
}

bool FirmwareUpdateHandlerSilabs::updateAvailable(const QString &currentVersion) const
{
    if (!m_valid)
        return false;

    QString runningVersion = currentVersion.trimmed().section(' ', 0, 0);
    return runningVersion != m_firmwareVersion;
}

QByteArray FirmwareUpdateHandlerSilabs::readFirmware() const
{
    QFile file(m_firmwareFile);
    if (!file.open(QFile::ReadOnly))
        return QByteArray();

    return file.readAll();
}
