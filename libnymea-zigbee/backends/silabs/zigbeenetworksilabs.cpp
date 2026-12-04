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


#include "zigbeenetworksilabs.h"
#include "loggingcategory.h"
#include "zigbeeutils.h"
#include "zdo/zigbeedeviceprofile.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QDataStream>
#include <QRandomGenerator>

// Silicon Laboratories manufacturer code
#define SILABS_MANUFACTURER_CODE 0x1049

ZigbeeNetworkSilabs::ZigbeeNetworkSilabs(const QUuid &networkUuid, QObject *parent) :
    ZigbeeNetwork(networkUuid, parent)
{
    m_controller = new ZigbeeBridgeControllerSilabs(this);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::availableChanged, this, &ZigbeeNetworkSilabs::onControllerAvailableChanged);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::controllerStateChanged, this, &ZigbeeNetworkSilabs::onControllerStateChanged);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::firmwareVersionChanged, this, &ZigbeeNetworkSilabs::firmwareVersionChanged);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::permitJoinStateChanged, this, &ZigbeeNetworkSilabs::onPermitJoinStateChanged);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::deviceJoined, this, &ZigbeeNetworkSilabs::onDeviceJoined);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::nodeLeft, this, &ZigbeeNetworkSilabs::onNodeLeft);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::networkConfigurationChanged, this, &ZigbeeNetworkSilabs::onNetworkConfigurationChanged);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::apsDataConfirmReceived, this, &ZigbeeNetworkSilabs::onApsDataConfirmReceived);
    connect(m_controller, &ZigbeeBridgeControllerSilabs::apsDataIndicationReceived, this, &ZigbeeNetworkSilabs::onApsDataIndicationReceived);

    connect(m_controller, &ZigbeeBridgeControllerSilabs::updateRunningChanged, this, [this](bool updateRunning){
        if (updateRunning) {
            qCDebug(dcZigbeeNetwork()) << "The controller is performing a firmware update.";
            m_frameCounterTimer->stop();
            finishPendingRequests(ZigbeeNetworkReply::ErrorNetworkOffline);
            setPermitJoiningState(false);
            setState(StateUpdating);
        } else {
            qCDebug(dcZigbeeNetwork()) << "The controller firmware update finished. Waiting for the controller.";
            setState(StateOffline);
        }
    });
    connect(m_controller, &ZigbeeBridgeControllerSilabs::firmwareUpdateProgressChanged, this, [](int percent){
        qCDebug(dcZigbeeNetwork()) << "Firmware update progress" << percent << "%";
    });

    // Persist the outgoing frame counter regularly
    m_frameCounterTimer = new QTimer(this);
    m_frameCounterTimer->setInterval(15 * 60 * 1000);
    connect(m_frameCounterTimer, &QTimer::timeout, this, &ZigbeeNetworkSilabs::saveFrameCounter);
}

ZigbeeBridgeController *ZigbeeNetworkSilabs::bridgeController() const
{
    return m_controller;
}

Zigbee::ZigbeeBackendType ZigbeeNetworkSilabs::backendType() const
{
    return Zigbee::ZigbeeBackendTypeSilabs;
}

ZigbeeNetworkReply *ZigbeeNetworkSilabs::sendRequest(const ZigbeeNetworkRequest &request)
{
    ZigbeeNetworkReply *reply = createNetworkReply(request);

    // Finish the reply right away if the network is offline
    if (!m_controller->available() || state() == ZigbeeNetwork::StateOffline || state() == ZigbeeNetwork::StateStopping) {
        finishNetworkReply(reply, ZigbeeNetworkReply::ErrorNetworkOffline);
        return reply;
    }

    if (state() != ZigbeeNetwork::StateRunning) {
        m_requestQueue.append(reply);
        connect(reply, &ZigbeeNetworkReply::finished, this, [this, reply](){
            m_requestQueue.removeAll(reply);
        });
        return reply;
    }

    dispatchRequest(reply);
    return reply;
}

