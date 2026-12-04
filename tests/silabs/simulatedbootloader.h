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


#ifndef SIMULATEDBOOTLOADER_H
#define SIMULATEDBOOTLOADER_H

#include <QTimer>
#include <QObject>

class SimulatedNcp;

// Emulates the Gecko standalone UART bootloader (menu + XMODEM-CRC upload) on the
// serial line of a SimulatedNcp.
class SimulatedBootloader : public QObject
{
    Q_OBJECT
public:
    explicit SimulatedBootloader(SimulatedNcp *ncp, QObject *parent = nullptr);

    // Take over the serial line of the NCP
    void activate();
    bool active() const;

    // Behaviour
    int nakBlocks = 0;          // NAK this many blocks once before accepting them
    bool corruptUpload = false; // Report an aborted upload

    // Inspection
    QByteArray receivedImage;
    int blocksReceived = 0;
    int naksSent = 0;
    int uploads = 0;
    bool applicationStarted = false;

signals:
    void runApplication();

private:
    enum State { StateMenu, StateWaitingForTransfer, StateTransfer };

    SimulatedNcp *m_ncp = nullptr;
    QTimer m_crcTimer;
    State m_state = StateMenu;
    QByteArray m_buffer;
    quint8 m_expectedBlock = 1;
    int m_naksLeft = 0;
    bool m_active = false;

    void processData(const QByteArray &data);
    void sendMenu();
    void send(const QByteArray &data);
};

#endif // SIMULATEDBOOTLOADER_H
