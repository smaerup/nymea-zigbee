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


#ifndef ZIGBEENETWORKSILABS_H
#define ZIGBEENETWORKSILABS_H

#include <QHash>
#include <QTimer>
#include <QObject>
#include <QPointer>

#include "zigbeenetwork.h"
#include "zigbeebridgecontrollersilabs.h"

class ZigbeeNetworkSilabs : public ZigbeeNetwork
{
    Q_OBJECT
public:
    explicit ZigbeeNetworkSilabs(const QUuid &networkUuid, QObject *parent = nullptr);

    ZigbeeBridgeController *bridgeController() const override;
    Zigbee::ZigbeeBackendType backendType() const override;

    // Sending an APSDE-DATA.request, will be finished on APSDE-DATA.confirm
    ZigbeeNetworkReply *sendRequest(const ZigbeeNetworkRequest &request) override;

    void setPermitJoining(quint8 duration, quint16 address = Zigbee::BroadcastAddressAllRouters) override;

    // The outgoing NWK frame counter is stored next to the network database, so the
    // network can be restored with a valid counter if the NCP loses its configuration
    // (for example after flashing a firmware which erases the NVM).
    quint32 storedFrameCounter() const;

    // When restoring a network, continue this far above the last stored frame counter
    static const quint32 frameCounterRestoreMargin = 100000;

public slots:
    void startNetwork() override;
    void stopNetwork() override;
    void reset() override;
    void factoryResetNetwork() override;
    void destroyNetwork() override;

private slots:
    void onControllerAvailableChanged(bool available);
    void onControllerStateChanged(ZigbeeBridgeControllerSilabs::ControllerState state);
    void onPermitJoinStateChanged(quint8 duration);
    void onDeviceJoined(quint16 shortAddress, const ZigbeeAddress &ieeeAddress);
    void onNodeLeft(const ZigbeeAddress &ieeeAddress);
    void onNetworkConfigurationChanged(const SilabsNetworkConfiguration &configuration);

    void onApsDataConfirmReceived(const Zigbee::ApsdeDataConfirm &confirm);
    void onApsDataIndicationReceived(const Zigbee::ApsdeDataIndication &indication);

    void saveFrameCounter();

private:
    ZigbeeBridgeControllerSilabs *m_controller = nullptr;
    QList<ZigbeeNetworkReply *> m_requestQueue;
    QHash<quint8, ZigbeeNetworkReply *> m_pendingReplies;
    QTimer *m_frameCounterTimer = nullptr;
    QMetaObject::Connection m_coordinatorStateConnection;

    void initController();
    void startControllerNetwork();
    void commissionController(bool restore);
    bool canRestoreNetwork() const;
    void onNetworkRunning();

    void dispatchRequest(ZigbeeNetworkReply *reply);
    void finishPendingRequests(ZigbeeNetworkReply::Error error);

    QString frameCounterSettingsFile() const;
    void storeFrameCounter(quint32 frameCounter);
    void removeFrameCounterSettings();

    // The NCP does not loop back ZDO requests addressed to the coordinator itself,
    // they are answered locally from the controller state.
    bool isCoordinatorZdoRequest(const ZigbeeNetworkRequest &request) const;
    void handleCoordinatorZdoRequest(ZigbeeNetworkReply *reply);
    void respondCoordinatorZdo(ZigbeeNetworkReply *reply, const QByteArray &responsePayload);
    QByteArray buildNodeDescriptor() const;
    QByteArray buildSimpleDescriptor(const ZigbeeBridgeControllerSilabs::Endpoint &endpoint) const;
};

#endif // ZIGBEENETWORKSILABS_H