void ZigbeeNetworkSilabs::setPermitJoining(quint8 duration, quint16 address)
{
    if (duration > 0) {
        qCDebug(dcZigbeeNetwork()) << "Set permit join for" << duration << "s on" << ZigbeeUtils::convertUint16ToHexString(address);
    } else {
        qCDebug(dcZigbeeNetwork()) << "Disable permit join on" << ZigbeeUtils::convertUint16ToHexString(address);
    }

    if (state() != StateRunning) {
        qCWarning(dcZigbeeNetwork()) << "Cannot set permit join, the network is not running.";
        return;
    }

    bool includesCoordinator = address >= Zigbee::BroadcastAddressAllRouters || address == m_controller->networkConfiguration().shortAddress;

    // Ask the routers in the network (or a specific router) to open up as well
    if (address != m_controller->networkConfiguration().shortAddress) {
        ZigbeeNetworkRequest request;
        request.setRequestId(generateSequenceNumber());
        request.setDestinationAddressMode(Zigbee::DestinationAddressModeShortAddress);
        request.setDestinationShortAddress(address);
        request.setProfileId(Zigbee::ZigbeeProfileDevice);
        request.setClusterId(ZigbeeDeviceProfile::MgmtPermitJoinRequest);
        request.setSourceEndpoint(0);
        request.setDestinationEndpoint(0);
        request.setRadius(30);
        request.setTxOptions(Zigbee::ZigbeeTxOptions());

        QByteArray asdu;
        QDataStream stream(&asdu, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream << request.requestId() << duration << static_cast<quint8>(0x01); // TC significance
        request.setAsdu(asdu);

        ZigbeeNetworkReply *reply = sendRequest(request);
        connect(reply, &ZigbeeNetworkReply::finished, this, [reply, duration, address, includesCoordinator, this](){
            if (reply->error() != ZigbeeNetworkReply::ErrorNoError) {
                qCWarning(dcZigbeeNetwork()) << "Could not send permit join request to" << ZigbeeUtils::convertUint16ToHexString(address) << reply->error();
                return;
            }
            // The coordinator state is tracked from the NCP, only track remote routers here
            if (!includesCoordinator) {
                setPermitJoiningState(duration > 0, duration);
            }
        });
    }

    if (!includesCoordinator)
        return;

    ZigbeeInterfaceSilabsReply *reply = m_controller->requestPermitJoin(duration);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, duration](){
        if (!reply->succeeded()) {
            qCWarning(dcZigbeeNetwork()) << "Could not set permit join on the coordinator" << reply->status() << reply->commandStatus();
            setPermitJoiningState(false);
            return;
        }
        qCDebug(dcZigbeeNetwork()) << "Permit join on the coordinator set to" << duration << "s";
        setPermitJoiningState(duration > 0, duration);
    });
}

quint32 ZigbeeNetworkSilabs::storedFrameCounter() const
{
    QSettings settings(frameCounterSettingsFile(), QSettings::IniFormat);
    return settings.value("networkFrameCounter", 0).toUInt();
}

void ZigbeeNetworkSilabs::startNetwork()
{
    loadNetwork();

    m_controller->setSerialPortConfiguration(serialPortName(), serialBaudrate(), false);
    if (m_controller->canUpdate() && !m_controller->initiallyFlashed()) {
        qCDebug(dcZigbeeNetwork()) << "The controller firmware has not been flashed initially. Flashing" << m_controller->updateFirmwareVersion();
        m_controller->startFactoryResetUpdate();
        return;
    }

    // The stock ZBC-M2 firmware runs over USB CDC, no flow control is required. EmberZNet NCP firmwares with
    // hardware flow control work without it as well, the host is fast enough to never overrun the NCP.
    if (!m_controller->enable(serialPortName(), serialBaudrate(), false)) {
        setPermitJoiningState(false);
        setState(StateOffline);
        setError(ErrorHardwareUnavailable);
        return;
    }

    setPermitJoiningState(false);
}

void ZigbeeNetworkSilabs::stopNetwork()
{
    setState(StateStopping);
    m_frameCounterTimer->stop();
    finishPendingRequests(ZigbeeNetworkReply::ErrorNetworkOffline);
    m_controller->disable();
    setPermitJoiningState(false);
    setState(StateOffline);
}

void ZigbeeNetworkSilabs::reset()
{
    qCDebug(dcZigbeeNetwork()) << "Resetting controller.";
    saveFrameCounter();
    m_controller->reset();
}

void ZigbeeNetworkSilabs::factoryResetNetwork()
{
    qCDebug(dcZigbeeNetwork()) << "Factory resetting network and forget all information. This cannot be undone.";

    m_frameCounterTimer->stop();
    finishPendingRequests(ZigbeeNetworkReply::ErrorNetworkOffline);

    // The NCP must be initialized to accept commands
    if (m_controller->state() == ZigbeeBridgeControllerSilabs::ControllerStateDown || !m_controller->available()) {
        qCDebug(dcZigbeeNetwork()) << "Controller not available, clearing the local network only.";
        m_controller->disable();
        clearSettings();
        removeFrameCounterSettings();
        setMacAddress(ZigbeeAddress("00:00:00:00:00:00:00:00"));
        setState(StateOffline);
        setError(ErrorNoError);
        startNetwork();
        return;
    }

    ZigbeeInterfaceSilabsReply *reply = m_controller->factoryReset();
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [=](){
        qCDebug(dcZigbeeNetwork()) << "Factory reset reply finished" << reply->status() << reply->commandStatus();

        m_controller->disable();
        clearSettings();
        removeFrameCounterSettings();
        setMacAddress(ZigbeeAddress("00:00:00:00:00:00:00:00"));
        setState(StateOffline);
        setError(ErrorNoError);
        qCDebug(dcZigbeeNetwork()) << "The factory reset is finished. Restarting with a fresh network.";
        startNetwork();
    });
}

