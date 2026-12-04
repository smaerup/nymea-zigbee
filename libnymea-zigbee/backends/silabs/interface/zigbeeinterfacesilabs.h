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

#ifndef ZIGBEEINTERFACESILABS_H
#define ZIGBEEINTERFACESILABS_H

#include <QObject>
#include <QTimer>
#include <QQueue>
#include <QPointer>
#include <QSerialPort>

#include "silabs.h"
#include "ashprotocol.h"
#include "ezspframe.h"
#include "zigbeeinterfacesilabsreply.h"

// Serial interface to a Silicon Labs EmberZNet NCP (e.g. EFR32MG26 based ZBC-M2).
//
// Layers: QSerialPort <-> ASH (AshProtocol) <-> EZSP (this class).
//
// After enable() the interface resets the NCP through ASH and negotiates the EZSP protocol
// version. Once that succeeded, available() becomes true and commands can be sent with
// sendCommand(). EZSP allows only one outstanding command, so commands are queued.
// Callbacks (asynchronous frames from the NCP) are emitted with callbackReceived().

class ZigbeeInterfaceSilabs : public QObject
{
    Q_OBJECT
public:
    explicit ZigbeeInterfaceSilabs(QObject *parent = nullptr);
    ~ZigbeeInterfaceSilabs() override;

    bool available() const;
    QString serialPort() const;

    // Valid once available
    quint8 protocolVersion() const;
    quint8 stackType() const;
    quint16 stackVersion() const;
    QString stackVersionString() const;
    Silabs::NcpResetCode lastResetCode() const;

    AshProtocol *ash() const;

    ZigbeeInterfaceSilabsReply *sendCommand(Silabs::EzspFrameId frameId, const QByteArray &payload = QByteArray(), int timeout = 5000);

public slots:
    bool enable(const QString &serialPort = "/dev/ttyUSB0", qint32 baudrate = 115200, bool hardwareFlowControl = true);
    void reconnectController();
    // Reset the NCP and negotiate the protocol version again
    void resetNcp();
    void disable();

signals:
    void availableChanged(bool available);
    void callbackReceived(Silabs::EzspFrameId frameId, const QByteArray &payload);
    // The NCP reset unexpectedly or the link failed. The interface will try to recover by itself.
    void ncpFailure(Silabs::EzspStatus reason);

private slots:
    void onReconnectTimeout();
    void onReadyRead();
    void onError(QSerialPort::SerialPortError error);

    void onAshWriteRequested(const QByteArray &data);
    void onAshConnectionEstablished(Silabs::NcpResetCode resetCode);
    void onAshDataReceived(const QByteArray &data);
    void onAshLinkFailed(Silabs::EzspStatus reason, quint8 ncpCode);

private:
    QTimer *m_reconnectTimer = nullptr;
    QSerialPort *m_serialPort = nullptr;
    AshProtocol *m_ash = nullptr;
    bool m_available = false;

    bool m_negotiating = false;
    quint8 m_protocolVersion = 4;
    quint8 m_stackType = 0;
    quint16 m_stackVersion = 0;
    Silabs::NcpResetCode m_lastResetCode = Silabs::NcpResetCodeUnknownReason;

    quint8 m_sequenceNumber = 0;
    QPointer<ZigbeeInterfaceSilabsReply> m_currentReply;
    QQueue<QPointer<ZigbeeInterfaceSilabsReply>> m_commandQueue;

    void setAvailable(bool available);
    ZigbeeInterfaceSilabsReply *enqueueCommand(Silabs::EzspFrameId frameId, const QByteArray &payload, int timeout);
    void sendNextCommand();
    void abortAllCommands(Silabs::EzspStatus status);

    void negotiateVersion(quint8 desiredVersion, bool finalAttempt);
};

#endif // ZIGBEEINTERFACESILABS_H
