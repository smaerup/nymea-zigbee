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


#ifndef GECKOBOOTLOADER_H
#define GECKOBOOTLOADER_H

#include <QTimer>
#include <QObject>
#include <QSerialPort>

// Uploads a GBL firmware image with the Silicon Labs Gecko standalone UART bootloader (UG489).
// The bootloader shows a menu after receiving a carriage return, "1" starts an XMODEM-CRC
// upload of the GBL file, "2" runs the application.
class GeckoBootloader : public QObject
{
    Q_OBJECT
public:
    enum State {
        StateIdle,
        StateWaitingForMenu,
        StateWaitingForTransfer,
        StateTransferring,
        StateWaitingForEotAck,
        StateWaitingForUploadResult,
        StateRunningApplication
    };
    Q_ENUM(State)

    explicit GeckoBootloader(QObject *parent = nullptr);
    ~GeckoBootloader() override;

    State state() const;
    bool isRunning() const;

    // Start flashing. The serial port must be free, the device must already be in the bootloader.
    bool flash(const QString &serialPort, qint32 baudrate, const QByteArray &firmware);
    void abort();

    // GBL files start with the header tag 0x03A617EB
    static bool isGblFile(const QByteArray &data);
    // XMODEM CRC-16 (CCITT, initial value 0)
    static quint16 xmodemCrc(const QByteArray &data);
    static QByteArray buildXmodemPacket(quint8 blockNumber, const QByteArray &data);

    static const int xmodemBlockSize = 128;

signals:
    void progressChanged(int percent);
    void finished(bool success, const QString &errorString);

private slots:
    void onReadyRead();
    void onTimeout();

private:
    QSerialPort *m_serialPort = nullptr;
    QTimer m_timer;
    State m_state = StateIdle;
    QByteArray m_firmware;
    QByteArray m_textBuffer;
    int m_blockIndex = 0;
    int m_blockCount = 0;
    int m_retries = 0;
    int m_lastProgress = -1;

    void setState(State state);
    void sendMenuWakeup();
    void sendCurrentBlock();
    void checkUploadResult();
    void finish(bool success, const QString &errorString = QString());
};

#endif // GECKOBOOTLOADER_H