void ZigbeeNetworkSilabs::destroyNetwork()
{
    qCDebug(dcZigbeeNetwork()) << "Destroy network and delete the database";
    m_frameCounterTimer->stop();
    finishPendingRequests(ZigbeeNetworkReply::ErrorNetworkOffline);
    m_controller->disable();
    clearSettings();
    removeFrameCounterSettings();
}

void ZigbeeNetworkSilabs::onControllerAvailableChanged(bool available)
{
    if (!available) {
        m_frameCounterTimer->stop();
        finishPendingRequests(ZigbeeNetworkReply::ErrorNetworkOffline);
        if (state() == StateStopping || m_controller->updateRunning()) {
            // Disabled on purpose
            return;
        }

        qCWarning(dcZigbeeNetwork()) << "Hardware controller is not available any more.";
        setPermitJoiningState(false);
        setState(StateOffline);
        setError(ErrorHardwareUnavailable);
        return;
    }

    setPermitJoiningState(false);
    setState(StateOffline);
    setError(ErrorNoError);
    qCDebug(dcZigbeeNetwork()) << "Hardware controller is now available.";
    initController();
}

void ZigbeeNetworkSilabs::onControllerStateChanged(ZigbeeBridgeControllerSilabs::ControllerState controllerState)
{
    switch (controllerState) {
    case ZigbeeBridgeControllerSilabs::ControllerStateDown:
        m_frameCounterTimer->stop();
        if (state() != StateUninitialized && !m_controller->updateRunning())
            setState(StateOffline);
        break;
    case ZigbeeBridgeControllerSilabs::ControllerStateInitialized: {
        m_frameCounterTimer->stop();
        if (state() == StateRunning) {
            // The network went down while running, the NCP will try to bring it up again
            qCWarning(dcZigbeeNetwork()) << "The network on the controller went down. Restarting it.";
        }

        if (m_controller->canUpdate() && !m_controller->updateRunning() && m_controller->updateAvailable(m_controller->firmwareVersion())) {
            qCDebug(dcZigbeeNetwork()) << "There is an update available for this zigbee controller:" << m_controller->firmwareVersion() << "-->" << m_controller->updateFirmwareVersion();
            m_controller->startFirmwareUpdate();
            return;
        }

        ZigbeeAddress controllerAddress = m_controller->networkConfiguration().ieeeAddress;
        qCDebug(dcZigbeeNetwork()) << "Controller initialized";
        qCDebug(dcZigbeeNetwork()) << "Stored MAC address:" << macAddress() << "Controller MAC address:" << controllerAddress;

        if (macAddress() == ZigbeeAddress("00:00:00:00:00:00:00:00")) {
            qCDebug(dcZigbeeNetwork()) << "Controller is not comissioned yet. Comissioning now...";
            commissionController(false);
            return;
        }

        if (controllerAddress != macAddress()) {
            qCWarning(dcZigbeeNetwork()) << "The controller MAC address changed. Please connect the original controller or create a new network.";
            stopNetwork();
            setState(StateUninitialized);
            setError(ErrorHardwareModuleChanged);
            return;
        }

        qCDebug(dcZigbeeNetwork()) << "Controller is ready and commissioned.";
        startControllerNetwork();
        break;
    }
    case ZigbeeBridgeControllerSilabs::ControllerStateRunning:
        onNetworkRunning();
        break;
    }
}

void ZigbeeNetworkSilabs::onPermitJoinStateChanged(quint8 duration)
{
    setPermitJoiningState(duration > 0, duration);
}

void ZigbeeNetworkSilabs::onDeviceJoined(quint16 shortAddress, const ZigbeeAddress &ieeeAddress)
{
    // The node gets created once the device announce arrives
    qCDebug(dcZigbeeNetwork()) << "Device joined the network" << ieeeAddress.toString() << ZigbeeUtils::convertUint16ToHexString(shortAddress);
}

void ZigbeeNetworkSilabs::onNodeLeft(const ZigbeeAddress &ieeeAddress)
{
    if (!hasNode(ieeeAddress)) {
        qCDebug(dcZigbeeNetwork()) << "Unknown node left the network" << ieeeAddress.toString();
        return;
    }

    ZigbeeNode *node = getZigbeeNode(ieeeAddress);
    qCDebug(dcZigbeeNetwork()) << node << "left the network";
    removeNode(node);
}

