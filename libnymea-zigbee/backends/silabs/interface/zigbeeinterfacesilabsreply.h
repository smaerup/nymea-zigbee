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

#ifndef ZIGBEEINTERFACESILABSREPLY_H
#define ZIGBEEINTERFACESILABSREPLY_H

#include <QObject>
#include <QTimer>

#include "silabs.h"

class ZigbeeInterfaceSilabsReply : public QObject
{
    Q_OBJECT

    friend class ZigbeeInterfaceSilabs;
    friend class ZigbeeBridgeControllerSilabs;

public:
    explicit ZigbeeInterfaceSilabsReply(Silabs::EzspFrameId frameId, const QByteArray &requestPayload = QByteArray(), QObject *parent = nullptr, int timeout = 5000);

    // Request content
    Silabs::EzspFrameId frameId() const;
    QByteArray requestPayload() const;
    quint8 sequenceNumber() const;

    // Response content. status() is EzspStatusSuccess if a response frame has been received.
    // The meaning of the response payload depends on the frame, most frames start with an
    // EmberStatus (EZSP < 14) or a 32 bit sl_status_t (EZSP >= 14).
    Silabs::EzspStatus status() const;
    QByteArray responsePayload() const;

    // For replies of high level controller operations: the resulting sl_status_t of the
    // operation (EmberStatus values are normalized). 0 (SL_STATUS_OK) means success.
    quint32 commandStatus() const;

    // True if the frame has been answered and the command status indicates success
    bool succeeded() const;

    bool timedOut() const;
    bool aborted() const;
    void abort();

signals:
    void timeout();
    void finished();

private slots:
    void onTimeout();

private:
    QTimer *m_timer = nullptr;
    bool m_timedOut = false;
    bool m_aborted = false;
    bool m_finished = false;

    Silabs::EzspFrameId m_frameId = Silabs::EzspFrameIdVersion;
    QByteArray m_requestPayload;
    quint8 m_sequenceNumber = 0;

    Silabs::EzspStatus m_status = Silabs::EzspStatusErrorNoResponse;
    quint32 m_commandStatus = 0;
    QByteArray m_responsePayload;

    void startTimer();
    void finish(Silabs::EzspStatus status, const QByteArray &responsePayload = QByteArray());
    void finishWithCommandStatus(Silabs::EzspStatus status, quint32 commandStatus);
};

#endif // ZIGBEEINTERFACESILABSREPLY_H
