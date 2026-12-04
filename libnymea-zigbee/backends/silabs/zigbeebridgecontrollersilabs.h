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

#ifndef ZIGBEEBRIDGECONTROLLERSILABS_H
#define ZIGBEEBRIDGECONTROLLERSILABS_H

#include <QHash>
#include <QTimer>
#include <QObject>
#include <functional>

#include "zigbee.h"
#include "zigbeeaddress.h"
#include "zigbeenetworkkey.h"
#include "zigbeechannelmask.h"
#include "zigbeenetworkrequest.h"
#include "zigbeebridgecontroller.h"

#include "interface/silabs.h"
#include "interface/ezspcodec.h"
#include "interface/zigbeeinterfacesilabs.h"
#include "interface/zigbeeinterfacesilabsreply.h"
#include "interface/geckobootloader.h"
#include "firmwareupdatehandlersilabs.h"

typedef struct SilabsNetworkConfiguration {
    ZigbeeAddress ieeeAddress;
    quint16 shortAddress = 0;
    quint16 panId = 0;
    quint64 extendedPanId = 0;
    quint8 currentChannel = 0;
    ZigbeeChannelMask channelMask;
    quint8 nwkUpdateId = 0;
    qint8 txPower = 0;
    Silabs::EmberNodeType nodeType = Silabs::EmberNodeTypeUnknownDevice;
    Silabs::EmberNetworkStatus networkStatus = Silabs::EmberNetworkStatusNoNetwork;
    // Outgoing NWK frame counter, needed to restore a network on a replaced NCP
    quint32 networkFrameCounter = 0;
    quint8 networkKeySequenceNumber = 0;
} SilabsNetworkConfiguration;

// Parameters to form (or re-form) a network on the NCP
typedef struct SilabsCommissionParameters {
    quint16 panId = 0;
    quint64 extendedPanId = 0;
    // 0 means: pick the quietest channel from the channel mask with an energy scan
    quint8 channel = 0;
    ZigbeeChannelMask channelMask = ZigbeeChannelMask(ZigbeeChannelMask::ChannelConfigurationAllChannels);
    ZigbeeNetworkKey networkKey;
    ZigbeeNetworkKey trustCenterLinkKey = ZigbeeNetworkKey(QString("5A6967426565416C6C69616E63653039"));
    // When restoring a network on a new NCP, the frame counter must continue from the old value
    quint32 networkFrameCounter = 0;
    qint8 txPower = 8;
} SilabsCommissionParameters;

class ZigbeeBridgeControllerSilabs : public ZigbeeBridgeController
{
    Q_OBJECT

    friend class ZigbeeNetworkSilabs;

public:
    enum ControllerState {
        ControllerStateDown,
        ControllerStateInitialized,
        ControllerStateRunning
    };
    Q_ENUM(ControllerState)

    struct Endpoint {
        quint8 endpointId = 0;
        Zigbee::ZigbeeProfile profile = Zigbee::ZigbeeProfileHomeAutomation;
        quint16 deviceId = 0;
        quint8 deviceVersion = 0;
        QList<quint16> inputClusters;
        QList<quint16> outputClusters;
    };

    struct NeighborEntry {
        quint16 shortAddress = 0xFFFF;
        quint8 averageLqi = 0;
        quint8 inCost = 0;
        quint8 outCost = 0;
        quint8 age = 0;
        ZigbeeAddress ieeeAddress;
    };

    struct RouteEntry {
        quint16 destination = 0xFFFF;
        quint16 nextHop = 0xFFFF;
        quint8 status = 0;
        quint8 age = 0;
        quint8 concentratorType = 0;
        quint8 routeRecordState = 0;
    };

    explicit ZigbeeBridgeControllerSilabs(QObject *parent = nullptr);
    ~ZigbeeBridgeControllerSilabs() override;

    ControllerState state() const;
    ZigbeeInterfaceSilabs *interface() const;

    // Available after init()
    SilabsNetworkConfiguration networkConfiguration() const;
    QString manufacturerName() const;
    QString boardName() const;