void ZigbeeNetworkSilabs::onNetworkConfigurationChanged(const SilabsNetworkConfiguration &configuration)
{
    if (state() != StateRunning)
        return;

    setPanId(configuration.panId);
    setExtendedPanId(configuration.extendedPanId);
    setChannel(configuration.currentChannel);
}

void ZigbeeNetworkSilabs::onApsDataConfirmReceived(const Zigbee::ApsdeDataConfirm &confirm)
{
    ZigbeeNetworkReply *reply = m_pendingReplies.value(confirm.requestId);
    if (!reply) {
        qCDebug(dcZigbeeNetwork()) << "Received confirmation but could not find any reply. Ignoring the confirmation" << confirm.requestId;
        return;
    }

    setReplyResponseError(reply, confirm.zigbeeStatusCode);
}

void ZigbeeNetworkSilabs::onApsDataIndicationReceived(const Zigbee::ApsdeDataIndication &indication)
{
    if (indication.profileId == Zigbee::ZigbeeProfileDevice) {
        handleZigbeeDeviceProfileIndication(indication);
        return;
    }

    handleZigbeeClusterLibraryIndication(indication);
}

void ZigbeeNetworkSilabs::saveFrameCounter()
{
    if (m_controller->state() != ZigbeeBridgeControllerSilabs::ControllerStateRunning)
        return;

    ZigbeeInterfaceSilabsReply *reply = m_controller->readNetworkKeyInfo();
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply](){
        if (!reply->succeeded()) {
            qCWarning(dcZigbeeNetwork()) << "Could not read the network frame counter" << reply->status() << reply->commandStatus();
            return;
        }
        storeFrameCounter(m_controller->networkConfiguration().networkFrameCounter);
    });
}

void ZigbeeNetworkSilabs::initController()
{
    qCDebug(dcZigbeeNetwork()) << "Initializing controller";
    setState(StateStarting);
    setError(ErrorNoError);

    ZigbeeInterfaceSilabsReply *reply = m_controller->init();
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply](){
        if (!reply->succeeded()) {
            qCWarning(dcZigbeeNetwork()) << "Error initializing controller" << reply->status() << reply->commandStatus();
            setState(StateUninitialized);
            setError(ErrorZigbeeError);
        }
    });
}

void ZigbeeNetworkSilabs::startControllerNetwork()
{
    setState(StateStarting);
    qCDebug(dcZigbeeNetwork()) << "Starting network on controller...";

    ZigbeeInterfaceSilabsReply *reply = m_controller->start();
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply](){
        if (reply->succeeded())
            return;

        if (reply->status() == Silabs::EzspStatusSuccess && reply->commandStatus() == Silabs::SlStatusNotJoined) {
            // The NCP lost its network, e.g. after a firmware update which erased the NVM
            if (canRestoreNetwork()) {
                qCWarning(dcZigbeeNetwork()) << "The controller has no network configured. Restoring the network from the stored configuration.";
                commissionController(true);
                return;
            }

            qCWarning(dcZigbeeNetwork()) << "The controller has no network configured and there is not enough information to restore it.";
            setState(StateUninitialized);
            setError(ErrorZigbeeError);
            return;
        }

        qCWarning(dcZigbeeNetwork()) << "Error starting network." << reply->status() << reply->commandStatus();
        setState(StateOffline);
        setError(ErrorZigbeeError);
    });
}

