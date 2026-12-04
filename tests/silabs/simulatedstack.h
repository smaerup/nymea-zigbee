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

#ifndef SIMULATEDSTACK_H
#define SIMULATEDSTACK_H

#include <QObject>
#include <QList>

#include "simulatedncp.h"
#include "ezspcodec.h"

// Emulates the EmberZNet coordinator stack behind a SimulatedNcp, enough to drive the
// nymea bridge controller through init, network formation, start and data transfer.

class SimulatedStack : public QObject
{
    Q_OBJECT
public:
    explicit SimulatedStack(SimulatedNcp *ncp, QObject *parent = nullptr);

    // Stack state
    quint64 eui64 = 0x00124b0001020304;
    bool networkStored = false;
    bool networkUp = false;
    Ezsp::NetworkParameters networkParameters;
    Ezsp::InitialSecurityState securityState;
    quint32 networkFrameCounter = 4242;
    quint32 restoredFrameCounter = 0;
    bool sendStatusOk = true;
    bool deliverySucceeds = true;
    quint8 apsSequence = 0;
    bool permitJoinOpen = false;
    // major, minor, patch, special as reported with VERSION_INFO
    QList<quint8> firmwareVersion = {7, 4, 4, 0};
    int bootloaderLaunches = 0;

    // Inspection
    QList<quint8> configuredIds;
    QList<quint8> addedEndpoints;
    QList<Ezsp::ApsFrame> sentFrames;
    QList<QByteArray> sentMessages;
    QList<quint16> sentDestinations;
    QList<Silabs::EzspFrameId> sentFrameIds;
    int leaveCount = 0;
    int factoryResets = 0;

    // Neighbor table: short address, LQI, IEEE address
    struct Neighbor { quint16 shortAddress; quint8 lqi; quint64 ieeeAddress; };
    QList<Neighbor> neighbors;
    // Route table: destination, next hop
    QList<QPair<quint16, quint16>> routes;

    // Simulate radio traffic
    void deliverIncomingMessage(const Ezsp::IncomingMessage &message);
    void deviceLeft(quint64 eui64, quint16 nodeId);
    void networkGoesDown();

signals:
    void bootloaderLaunched();

private:
    SimulatedNcp *m_ncp = nullptr;

    quint8 version() const;
    QByteArray status(quint32 slStatus, quint8 emberStatus) const;
    void callbackLater(Silabs::EzspFrameId frameId, const QByteArray &payload, int delay = 5);
    void stackStatusLater(quint32 slStatus, quint8 emberStatus, int delay = 10);
    QByteArray handleSend(Silabs::EzspFrameId frameId, const QByteArray &parameters);
};

#endif // SIMULATEDSTACK_H