    // Endpoints are registered on the NCP during init(). EmberZNet does not allow adding
    // endpoints once the stack is up, so they must be configured before.
    QList<Endpoint> endpoints() const;
    void setEndpoints(const QList<Endpoint> &endpoints);

    // Configure the NCP (stack configuration, policies, endpoints) and read its identity
    ZigbeeInterfaceSilabsReply *init();
    // Bring up the network stored on the NCP. If the NCP has no network, the reply
    // finishes with commandStatus() == Silabs::SlStatusNotJoined.
    ZigbeeInterfaceSilabsReply *start();
    // Form a new network, leaving any existing network first
    ZigbeeInterfaceSilabsReply *commission(const SilabsCommissionParameters &parameters);
    // Restart the NCP. The controller will become unavailable and available again.
    ZigbeeInterfaceSilabsReply *reset();
    // Erase the network and all keys from the NCP, then restart it
    ZigbeeInterfaceSilabsReply *factoryReset();

    // Anything below requires a running network
    ZigbeeInterfaceSilabsReply *requestPermitJoin(quint8 seconds);
    ZigbeeInterfaceSilabsReply *addEndpointToGroup(quint8 endpointId, quint16 groupId);
    ZigbeeInterfaceSilabsReply *setRadioPower(qint8 power);
    // Reads the current network key sequence number and outgoing frame counter
    ZigbeeInterfaceSilabsReply *readNetworkKeyInfo();
    // Read the neighbor and route tables of the NCP. The result is available with
    // neighborTable() and routeTable() once the reply finished.
    ZigbeeInterfaceSilabsReply *readNeighborTable();
    ZigbeeInterfaceSilabsReply *readRouteTable();
    QList<NeighborEntry> neighborTable() const;
    QList<RouteEntry> routeTable() const;

    // Send an APSDE-DATA.request. The reply finishes once the NCP accepted the frame, the
    // delivery result is emitted afterwards with apsDataConfirmReceived().
    ZigbeeInterfaceSilabsReply *requestSendRequest(const ZigbeeNetworkRequest &request);

    // Default endpoints registered by nymea, equal to the other backends
    static QList<Endpoint> defaultEndpoints();

    // Serial port used by enable() and to re-enable the controller after a firmware update
    void setSerialPortConfiguration(const QString &serialPort, qint32 baudrate, bool hardwareFlowControl);

    // Firmware update with the Gecko bootloader, configured with zigbee-update-provider-silabs.conf
    bool updateAvailable(const QString &currentVersion) override;
    QString updateFirmwareVersion() const override;
    // Restart a running NCP into the bootloader and flash the configured image
    void startFirmwareUpdate() override;
    // Flash the configured image on a device which is already waiting in the bootloader
    void startFactoryResetUpdate() override;

public slots:
    bool enable(const QString &serialPort, qint32 baudrate, bool hardwareFlowControl = true);
    void disable();

protected:
    void initializeUpdateProvider() override;

signals:
    void firmwareUpdateProgressChanged(int percent);
    void controllerStateChanged(ZigbeeBridgeControllerSilabs::ControllerState state);
    void permitJoinStateChanged(quint8 duration);
    void deviceJoined(quint16 shortAddress, const ZigbeeAddress &ieeeAddress);
    void nodeLeft(const ZigbeeAddress &ieeeAddress);
    void networkConfigurationChanged(const SilabsNetworkConfiguration &configuration);

private slots:
    void onInterfaceAvailableChanged(bool available);
    void onInterfaceCallbackReceived(Silabs::EzspFrameId frameId, const QByteArray &payload);
    void onPermitJoinTimeout();

private:
    typedef std::function<void(Ezsp::PayloadReader &reader)> ResponseHandler;
    typedef std::function<void(bool reached)> StackStatusHandler;

    struct StackStatusWaiter {
        quint32 status = 0;
        QTimer *timer = nullptr;
        StackStatusHandler handler;
    };

    struct ConfigValue {
        Silabs::EzspConfigId configId;
        quint16 value;
        bool minimum;
    };