void ZigbeeNetworkSilabs::commissionController(bool restore)
{
    SilabsCommissionParameters parameters;
    parameters.channelMask = channelMask();

    ZigbeeSecurityConfiguration security = securityConfiguration();

    if (restore) {
        parameters.panId = panId();
        parameters.extendedPanId = extendedPanId();
        parameters.channel = static_cast<quint8>(channel());
        parameters.networkKey = security.networkKey();
        parameters.trustCenterLinkKey = security.globalTrustCenterLinkKey();
        quint32 frameCounter = storedFrameCounter();
        // Without a stored value, jump far ahead to be on the safe side
        if (frameCounter > 0xFFFFFFFF - frameCounterRestoreMargin) {
            parameters.networkFrameCounter = 0xFFFFFFFF;
        } else {
            parameters.networkFrameCounter = frameCounter + frameCounterRestoreMargin;
        }
        qCDebug(dcZigbeeNetwork()) << "Restoring network. PAN ID" << ZigbeeUtils::convertUint16ToHexString(parameters.panId)
                                   << "channel" << parameters.channel << "frame counter" << parameters.networkFrameCounter;
    } else {
        if (security.networkKey().isNull()) {
            security.setNetworkKey(ZigbeeNetworkKey::generateKey());
            setSecurityConfiguration(security);
            qCDebug(dcZigbeeNetwork()) << "Generated new network key";
        }
        parameters.panId = ZigbeeUtils::generateRandomPanId();
        parameters.extendedPanId = QRandomGenerator::global()->generate64();
        parameters.channel = 0; // Energy scan within the channel mask
        parameters.networkKey = security.networkKey();
        parameters.trustCenterLinkKey = security.globalTrustCenterLinkKey();
        qCDebug(dcZigbeeNetwork()) << "Commissioning controller";
    }

    setState(StateStarting);
    ZigbeeInterfaceSilabsReply *reply = m_controller->commission(parameters);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, restore](){
        if (!reply->succeeded()) {
            qCWarning(dcZigbeeNetwork()) << "Error commissioning controller." << reply->status() << reply->commandStatus();
            setState(StateUninitialized);
            setError(ErrorZigbeeError);
            return;
        }

        qCDebug(dcZigbeeNetwork()) << (restore ? "Network restored" : "Controller commissioned");
        setMacAddress(m_controller->networkConfiguration().ieeeAddress);
    });
}

bool ZigbeeNetworkSilabs::canRestoreNetwork() const
{
    ZigbeeNetworkSilabs *self = const_cast<ZigbeeNetworkSilabs *>(this);
    return self->panId() != 0 && extendedPanId() != 0 && channel() >= 11 && channel() <= 26 && !securityConfiguration().networkKey().isNull();
}

void ZigbeeNetworkSilabs::onNetworkRunning()
{
    SilabsNetworkConfiguration configuration = m_controller->networkConfiguration();
    qCDebug(dcZigbeeNetwork()) << "Controller network running" << configuration;

    if (extendedPanId() != 0 && configuration.extendedPanId != extendedPanId()) {
        qCWarning(dcZigbeeNetwork()) << "The network on the controller is not the stored network. Has the controller been commissioned by something else?"
                                     << ZigbeeAddress(configuration.extendedPanId).toString() << "!=" << ZigbeeAddress(extendedPanId()).toString();
    }

    setPanId(configuration.panId);
    setExtendedPanId(configuration.extendedPanId);
    setChannel(configuration.currentChannel);

    if (configuration.networkFrameCounter > storedFrameCounter())
        storeFrameCounter(configuration.networkFrameCounter);
    m_frameCounterTimer->start();

    // If this is a first start (no coordinator node loaded from the database) add ourselves now
    if (!m_coordinatorNode) {
        qCDebug(dcZigbeeNetwork()) << "Initializing coordinator node";
        ZigbeeNode *coordinatorNode = createNode(configuration.shortAddress, configuration.ieeeAddress, this);
        m_coordinatorNode = coordinatorNode;
        addUnitializedNode(coordinatorNode);
    }

    setState(StateRunning);

    // Introspect ourselves on every start, the endpoints might have changed with an update
    ZigbeeNode *coordinatorNode = m_coordinatorNode;
    disconnect(m_coordinatorStateConnection);
    m_coordinatorStateConnection = connect(coordinatorNode, &ZigbeeNode::stateChanged, this, [this, coordinatorNode](ZigbeeNode::State nodeState){
        if (nodeState == ZigbeeNode::StateInitialized && coordinatorNode == m_coordinatorNode) {
            QString manufacturer = m_controller->manufacturerName().isEmpty() ? QString("Silicon Labs") : m_controller->manufacturerName();
            QString model = m_controller->boardName().isEmpty() ? QString("EmberZNet NCP") : m_controller->boardName();
            setNodeInformation(m_coordinatorNode, manufacturer, model, m_controller->firmwareVersion());
        }
    });
    coordinatorNode->startInitialization();

    while (!m_requestQueue.isEmpty()) {
        dispatchRequest(m_requestQueue.takeFirst());
    }
}

void ZigbeeNetworkSilabs::dispatchRequest(ZigbeeNetworkReply *reply)
{
    const ZigbeeNetworkRequest request = reply->request();

    if (isCoordinatorZdoRequest(request)) {
        handleCoordinatorZdoRequest(reply);
        return;
    }

    // Keep the reply until the APS confirm arrived
    quint8 requestId = request.requestId();
    m_pendingReplies.insert(requestId, reply);
    connect(reply, &ZigbeeNetworkReply::finished, this, [this, requestId, reply](){
        if (m_pendingReplies.value(requestId) == reply) {
            m_pendingReplies.remove(requestId);
        }
    });

    ZigbeeInterfaceSilabsReply *interfaceReply = m_controller->requestSendRequest(request);
    connect(interfaceReply, &ZigbeeInterfaceSilabsReply::finished, reply, [this, reply, interfaceReply](){
        if (!interfaceReply->succeeded()) {
            qCWarning(dcZigbeeController()) << "Could not send request to controller." << interfaceReply->status() << interfaceReply->commandStatus();
            finishNetworkReply(reply, ZigbeeNetworkReply::ErrorInterfaceError);
            return;
        }

        // The NCP accepted the request, the reply finishes with the APS confirm or times out
        startWaitingReply(reply);
    });
}

