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

#ifndef SIMULATEDNCP_H
#define SIMULATEDNCP_H

#include <QObject>
#include <QHash>
#include <QSocketNotifier>
#include <functional>

#include "silabs.h"
#include "ashframe.h"
#include "ezspframe.h"

// A minimal software model of a Silicon Labs EmberZNet NCP speaking ASH + EZSP.
// It is used to exercise the host side implementation without real hardware.
//
// The NCP can be connected either directly to an AshProtocol (writeRequested <-> processReceivedData)
// or to the master side of a pseudo terminal, so the complete serial path can be tested.

class SimulatedNcp : public QObject
{
    Q_OBJECT
public:
    typedef std::function<QByteArray(const QByteArray &parameters)> CommandHandler;

    explicit SimulatedNcp(QObject *parent = nullptr);
    ~SimulatedNcp() override;

    // Open a pseudo terminal. Returns the slave device path the host should open, or an empty string.
    QString openPty();

    // NCP behaviour configuration
    quint8 ezspVersion = 13;
    quint8 stackType = Silabs::EzspStackTypeMesh;
    quint16 stackVersion = 0x7440;
    // When set, all received bytes are passed here instead of the ASH layer (e.g. a bootloader)
    std::function<void(const QByteArray &data)> rawReceiver;
    quint8 resetCode = Silabs::NcpResetCodeSoftware;
    bool respondToReset = true;
    // Number of upcoming host DATA frames the NCP will silently drop (no ACK)
    int dropHostFrames = 0;
    // Number of upcoming host DATA frames the NCP will answer with a NAK
    int nakHostFrames = 0;

    void setCommandHandler(Silabs::EzspFrameId frameId, CommandHandler handler);

    // Statistics / inspection
    bool versionAccepted() const;
    QList<EzspFrame> receivedCommands() const;
    int receivedRetransmissions() const;
    int receivedAcks() const;
    int receivedNaks() const;
    quint8 lastAckNumberFromHost() const;

    // Unsolicited actions
    void sendCallback(Silabs::EzspFrameId frameId, const QByteArray &parameters);
    void sendRawDataFrame(quint8 frameNumber, bool retransmitted, const QByteArray &ezspFrame);
    void sendRstAck(quint8 code);
    void sendError(quint8 code);
    void sendRawBytes(const QByteArray &data);

    quint8 nextFrameNumber() const;

public slots:
    void processReceivedData(const QByteArray &data);

signals:
    void writeRequested(const QByteArray &data);
    void commandReceived(const EzspFrame &frame);

private:
    int m_ptyMaster = -1;
    QSocketNotifier *m_notifier = nullptr;

    QByteArray m_buffer;
    quint8 m_nextFrameNumber = 0;
    quint8 m_expectedFrameNumber = 0;
    quint8 m_acceptedVersion = 0;
    bool m_versionAccepted = false;
    quint8 m_lastAckNumberFromHost = 0;

    QList<EzspFrame> m_receivedCommands;
    int m_receivedRetransmissions = 0;
    int m_receivedAcks = 0;
    int m_receivedNaks = 0;

    QHash<quint16, CommandHandler> m_handlers;

    void write(const QByteArray &data);
    void handleFrame(const AshFrame &frame);
    void handleEzspFrame(const QByteArray &data);
    void sendEzsp(const QByteArray &ezspFrame);
};

#endif // SIMULATEDNCP_H