    ZigbeeInterfaceSilabs *m_interface = nullptr;
    ControllerState m_controllerState = ControllerStateDown;
    SilabsNetworkConfiguration m_networkConfiguration;
    QString m_manufacturerName;
    QString m_boardName;
    QList<Endpoint> m_endpoints;
    QList<StackStatusWaiter*> m_stackStatusWaiters;
    QTimer m_permitJoinTimer;
    quint8 m_multicastTableIndex = 0;
    QList<NeighborEntry> m_neighborTable;
    QString m_serialPort;
    qint32 m_baudrate = 115200;
    bool m_hardwareFlowControl = false;
    FirmwareUpdateHandlerSilabs *m_firmwareUpdateHandler = nullptr;
    GeckoBootloader *m_bootloader = nullptr;
    bool m_initialFlash = false;
    // Avoid flashing in a loop if the new firmware reports another version than configured
    QString m_flashedFirmwareVersion;

    void runBootloader();
    void finishFirmwareUpdate(bool success, const QString &errorString);
    QList<RouteEntry> m_routeTable;

    // Energy scan results while forming a network
    QHash<quint8, qint8> m_energyScanResults;
    std::function<void()> m_scanCompleteHandler;

    quint8 protocolVersion() const;
    void setState(ControllerState state);

    ZigbeeInterfaceSilabsReply *createCompositeReply(Silabs::EzspFrameId frameId, int timeout);
    void finishComposite(ZigbeeInterfaceSilabsReply *composite, Silabs::EzspStatus status, quint32 commandStatus = 0);
    // Send a command as part of a composite operation. The handler is only called if the
    // command got a response, otherwise the composite reply finishes with the error.
    void sendStep(ZigbeeInterfaceSilabsReply *composite, Silabs::EzspFrameId frameId, const QByteArray &payload, ResponseHandler handler, int timeout = 5000);

    void waitForStackStatus(quint32 slStatus, int timeout, StackStatusHandler handler);
    void processStackStatus(quint32 slStatus);

    // Init helpers
    QList<ConfigValue> configuration() const;
    void writeConfiguration(ZigbeeInterfaceSilabsReply *composite, QList<ConfigValue> values, std::function<void()> done);
    void writePolicies(ZigbeeInterfaceSilabsReply *composite, QList<QPair<Silabs::EzspPolicyId, quint8>> policies, std::function<void()> done);
    void registerEndpoints(ZigbeeInterfaceSilabsReply *composite, QList<Endpoint> endpoints, std::function<void()> done);
    void readManufacturingToken(ZigbeeInterfaceSilabsReply *composite, quint8 tokenId, std::function<void(const QString &value)> done);

    // Start helpers
    void postStartup(ZigbeeInterfaceSilabsReply *composite);
    void leaveNetworkIfJoined(ZigbeeInterfaceSilabsReply *composite, std::function<void()> done);
    void selectChannel(ZigbeeInterfaceSilabsReply *composite, const SilabsCommissionParameters &parameters, std::function<void(quint8 channel)> done);
    void formNetwork(ZigbeeInterfaceSilabsReply *composite, const SilabsCommissionParameters &parameters, quint8 channel);

    // Table helpers
    void readNeighborEntry(ZigbeeInterfaceSilabsReply *composite, quint8 index, quint8 count, QList<NeighborEntry> entries);
    void readRouteEntry(ZigbeeInterfaceSilabsReply *composite, quint8 index, quint8 count, QList<RouteEntry> entries);

    // Callbacks
    void handleIncomingMessage(const QByteArray &payload);
    void handleMessageSent(const QByteArray &payload);
    void handleTrustCenterJoin(const QByteArray &payload);

    void sendResolvedRequest(ZigbeeInterfaceSilabsReply *composite, const ZigbeeNetworkRequest &request, quint16 destination);
};

QDebug operator<<(QDebug debug, const SilabsNetworkConfiguration &configuration);

#endif // ZIGBEEBRIDGECONTROLLERSILABS_H