void ZigbeeNetworkSilabs::finishPendingRequests(ZigbeeNetworkReply::Error error)
{
    QList<ZigbeeNetworkReply *> replies = m_requestQueue;
    m_requestQueue.clear();
    foreach (ZigbeeNetworkReply *reply, m_pendingReplies.values()) {
        if (!replies.contains(reply)) {
            replies.append(reply);
        }
    }
    m_pendingReplies.clear();

    foreach (ZigbeeNetworkReply *reply, replies) {
        finishNetworkReply(reply, error);
    }
}

QString ZigbeeNetworkSilabs::frameCounterSettingsFile() const
{
    return settingsDirectory().absolutePath() + QDir::separator() + QString("zigbee-network-%1-silabs.conf").arg(networkUuid().toString().remove('{').remove('}'));
}

void ZigbeeNetworkSilabs::storeFrameCounter(quint32 frameCounter)
{
    QSettings settings(frameCounterSettingsFile(), QSettings::IniFormat);
    if (settings.value("networkFrameCounter", 0).toUInt() > frameCounter) {
        // Never go backwards, the NCP might have been replaced or reset
        return;
    }

    qCDebug(dcZigbeeNetwork()) << "Storing network frame counter" << frameCounter;
    settings.setValue("networkFrameCounter", frameCounter);
    settings.sync();
}

void ZigbeeNetworkSilabs::removeFrameCounterSettings()
{
    QFile::remove(frameCounterSettingsFile());
}

bool ZigbeeNetworkSilabs::isCoordinatorZdoRequest(const ZigbeeNetworkRequest &request) const
{
    if (request.profileId() != Zigbee::ZigbeeProfileDevice)
        return false;

    if (m_controller->state() != ZigbeeBridgeControllerSilabs::ControllerStateRunning)
        return false;

    SilabsNetworkConfiguration configuration = m_controller->networkConfiguration();
    switch (request.destinationAddressMode()) {
    case Zigbee::DestinationAddressModeShortAddress:
        return request.destinationShortAddress() == configuration.shortAddress;
    case Zigbee::DestinationAddressModeIeeeAddress:
        return request.destinationIeeeAddress() == configuration.ieeeAddress;
    default:
        return false;
    }
}

