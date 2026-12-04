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


#include "simulatedbootloader.h"
#include "simulatedncp.h"
#include "geckobootloader.h"

SimulatedBootloader::SimulatedBootloader(SimulatedNcp *ncp, QObject *parent) :
    QObject(parent),
    m_ncp(ncp)
{
    m_crcTimer.setInterval(50);
    connect(&m_crcTimer, &QTimer::timeout, this, [this](){
        send("C");
    });
}

void SimulatedBootloader::activate()
{
    m_active = true;
    m_state = StateMenu;
    m_buffer.clear();
    applicationStarted = false;
    m_ncp->rawReceiver = [this](const QByteArray &data){ processData(data); };
}

bool SimulatedBootloader::active() const
{
    return m_active;
}

void SimulatedBootloader::processData(const QByteArray &data)
{
    for (int i = 0; i < data.length(); i++) {
        char byte = data.at(i);
        switch (m_state) {
        case StateMenu:
            if (byte == '\r' || byte == '\n') {
                sendMenu();
            } else if (byte == '1') {
                send("1\r\nbegin upload\r\n");
                m_state = StateWaitingForTransfer;
                m_expectedBlock = 1;
                m_naksLeft = nakBlocks;
                receivedImage.clear();
                m_buffer.clear();
                m_crcTimer.start();
            } else if (byte == '2') {
                send("2\r\n");
                applicationStarted = true;
                m_active = false;
                m_ncp->rawReceiver = nullptr;
                emit runApplication();
                return;
            }
            break;
        case StateWaitingForTransfer:
            if (byte != 0x01)
                break;
            m_crcTimer.stop();
            m_state = StateTransfer;
            Q_FALLTHROUGH();
        case StateTransfer:
            if (m_buffer.isEmpty() && byte == 0x04) {
                // EOT
                send(QByteArray(1, 0x06));
                uploads++;
                if (corruptUpload) {
                    send("\r\nSerial upload aborted\r\nGBL parse error 0x43\r\n");
                } else {
                    send("\r\nSerial upload complete\r\n");
                }
                m_state = StateMenu;
                sendMenu();
                break;
            }
            m_buffer.append(byte);
            if (m_buffer.length() == 3 + GeckoBootloader::xmodemBlockSize + 2) {
                quint8 block = static_cast<quint8>(m_buffer.at(1));
                quint8 inverse = static_cast<quint8>(m_buffer.at(2));
                QByteArray payload = m_buffer.mid(3, GeckoBootloader::xmodemBlockSize);
                quint16 crc = static_cast<quint16>((static_cast<quint8>(m_buffer.at(3 + GeckoBootloader::xmodemBlockSize)) << 8)
                                                   | static_cast<quint8>(m_buffer.at(4 + GeckoBootloader::xmodemBlockSize)));
                m_buffer.clear();
                bool valid = static_cast<quint8>(block ^ inverse) == 0xFF && crc == GeckoBootloader::xmodemCrc(payload);
                if (!valid || m_naksLeft > 0) {
                    if (valid)
                        m_naksLeft--;
                    naksSent++;
                    send(QByteArray(1, 0x15));
                    break;
                }
                if (block == m_expectedBlock) {
                    receivedImage.append(payload);
                    blocksReceived++;
                    m_expectedBlock++;
                }
                send(QByteArray(1, 0x06));
            }
            break;
        }
    }
}

void SimulatedBootloader::sendMenu()
{
    send("\r\nGecko Bootloader v2.04.02\r\n1. upload gbl\r\n2. run\r\n3. ebl info\r\nBL > ");
}

void SimulatedBootloader::send(const QByteArray &data)
{
    m_ncp->sendRawBytes(data);
}