void ZigbeeNetworkSilabs::handleCoordinatorZdoRequest(ZigbeeNetworkReply *reply)
{
    const ZigbeeNetworkRequest request = reply->request();
    const SilabsNetworkConfiguration configuration = m_controller->networkConfiguration();

    QDataStream requestStream(request.asdu());
    requestStream.setByteOrder(QDataStream::LittleEndian);
    quint8 transactionSequenceNumber = 0;
    requestStream >> transactionSequenceNumber;

    qCDebug(dcZigbeeNetwork()) << "Answering ZDO request for the coordinator locally"
                               << static_cast<ZigbeeDeviceProfile::ZdoCommand>(request.clusterId());

    QByteArray response;
    QDataStream stream(&response, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);

    switch (request.clusterId()) {
    case ZigbeeDeviceProfile::NetworkAddressRequest:
    case ZigbeeDeviceProfile::IeeeAddressRequest:
        stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
        stream << configuration.ieeeAddress.toUInt64();
        stream << configuration.shortAddress;
        break;
    case ZigbeeDeviceProfile::NodeDescriptorRequest:
        stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
        stream << configuration.shortAddress;
        response.append(buildNodeDescriptor());
        break;
    case ZigbeeDeviceProfile::PowerDescriptorRequest:
        stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
        stream << configuration.shortAddress;
        // Receiver on when idle, mains powered, 100 %
        stream << static_cast<quint8>(0x10);
        stream << static_cast<quint8>(0xC1);
        break;
    case ZigbeeDeviceProfile::ActiveEndpointsRequest: {
        QList<ZigbeeBridgeControllerSilabs::Endpoint> endpoints = m_controller->endpoints();
        stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
        stream << configuration.shortAddress;
        stream << static_cast<quint8>(endpoints.count());
        foreach (const ZigbeeBridgeControllerSilabs::Endpoint &endpoint, endpoints) {
            stream << endpoint.endpointId;
        }
        break;
    }
    case ZigbeeDeviceProfile::SimpleDescriptorRequest: {
        quint16 addressOfInterest = 0; quint8 endpointId = 0;
        requestStream >> addressOfInterest >> endpointId;
        bool found = false;
        foreach (const ZigbeeBridgeControllerSilabs::Endpoint &endpoint, m_controller->endpoints()) {
            if (endpoint.endpointId == endpointId) {
                QByteArray descriptor = buildSimpleDescriptor(endpoint);
                stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
                stream << configuration.shortAddress;
                stream << static_cast<quint8>(descriptor.length());
                response.append(descriptor);
                found = true;
                break;
            }
        }
        if (!found) {
            stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusNotActive);
            stream << configuration.shortAddress;
            stream << static_cast<quint8>(0);
        }
        break;
    }
    case ZigbeeDeviceProfile::MgmtPermitJoinRequest: {
        quint8 duration = 0;
        requestStream >> duration;
        ZigbeeInterfaceSilabsReply *permitReply = m_controller->requestPermitJoin(duration);
        connect(permitReply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, permitReply](){
            QByteArray permitResponse(1, static_cast<char>(permitReply->succeeded() ? ZigbeeDeviceProfile::StatusSuccess : ZigbeeDeviceProfile::StatusNotPermitted));
            respondCoordinatorZdo(reply, permitResponse);
        });
        return;
    }
    case ZigbeeDeviceProfile::MgmtLqiRequest: {
        quint8 startIndex = 0;
        requestStream >> startIndex;
        ZigbeeInterfaceSilabsReply *tableReply = m_controller->readNeighborTable();
        connect(tableReply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, tableReply, startIndex](){
            QByteArray lqiResponse;
            QDataStream lqiStream(&lqiResponse, QIODevice::WriteOnly);
            lqiStream.setByteOrder(QDataStream::LittleEndian);
            if (!tableReply->succeeded()) {
                lqiStream << static_cast<quint8>(ZigbeeDeviceProfile::StatusNotSupported);
                respondCoordinatorZdo(reply, lqiResponse);
                return;
            }

            QList<ZigbeeBridgeControllerSilabs::NeighborEntry> neighbors = m_controller->neighborTable();
            QList<ZigbeeBridgeControllerSilabs::NeighborEntry> records = neighbors.mid(startIndex);
            lqiStream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
            lqiStream << static_cast<quint8>(neighbors.count());
            lqiStream << startIndex;
            lqiStream << static_cast<quint8>(records.count());
            foreach (const ZigbeeBridgeControllerSilabs::NeighborEntry &entry, records) {
                quint8 deviceType = 0x01; // EmberZNet only keeps routers in the neighbor table
                quint8 receiverOnWhenIdle = 0x01;
                ZigbeeNode *node = getZigbeeNode(entry.ieeeAddress);
                if (node && node->nodeDescriptorAvailable()) {
                    deviceType = static_cast<quint8>(node->nodeDescriptor().nodeType);
                    receiverOnWhenIdle = node->macCapabilities().receiverOnWhenIdle ? 0x01 : 0x00;
                }
                quint8 relationship = 0x03; // None of the above
                lqiStream << m_controller->networkConfiguration().extendedPanId;
                lqiStream << entry.ieeeAddress.toUInt64();
                lqiStream << entry.shortAddress;
                lqiStream << static_cast<quint8>((deviceType & 0x03) | ((receiverOnWhenIdle & 0x03) << 2) | ((relationship & 0x07) << 4));
                lqiStream << static_cast<quint8>(0x02); // Permit joining unknown
                lqiStream << static_cast<quint8>(1);    // Depth
                lqiStream << entry.averageLqi;
            }
            respondCoordinatorZdo(reply, lqiResponse);
        });
        return;
    }
    case ZigbeeDeviceProfile::MgmtRoutingTableRequest: {
        quint8 startIndex = 0;
        requestStream >> startIndex;
        ZigbeeInterfaceSilabsReply *tableReply = m_controller->readRouteTable();
        connect(tableReply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, tableReply, startIndex](){
            QByteArray rtgResponse;
            QDataStream rtgStream(&rtgResponse, QIODevice::WriteOnly);
            rtgStream.setByteOrder(QDataStream::LittleEndian);
            if (!tableReply->succeeded()) {
                rtgStream << static_cast<quint8>(ZigbeeDeviceProfile::StatusNotSupported);
                respondCoordinatorZdo(reply, rtgResponse);
                return;
            }

            QList<ZigbeeBridgeControllerSilabs::RouteEntry> routes = m_controller->routeTable();
            QList<ZigbeeBridgeControllerSilabs::RouteEntry> records = routes.mid(startIndex);
            rtgStream << static_cast<quint8>(ZigbeeDeviceProfile::StatusSuccess);
            rtgStream << static_cast<quint8>(routes.count());
            rtgStream << startIndex;
            rtgStream << static_cast<quint8>(records.count());
            foreach (const ZigbeeBridgeControllerSilabs::RouteEntry &entry, records) {
                // EmberZNet: 0 active, 1 being discovered, 3 unused
                quint8 status = entry.status == 0 ? 0x00 : (entry.status == 1 ? 0x01 : 0x03);
                quint8 flags = status;
                if (entry.concentratorType != 0)
                    flags |= 0x10; // many to one
                rtgStream << entry.destination;
                rtgStream << flags;
                rtgStream << entry.nextHop;
            }
            respondCoordinatorZdo(reply, rtgResponse);
        });
        return;
    }
    default:
        stream << static_cast<quint8>(ZigbeeDeviceProfile::StatusNotSupported);
        break;
    }

    respondCoordinatorZdo(reply, response);
}

void ZigbeeNetworkSilabs::respondCoordinatorZdo(ZigbeeNetworkReply *reply, const QByteArray &responsePayload)
{
    const ZigbeeNetworkRequest request = reply->request();
    const SilabsNetworkConfiguration configuration = m_controller->networkConfiguration();
    quint8 transactionSequenceNumber = request.asdu().isEmpty() ? 0 : static_cast<quint8>(request.asdu().at(0));

    Zigbee::ApsdeDataIndication indication;
    indication.destinationAddressMode = Zigbee::DestinationAddressModeShortAddress;
    indication.destinationShortAddress = configuration.shortAddress;
    indication.destinationEndpoint = 0;
    indication.sourceAddressMode = Zigbee::DestinationAddressModeShortAddress;
    indication.sourceShortAddress = configuration.shortAddress;
    indication.sourceIeeeAddress = configuration.ieeeAddress.toUInt64();
    indication.sourceEndpoint = 0;
    indication.profileId = Zigbee::ZigbeeProfileDevice;
    indication.clusterId = request.clusterId() | 0x8000;
    indication.asdu = QByteArray(1, static_cast<char>(transactionSequenceNumber)) + responsePayload;
    indication.lqi = 0xFF;

    // Deliver asynchronously, like a real response from the network
    QPointer<ZigbeeNetworkReply> replyPointer(reply);
    QTimer::singleShot(0, this, [this, replyPointer, indication](){
        if (replyPointer.isNull())
            return;

        finishNetworkReply(replyPointer, ZigbeeNetworkReply::ErrorNoError);
        if (state() == StateRunning)
            handleZigbeeDeviceProfileIndication(indication);
    });
}

QByteArray ZigbeeNetworkSilabs::buildNodeDescriptor() const
{
    QByteArray descriptor;
    QDataStream stream(&descriptor, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << static_cast<quint8>(ZigbeeDeviceProfile::NodeTypeCoordinator); // No complex or user descriptor
    stream << static_cast<quint8>(0x40);   // 2.4 GHz
    stream << static_cast<quint8>(0x8F);   // Alternate PAN coordinator, FFD, mains powered, receiver on when idle, allocate address
    stream << static_cast<quint16>(SILABS_MANUFACTURER_CODE);
    stream << static_cast<quint8>(82);     // Maximum buffer size
    stream << static_cast<quint16>(82);    // Maximum incoming transfer size
    stream << static_cast<quint16>(0x2C41); // Primary trust center, network manager, stack compliance revision 22
    stream << static_cast<quint16>(82);    // Maximum outgoing transfer size
    stream << static_cast<quint8>(0x00);   // Descriptor capabilities
    return descriptor;
}

QByteArray ZigbeeNetworkSilabs::buildSimpleDescriptor(const ZigbeeBridgeControllerSilabs::Endpoint &endpoint) const
{
    QByteArray descriptor;
    QDataStream stream(&descriptor, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << endpoint.endpointId;
    stream << static_cast<quint16>(endpoint.profile);
    stream << endpoint.deviceId;
    stream << static_cast<quint8>(endpoint.deviceVersion & 0x0F);
    stream << static_cast<quint8>(endpoint.inputClusters.count());
    foreach (quint16 clusterId, endpoint.inputClusters) {
        stream << clusterId;
    }
    stream << static_cast<quint8>(endpoint.outputClusters.count());
    foreach (quint16 clusterId, endpoint.outputClusters) {
        stream << clusterId;
    }
    return descriptor;
}
