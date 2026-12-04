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

#include "zigbeebridgecontrollersilabs.h"
#include "loggingcategory.h"
#include "zigbeeutils.h"

#include <QDataStream>
#include <QPointer>

// Energy scan type for startScan
#define EZSP_ENERGY_SCAN 0x00
// Concentrator types for setConcentrator
#define EMBER_HIGH_RAM_CONCENTRATOR 0xFFF9
// EmberZdoConfigurationFlags: APP_RECEIVES_SUPPORTED_ZDO_REQUESTS | APP_HANDLES_UNSUPPORTED_ZDO_REQUESTS
#define EMBER_ZDO_FLAGS 0x03
// sl_zb_sec_man_key_type_t
#define SL_ZB_SEC_MAN_KEY_TYPE_NETWORK 0x01
// EmberKeyType for getKey (EZSP < 13)
#define EMBER_CURRENT_NETWORK_KEY 0x03
// EzspMfgTokenId
#define EZSP_MFG_STRING 0x01
#define EZSP_MFG_BOARD_NAME 0x02

ZigbeeBridgeControllerSilabs::ZigbeeBridgeControllerSilabs(QObject *parent) :
    ZigbeeBridgeController(parent)
{
    m_endpoints = defaultEndpoints();

    m_interface = new ZigbeeInterfaceSilabs(this);
    connect(m_interface, &ZigbeeInterfaceSilabs::availableChanged, this, &ZigbeeBridgeControllerSilabs::onInterfaceAvailableChanged);
    connect(m_interface, &ZigbeeInterfaceSilabs::callbackReceived, this, &ZigbeeBridgeControllerSilabs::onInterfaceCallbackReceived);

    m_permitJoinTimer.setSingleShot(true);
    connect(&m_permitJoinTimer, &QTimer::timeout, this, &ZigbeeBridgeControllerSilabs::onPermitJoinTimeout);
}

ZigbeeBridgeControllerSilabs::~ZigbeeBridgeControllerSilabs()
{
    qDeleteAll(m_stackStatusWaiters);
    m_stackStatusWaiters.clear();
}

ZigbeeBridgeControllerSilabs::ControllerState ZigbeeBridgeControllerSilabs::state() const
{
    return m_controllerState;
}

ZigbeeInterfaceSilabs *ZigbeeBridgeControllerSilabs::interface() const
{
    return m_interface;
}

SilabsNetworkConfiguration ZigbeeBridgeControllerSilabs::networkConfiguration() const
{
    return m_networkConfiguration;
}

QString ZigbeeBridgeControllerSilabs::manufacturerName() const
{
    return m_manufacturerName;
}

QString ZigbeeBridgeControllerSilabs::boardName() const
{
    return m_boardName;
}

QList<ZigbeeBridgeControllerSilabs::Endpoint> ZigbeeBridgeControllerSilabs::endpoints() const
{
    return m_endpoints;
}

void ZigbeeBridgeControllerSilabs::setEndpoints(const QList<Endpoint> &endpoints)
{
    m_endpoints = endpoints;
}

QList<ZigbeeBridgeControllerSilabs::Endpoint> ZigbeeBridgeControllerSilabs::defaultEndpoints()
{
    // Same application endpoints as the other backends. The Green Power endpoint (242) is
    // owned by the EmberZNet Green Power stack on the NCP and must not be added by the host.
    Endpoint homeAutomation;
    homeAutomation.endpointId = 1;
    homeAutomation.profile = Zigbee::ZigbeeProfileHomeAutomation;
    homeAutomation.deviceId = 0x0005; // Configuration tool
    homeAutomation.inputClusters = { 0x0000, 0x0003, 0x0019 }; // Basic, Identify, OTA upgrade
    homeAutomation.outputClusters = { 0x0000, 0x0003, 0x0006, 0x0008, 0x0019, 0x0300 };

    Endpoint lightLink;
    lightLink.endpointId = 12;
    lightLink.profile = Zigbee::ZigbeeProfileLightLink;
    lightLink.deviceId = 0x0005;

    return { homeAutomation, lightLink };
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::init()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdGetEui64, 30000);
    qCDebug(dcZigbeeController()) << "Initializing NCP. EZSP version" << protocolVersion() << "stack" << m_interface->stackVersionString();

    sendStep(composite, Silabs::EzspFrameIdGetEui64, QByteArray(), [=](Ezsp::PayloadReader &reader){
        m_networkConfiguration.ieeeAddress = ZigbeeAddress(reader.readUInt64());
        qCDebug(dcZigbeeController()) << "NCP IEEE address" << m_networkConfiguration.ieeeAddress.toString();

        QByteArray versionPayload(1, static_cast<char>(Silabs::EzspValueIdVersionInfo));
        sendStep(composite, Silabs::EzspFrameIdGetValue, versionPayload, [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            QByteArray value = reader.readLVBytes();
            if (status == Silabs::SlStatusOk && value.length() >= 6) {
                Ezsp::PayloadReader versionReader(value, protocolVersion());
                quint16 build = versionReader.readUInt16();
                quint8 major = versionReader.readUInt8();
                quint8 minor = versionReader.readUInt8();
                quint8 patch = versionReader.readUInt8();
                quint8 special = versionReader.readUInt8();
                setFirmwareVersion(QString("%1.%2.%3.%4 build %5").arg(major).arg(minor).arg(patch).arg(special).arg(build));
            } else {
                setFirmwareVersion(m_interface->stackVersionString());
            }
            qCDebug(dcZigbeeController()) << "NCP firmware version" << firmwareVersion();

            readManufacturingToken(composite, EZSP_MFG_STRING, [=](const QString &manufacturer){
                m_manufacturerName = manufacturer;
                readManufacturingToken(composite, EZSP_MFG_BOARD_NAME, [=](const QString &board){
                    m_boardName = board;
                    qCDebug(dcZigbeeController()) << "NCP manufacturer:" << m_manufacturerName << "board:" << m_boardName;

                    writeConfiguration(composite, configuration(), [=](){

                        // The trust center decides on joins with a bitmask since EZSP 8. Joining itself is
                        // controlled with permitJoining on MAC level.
                        QList<QPair<Silabs::EzspPolicyId, quint8>> policies;
                        policies << qMakePair(Silabs::EzspPolicyIdTrustCenter, static_cast<quint8>(Silabs::EzspDecisionBitmaskAllowJoins | Silabs::EzspDecisionBitmaskAllowUnsecuredRejoins));
                        policies << qMakePair(Silabs::EzspPolicyIdTcKeyRequest, static_cast<quint8>(Silabs::EzspDecisionIdAllowTcKeyRequestsAndSendCurrentKey));
                        policies << qMakePair(Silabs::EzspPolicyIdAppKeyRequest, static_cast<quint8>(Silabs::EzspDecisionIdDenyAppKeyRequests));
                        policies << qMakePair(Silabs::EzspPolicyIdMessageContentsInCallback, static_cast<quint8>(Silabs::EzspDecisionIdMessageTagOnlyInCallback));

                        writePolicies(composite, policies, [=](){
                            registerEndpoints(composite, m_endpoints, [=](){
                                sendStep(composite, Silabs::EzspFrameIdNetworkState, QByteArray(), [=](Ezsp::PayloadReader &reader){
                                    m_networkConfiguration.networkStatus = static_cast<Silabs::EmberNetworkStatus>(reader.readUInt8());
                                    qCDebug(dcZigbeeController()) << "NCP initialized. Network state:" << m_networkConfiguration.networkStatus;
                                    setState(ControllerStateInitialized);
                                    finishComposite(composite, Silabs::EzspStatusSuccess);
                                });
                            });
                        });
                    });
                });
            });
        });
    });

    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::start()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdNetworkInit, 30000);
    qCDebug(dcZigbeeController()) << "Starting network";

    sendStep(composite, Silabs::EzspFrameIdNetworkState, QByteArray(), [=](Ezsp::PayloadReader &reader){
        m_networkConfiguration.networkStatus = static_cast<Silabs::EmberNetworkStatus>(reader.readUInt8());
        if (m_networkConfiguration.networkStatus == Silabs::EmberNetworkStatusJoinedNetwork) {
            qCDebug(dcZigbeeController()) << "The network is already up";
            postStartup(composite);
            return;
        }

        // Register before sending, the callback may arrive right after the response
        bool *networkInitSucceeded = new bool(false);
        waitForStackStatus(Silabs::SlStatusNetworkUp, 15000, [=](bool reached){
            bool initOk = *networkInitSucceeded;
            delete networkInitSucceeded;
            if (!initOk)
                return;

            if (!reached) {
                qCWarning(dcZigbeeController()) << "The network did not come up";
                finishComposite(composite, Silabs::EzspStatusSuccess, Silabs::SlStatusTimeout);
                return;
            }

            postStartup(composite);
        });

        Ezsp::PayloadWriter writer(protocolVersion());
        writer.writeUInt16(0x0000); // EmberNetworkInitBitmask: no options
        sendStep(composite, Silabs::EzspFrameIdNetworkInit, writer.payload(), [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            if (status == Silabs::SlStatusOk) {
                *networkInitSucceeded = true;
                qCDebug(dcZigbeeController()) << "Network init started, waiting for the network to come up";
                return;
            }

            // Release the waiter, it won't be needed
            processStackStatus(0xFFFFFFFF);
            if (status == Silabs::SlStatusNotJoined) {
                qCDebug(dcZigbeeController()) << "The NCP has no network configured";
            } else {
                qCWarning(dcZigbeeController()) << "Network init failed with status" << static_cast<Silabs::SlStatus>(status);
            }
            finishComposite(composite, Silabs::EzspStatusSuccess, status);
        });
    });

    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::commission(const SilabsCommissionParameters &parameters)
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdFormNetwork, 60000);
    qCDebug(dcZigbeeController()) << "Commissioning network. PAN ID" << ZigbeeUtils::convertUint16ToHexString(parameters.panId)
                                  << "extended PAN ID" << ZigbeeAddress(parameters.extendedPanId).toString()
                                  << "channel" << parameters.channel << parameters.channelMask;

    leaveNetworkIfJoined(composite, [=](){
        // Remove link keys from a previous network
        sendStep(composite, Silabs::EzspFrameIdClearKeyTable, QByteArray(), [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            if (status != Silabs::SlStatusOk)
                qCDebug(dcZigbeeController()) << "Clearing the key table returned" << static_cast<Silabs::SlStatus>(status);

            selectChannel(composite, parameters, [=](quint8 channel){
                if (parameters.networkFrameCounter == 0) {
                    formNetwork(composite, parameters, channel);
                    return;
                }

                // Restoring a network: continue with the frame counter of the previous coordinator,
                // otherwise all devices would drop our frames as replayed.
                qCDebug(dcZigbeeController()) << "Restoring network frame counter" << parameters.networkFrameCounter;
                Ezsp::PayloadWriter counterWriter(protocolVersion());
                counterWriter.writeUInt32(parameters.networkFrameCounter);
                Ezsp::PayloadWriter writer(protocolVersion());
                writer.writeUInt8(Silabs::EzspValueIdNwkFrameCounter);
                writer.writeLVBytes(counterWriter.payload());
                sendStep(composite, Silabs::EzspFrameIdSetValue, writer.payload(), [=](Ezsp::PayloadReader &reader){
                    quint32 status = reader.readStatus();
                    if (status != Silabs::SlStatusOk)
                        qCWarning(dcZigbeeController()) << "Could not restore the network frame counter:" << static_cast<Silabs::SlStatus>(status);

                    formNetwork(composite, parameters, channel);
                });
            });
        });
    });

    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::reset()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdResetNode, 30000);
    qCDebug(dcZigbeeController()) << "Resetting NCP";

    // The ASH reset restarts the NCP. Wait for the interface to come back.
    QMetaObject::Connection *connection = new QMetaObject::Connection;
    *connection = connect(m_interface, &ZigbeeInterfaceSilabs::availableChanged, composite, [=](bool available){
        if (!available)
            return;

        disconnect(*connection);
        delete connection;
        finishComposite(composite, Silabs::EzspStatusSuccess);
    });
    connect(composite, &ZigbeeInterfaceSilabsReply::finished, this, [=](){
        if (*connection) {
            disconnect(*connection);
            delete connection;
        }
    });

    m_interface->resetNcp();
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::factoryReset()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdTokenFactoryReset, 30000);
    qCDebug(dcZigbeeController()) << "Factory resetting NCP";

    leaveNetworkIfJoined(composite, [=](){
        sendStep(composite, Silabs::EzspFrameIdClearKeyTable, QByteArray(), [=](Ezsp::PayloadReader &){
            auto finishReset = [=](){
                m_networkConfiguration = SilabsNetworkConfiguration();
                setState(ControllerStateDown);
                finishComposite(composite, Silabs::EzspStatusSuccess);
                // Restart the NCP so the erased tokens are reloaded
                m_interface->resetNcp();
            };

            if (protocolVersion() < 13) {
                finishReset();
                return;
            }

            // Erase all network related tokens, including the outgoing frame counter
            Ezsp::PayloadWriter writer(protocolVersion());
            writer.writeBool(false); // exclude outgoing frame counter
            writer.writeBool(false); // exclude boot counter
            sendStep(composite, Silabs::EzspFrameIdTokenFactoryReset, writer.payload(), [=](Ezsp::PayloadReader &){
                finishReset();
            });
        });
    });

    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::requestPermitJoin(quint8 seconds)
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdPermitJoining, 10000);
    QByteArray payload(1, static_cast<char>(seconds));
    sendStep(composite, Silabs::EzspFrameIdPermitJoining, payload, [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status != Silabs::SlStatusOk) {
            qCWarning(dcZigbeeController()) << "Could not set permit joining" << static_cast<Silabs::SlStatus>(status);
            finishComposite(composite, Silabs::EzspStatusSuccess, status);
            return;
        }

        if (seconds > 0) {
            m_permitJoinTimer.start(seconds * 1000);
        } else {
            m_permitJoinTimer.stop();
        }
        emit permitJoinStateChanged(seconds);
        finishComposite(composite, Silabs::EzspStatusSuccess);
    });
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::addEndpointToGroup(quint8 endpointId, quint16 groupId)
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdSetMulticastTableEntry, 10000);
    Ezsp::PayloadWriter writer(protocolVersion());
    writer.writeUInt8(m_multicastTableIndex);
    writer.writeUInt16(groupId);    // multicastId
    writer.writeUInt8(endpointId);  // endpoint
    writer.writeUInt8(0);           // network index
    sendStep(composite, Silabs::EzspFrameIdSetMulticastTableEntry, writer.payload(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status == Silabs::SlStatusOk)
            m_multicastTableIndex++;

        finishComposite(composite, Silabs::EzspStatusSuccess, status);
    });
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::setRadioPower(qint8 power)
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdSetRadioPower, 10000);
    Ezsp::PayloadWriter writer(protocolVersion());
    writer.writeInt8(power);
    sendStep(composite, Silabs::EzspFrameIdSetRadioPower, writer.payload(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status == Silabs::SlStatusOk)
            m_networkConfiguration.txPower = power;

        finishComposite(composite, Silabs::EzspStatusSuccess, status);
    });
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::readNetworkKeyInfo()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdGetNetworkKeyInfo, 10000);

    if (protocolVersion() >= 13) {
        sendStep(composite, Silabs::EzspFrameIdGetNetworkKeyInfo, QByteArray(), [=](Ezsp::PayloadReader &reader){
            // This frame was introduced with EZSP 13 and always returns a 32 bit sl_status_t
            quint32 status = reader.readUInt32();
            bool keySet = reader.readBool();
            reader.readBool(); // alternate key set
            quint8 sequenceNumber = reader.readUInt8();
            reader.readUInt8(); // alternate key sequence number
            quint32 frameCounter = reader.readUInt32();
            if (status == Silabs::SlStatusOk && reader.ok() && keySet) {
                m_networkConfiguration.networkKeySequenceNumber = sequenceNumber;
                m_networkConfiguration.networkFrameCounter = frameCounter;
            }
            finishComposite(composite, Silabs::EzspStatusSuccess, reader.ok() ? status : static_cast<quint32>(Silabs::SlStatusFail));
        });
        return composite;
    }

    QByteArray payload(1, static_cast<char>(EMBER_CURRENT_NETWORK_KEY));
    sendStep(composite, Silabs::EzspFrameIdGetKey, payload, [=](Ezsp::PayloadReader &reader){
        // EmberStatus, EmberKeyStruct
        quint32 status = reader.readStatus();
        reader.readUInt16();    // bitmask
        reader.readUInt8();     // type
        reader.readBytes(16);   // key
        quint32 outgoingFrameCounter = reader.readUInt32();
        reader.readUInt32();    // incoming frame counter
        quint8 sequenceNumber = reader.readUInt8();
        if (status == Silabs::SlStatusOk && reader.ok()) {
            m_networkConfiguration.networkKeySequenceNumber = sequenceNumber;
            m_networkConfiguration.networkFrameCounter = outgoingFrameCounter;
        }
        finishComposite(composite, Silabs::EzspStatusSuccess, reader.ok() ? status : static_cast<quint32>(Silabs::SlStatusFail));
    });
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::readNeighborTable()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdGetNeighbor, 30000);
    sendStep(composite, Silabs::EzspFrameIdNeighborCount, QByteArray(), [=](Ezsp::PayloadReader &reader){
        quint8 count = reader.readUInt8();
        readNeighborEntry(composite, 0, count, QList<NeighborEntry>());
    });
    return composite;
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::readRouteTable()
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdGetRouteTableEntry, 60000);
    QByteArray payload(1, static_cast<char>(Silabs::EzspConfigIdRouteTableSize));
    sendStep(composite, Silabs::EzspFrameIdGetConfigurationValue, payload, [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        quint16 size = reader.readUInt16();
        if (status != Silabs::SlStatusOk || !reader.ok()) {
            finishComposite(composite, Silabs::EzspStatusSuccess, reader.ok() ? status : static_cast<quint32>(Silabs::SlStatusFail));
            return;
        }
        readRouteEntry(composite, 0, static_cast<quint8>(qMin<quint16>(size, 255)), QList<RouteEntry>());
    });
    return composite;
}

QList<ZigbeeBridgeControllerSilabs::NeighborEntry> ZigbeeBridgeControllerSilabs::neighborTable() const
{
    return m_neighborTable;
}

QList<ZigbeeBridgeControllerSilabs::RouteEntry> ZigbeeBridgeControllerSilabs::routeTable() const
{
    return m_routeTable;
}

void ZigbeeBridgeControllerSilabs::readNeighborEntry(ZigbeeInterfaceSilabsReply *composite, quint8 index, quint8 count, QList<NeighborEntry> entries)
{
    if (index >= count) {
        m_neighborTable = entries;
        finishComposite(composite, Silabs::EzspStatusSuccess);
        return;
    }

    QByteArray payload(1, static_cast<char>(index));
    sendStep(composite, Silabs::EzspFrameIdGetNeighbor, payload, [=](Ezsp::PayloadReader &reader){
        QList<NeighborEntry> updated = entries;
        quint32 status = reader.readStatus();
        NeighborEntry entry;
        entry.shortAddress = reader.readUInt16();
        entry.averageLqi = reader.readUInt8();
        entry.inCost = reader.readUInt8();
        entry.outCost = reader.readUInt8();
        entry.age = reader.readUInt8();
        entry.ieeeAddress = ZigbeeAddress(reader.readUInt64());
        if (status == Silabs::SlStatusOk && reader.ok() && entry.shortAddress != 0xFFFF)
            updated.append(entry);

        readNeighborEntry(composite, index + 1, count, updated);
    });
}

void ZigbeeBridgeControllerSilabs::readRouteEntry(ZigbeeInterfaceSilabsReply *composite, quint8 index, quint8 count, QList<RouteEntry> entries)
{
    if (index >= count) {
        m_routeTable = entries;
        finishComposite(composite, Silabs::EzspStatusSuccess);
        return;
    }

    QByteArray payload(1, static_cast<char>(index));
    sendStep(composite, Silabs::EzspFrameIdGetRouteTableEntry, payload, [=](Ezsp::PayloadReader &reader){
        QList<RouteEntry> updated = entries;
        quint32 status = reader.readStatus();
        RouteEntry entry;
        entry.destination = reader.readUInt16();
        entry.nextHop = reader.readUInt16();
        entry.status = reader.readUInt8();
        entry.age = reader.readUInt8();
        entry.concentratorType = reader.readUInt8();
        entry.routeRecordState = reader.readUInt8();
        // Status 3 is EMBER_ROUTE_UNUSED
        if (status == Silabs::SlStatusOk && reader.ok() && entry.destination != 0xFFFF && entry.status != 3)
            updated.append(entry);

        readRouteEntry(composite, index + 1, count, updated);
    });
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::requestSendRequest(const ZigbeeNetworkRequest &request)
{
    ZigbeeInterfaceSilabsReply *composite = createCompositeReply(Silabs::EzspFrameIdSendUnicast, 15000);

    if (request.destinationAddressMode() == Zigbee::DestinationAddressModeIeeeAddress) {
        // EmberZNet sends to network addresses. Resolve the IEEE address with the NCP address cache.
        Ezsp::PayloadWriter writer(protocolVersion());
        writer.writeUInt64(request.destinationIeeeAddress().toUInt64());
        sendStep(composite, Silabs::EzspFrameIdLookupNodeIdByEui64, writer.payload(), [=](Ezsp::PayloadReader &reader){
            if (protocolVersion() >= 14)
                reader.readStatus();

            quint16 nodeId = reader.readUInt16();
            if (!reader.ok() || nodeId == 0xFFFD || nodeId == 0xFFFF) {
                qCWarning(dcZigbeeController()) << "Could not resolve the network address of" << request.destinationIeeeAddress().toString();
                finishComposite(composite, Silabs::EzspStatusSuccess, Silabs::SlStatusNotFound);
                return;
            }
            sendResolvedRequest(composite, request, nodeId);
        });
        return composite;
    }

    sendResolvedRequest(composite, request, request.destinationShortAddress());
    return composite;
}

void ZigbeeBridgeControllerSilabs::sendResolvedRequest(ZigbeeInterfaceSilabsReply *composite, const ZigbeeNetworkRequest &request, quint16 destination)
{
    Ezsp::ApsFrame apsFrame;
    apsFrame.profileId = request.profileId();
    apsFrame.clusterId = request.clusterId();
    apsFrame.sourceEndpoint = request.sourceEndpoint();
    apsFrame.destinationEndpoint = request.destinationEndpoint();
    apsFrame.options = Silabs::EmberApsOptionEnableRouteDiscovery | Silabs::EmberApsOptionEnableAddressDiscovery;
    if (request.txOptions().testFlag(Zigbee::ZigbeeTxOptionAckTransmission))
        apsFrame.options |= Silabs::EmberApsOptionRetry;

    if (request.txOptions().testFlag(Zigbee::ZigbeeTxOptionSecurityEnabled))
        apsFrame.options |= Silabs::EmberApsOptionEncryption;

    quint8 radius = request.radius();
    Silabs::EzspFrameId frameId;
    QByteArray payload;

    if (request.destinationAddressMode() == Zigbee::DestinationAddressModeGroup) {
        apsFrame.options = Silabs::EmberApsOptionNone;
        apsFrame.groupId = request.destinationShortAddress();
        frameId = Silabs::EzspFrameIdSendMulticast;
        payload = Ezsp::buildSendMulticast(protocolVersion(), apsFrame, radius, 7, request.requestId(), request.asdu());
    } else if (destination >= 0xFFF8) {
        // Broadcasts are never acknowledged on APS level
        apsFrame.options = Silabs::EmberApsOptionNone;
        frameId = Silabs::EzspFrameIdSendBroadcast;
        payload = Ezsp::buildSendBroadcast(protocolVersion(), destination, apsFrame, radius, request.requestId(), request.asdu());
    } else {
        frameId = Silabs::EzspFrameIdSendUnicast;
        payload = Ezsp::buildSendUnicast(protocolVersion(), destination, apsFrame, request.requestId(), request.asdu());
    }

    qCDebug(dcZigbeeController()) << "Sending" << frameId << "to" << ZigbeeUtils::convertUint16ToHexString(destination) << apsFrame << "request id" << request.requestId();

    sendStep(composite, frameId, payload, [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        quint8 apsSequence = reader.readUInt8();
        if (status != Silabs::SlStatusOk) {
            qCWarning(dcZigbeeController()) << "The NCP did not accept the request" << request.requestId() << static_cast<Silabs::SlStatus>(status);
        } else {
            qCDebug(dcZigbeeController()) << "Request" << request.requestId() << "queued by the NCP, APS sequence" << apsSequence;
        }
        finishComposite(composite, Silabs::EzspStatusSuccess, status);
    });
}

bool ZigbeeBridgeControllerSilabs::enable(const QString &serialPort, qint32 baudrate, bool hardwareFlowControl)
{
    setSerialPortConfiguration(serialPort, baudrate, hardwareFlowControl);
    if (m_updateRunning) {
        qCWarning(dcZigbeeController()) << "Cannot enable the controller while a firmware update is running";
        return false;
    }
    return m_interface->enable(serialPort, baudrate, hardwareFlowControl);
}

void ZigbeeBridgeControllerSilabs::setSerialPortConfiguration(const QString &serialPort, qint32 baudrate, bool hardwareFlowControl)
{
    m_serialPort = serialPort;
    m_baudrate = baudrate;
    m_hardwareFlowControl = hardwareFlowControl;
}

bool ZigbeeBridgeControllerSilabs::updateAvailable(const QString &currentVersion)
{
    if (!m_firmwareUpdateHandler)
        return false;

    if (!m_flashedFirmwareVersion.isEmpty() && m_flashedFirmwareVersion == m_firmwareUpdateHandler->availableFirmwareVersion()) {
        // Already flashed in this session, the image reports a different version than configured
        return false;
    }

    return m_firmwareUpdateHandler->updateAvailable(currentVersion);
}

QString ZigbeeBridgeControllerSilabs::updateFirmwareVersion() const
{
    if (!m_firmwareUpdateHandler)
        return QString();

    return m_firmwareUpdateHandler->availableFirmwareVersion();
}

void ZigbeeBridgeControllerSilabs::startFirmwareUpdate()
{
    if (!m_firmwareUpdateHandler || m_updateRunning)
        return;

    qCDebug(dcZigbeeController()) << "Starting firmware update to" << m_firmwareUpdateHandler->availableFirmwareVersion();
    m_initialFlash = false;
    m_updateRunning = true;
    emit updateRunningChanged(m_updateRunning);

    if (!m_interface->available()) {
        qCDebug(dcZigbeeController()) << "The NCP is not reachable, assuming it is waiting in the bootloader";
        m_interface->disable();
        runBootloader();
        return;
    }

    // Restart the NCP into the standalone bootloader. The status stays an EmberStatus on all versions.
    qCDebug(dcZigbeeController()) << "Launching the standalone bootloader on the NCP";
    QByteArray payload(1, static_cast<char>(0x01)); // STANDALONE_BOOTLOADER_NORMAL_MODE
    ZigbeeInterfaceSilabsReply *reply = m_interface->sendCommand(Silabs::EzspFrameIdLaunchStandaloneBootloader, payload, 3000);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply](){
        if (reply->succeeded() && !reply->responsePayload().isEmpty() && reply->responsePayload().at(0) != 0) {
            qCWarning(dcZigbeeController()) << "The NCP refused to launch the bootloader, status" << static_cast<quint8>(reply->responsePayload().at(0));
        }
        setState(ControllerStateDown);
        m_interface->disable();
        // Give the NCP time to restart into the bootloader
        QTimer::singleShot(2000, this, &ZigbeeBridgeControllerSilabs::runBootloader);
    });
}

void ZigbeeBridgeControllerSilabs::startFactoryResetUpdate()
{
    if (!m_firmwareUpdateHandler || m_updateRunning)
        return;

    qCDebug(dcZigbeeController()) << "Starting initial firmware flash with" << m_firmwareUpdateHandler->availableFirmwareVersion();
    m_initialFlash = true;
    m_updateRunning = true;
    emit updateRunningChanged(m_updateRunning);
    setState(ControllerStateDown);
    m_interface->disable();
    runBootloader();
}

void ZigbeeBridgeControllerSilabs::initializeUpdateProvider()
{
    if (m_firmwareUpdateHandler) {
        m_firmwareUpdateHandler->deleteLater();
        m_firmwareUpdateHandler = nullptr;
    }

    QFileInfo configurationFileInfo(m_settingsDirectory.absolutePath() + QDir::separator() + "zigbee-update-provider-silabs.conf");
    if (!configurationFileInfo.exists()) {
        qCDebug(dcZigbeeController()) << "No firmware update provider configured for this controller.";
        if (m_canUpdate) {
            m_canUpdate = false;
            emit canUpdateChanged(m_canUpdate);
        }
        return;
    }

    m_firmwareUpdateHandler = new FirmwareUpdateHandlerSilabs(configurationFileInfo, this);
    if (!m_firmwareUpdateHandler->isValid()) {
        qCWarning(dcZigbeeController()) << "The firmware update provider is not valid. The firmware update is not available for this controller.";
        m_firmwareUpdateHandler->deleteLater();
        m_firmwareUpdateHandler = nullptr;
        return;
    }

    m_initiallyFlashed = m_firmwareUpdateHandler->initiallyFlashed();
    if (!m_bootloader) {
        m_bootloader = new GeckoBootloader(this);
        connect(m_bootloader, &GeckoBootloader::progressChanged, this, &ZigbeeBridgeControllerSilabs::firmwareUpdateProgressChanged);
        connect(m_bootloader, &GeckoBootloader::finished, this, &ZigbeeBridgeControllerSilabs::finishFirmwareUpdate);
    }

    m_canUpdate = true;
    emit canUpdateChanged(m_canUpdate);
}

void ZigbeeBridgeControllerSilabs::runBootloader()
{
    if (!m_firmwareUpdateHandler) {
        finishFirmwareUpdate(false, "No firmware update provider");
        return;
    }

    QByteArray firmware = m_firmwareUpdateHandler->readFirmware();
    if (!m_bootloader->flash(m_serialPort, m_firmwareUpdateHandler->bootloaderBaudrate(), firmware)) {
        finishFirmwareUpdate(false, "Could not start the firmware upload");
    }
}

void ZigbeeBridgeControllerSilabs::finishFirmwareUpdate(bool success, const QString &errorString)
{
    if (success) {
        qCDebug(dcZigbeeController()) << "Firmware update finished successfully";
        m_flashedFirmwareVersion = m_firmwareUpdateHandler ? m_firmwareUpdateHandler->availableFirmwareVersion() : QString();
        if (m_initialFlash && m_firmwareUpdateHandler) {
            m_firmwareUpdateHandler->setInitiallyFlashed(true);
            m_initiallyFlashed = true;
        }
    } else {
        qCWarning(dcZigbeeController()) << "Firmware update failed:" << errorString;
        // Don't retry the initial flash on every start
        if (m_initialFlash && m_firmwareUpdateHandler) {
            m_firmwareUpdateHandler->setInitiallyFlashed(true);
            m_initiallyFlashed = true;
        }
        m_flashedFirmwareVersion = m_firmwareUpdateHandler ? m_firmwareUpdateHandler->availableFirmwareVersion() : QString();
    }

    m_initialFlash = false;
    m_updateRunning = false;
    emit updateRunningChanged(m_updateRunning);

    // Reconnect to the (new) application firmware once it booted
    QTimer::singleShot(2000, this, [this](){
        if (!m_updateRunning && !m_serialPort.isEmpty()) {
            m_interface->enable(m_serialPort, m_baudrate, m_hardwareFlowControl);
        }
    });
}

void ZigbeeBridgeControllerSilabs::disable()
{
    m_interface->disable();
}

void ZigbeeBridgeControllerSilabs::onInterfaceAvailableChanged(bool available)
{
    qCDebug(dcZigbeeController()) << "Interface available changed" << available;
    if (!available) {
        m_permitJoinTimer.stop();
        // Fail anybody waiting for a stack status
        foreach (StackStatusWaiter *waiter, m_stackStatusWaiters) {
            waiter->timer->stop();
        }
        QList<StackStatusWaiter*> waiters = m_stackStatusWaiters;
        m_stackStatusWaiters.clear();
        foreach (StackStatusWaiter *waiter, waiters) {
            waiter->handler(false);
            delete waiter->timer;
            delete waiter;
        }
        m_multicastTableIndex = 0;
        setState(ControllerStateDown);
    }

    setAvailable(available);
}

void ZigbeeBridgeControllerSilabs::onInterfaceCallbackReceived(Silabs::EzspFrameId frameId, const QByteArray &payload)
{
    switch (frameId) {
    case Silabs::EzspFrameIdStackStatusHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint32 status = reader.readStatus();
        qCDebug(dcZigbeeController()) << "Stack status changed:" << static_cast<Silabs::SlStatus>(status);
        processStackStatus(status);
        break;
    }
    case Silabs::EzspFrameIdIncomingMessageHandler:
        handleIncomingMessage(payload);
        break;
    case Silabs::EzspFrameIdMessageSentHandler:
        handleMessageSent(payload);
        break;
    case Silabs::EzspFrameIdTrustCenterJoinHandler:
        handleTrustCenterJoin(payload);
        break;
    case Silabs::EzspFrameIdChildJoinHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint8 index = reader.readUInt8();
        bool joining = reader.readBool();
        quint16 childId = reader.readUInt16();
        ZigbeeAddress childEui64(reader.readUInt64());
        quint8 childType = reader.readUInt8();
        qCDebug(dcZigbeeController()) << "Child" << (joining ? "joined:" : "left:") << ZigbeeUtils::convertUint16ToHexString(childId)
                                      << childEui64.toString() << static_cast<Silabs::EmberNodeType>(childType) << "index" << index;
        break;
    }
    case Silabs::EzspFrameIdEnergyScanResultHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint8 channel = reader.readUInt8();
        qint8 maxRssi = reader.readInt8();
        qCDebug(dcZigbeeController()) << "Energy scan result: channel" << channel << "max RSSI" << maxRssi << "dBm";
        m_energyScanResults.insert(channel, maxRssi);
        break;
    }
    case Silabs::EzspFrameIdScanCompleteHandler: {
        qCDebug(dcZigbeeController()) << "Scan complete";
        if (m_scanCompleteHandler) {
            std::function<void()> handler = m_scanCompleteHandler;
            m_scanCompleteHandler = nullptr;
            handler();
        }
        break;
    }
    case Silabs::EzspFrameIdIncomingRouteRecordHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint16 source = reader.readUInt16();
        reader.readUInt64();
        reader.readUInt8();
        reader.readInt8();
        quint8 relayCount = reader.readUInt8();
        qCDebug(dcZigbeeControllerDebug()) << "Route record from" << ZigbeeUtils::convertUint16ToHexString(source) << "relays:" << relayCount;
        break;
    }
    case Silabs::EzspFrameIdIncomingRouteErrorHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint32 status = reader.readStatus();
        quint16 target = reader.readUInt16();
        qCDebug(dcZigbeeController()) << "Route error for" << ZigbeeUtils::convertUint16ToHexString(target) << static_cast<Silabs::SlStatus>(status);
        break;
    }
    case Silabs::EzspFrameIdIncomingNetworkStatusHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        quint8 errorCode = reader.readUInt8();
        quint16 target = reader.readUInt16();
        qCDebug(dcZigbeeController()) << "Network status" << ZigbeeUtils::convertUint16ToHexString(target) << "error code" << errorCode;
        break;
    }
    case Silabs::EzspFrameIdIdConflictHandler: {
        Ezsp::PayloadReader reader(payload, protocolVersion());
        qCWarning(dcZigbeeController()) << "Network address conflict detected for" << ZigbeeUtils::convertUint16ToHexString(reader.readUInt16());
        break;
    }
    case Silabs::EzspFrameIdIncomingManyToOneRouteRequestHandler:
    case Silabs::EzspFrameIdIncomingSenderEui64Handler:
    case Silabs::EzspFrameIdCounterRolloverHandler:
        qCDebug(dcZigbeeControllerDebug()) << "Callback" << frameId << payload.toHex();
        break;
    default:
        qCDebug(dcZigbeeController()) << "Unhandled callback" << frameId << payload.toHex();
        break;
    }
}

void ZigbeeBridgeControllerSilabs::onPermitJoinTimeout()
{
    emit permitJoinStateChanged(0);
}

quint8 ZigbeeBridgeControllerSilabs::protocolVersion() const
{
    return m_interface->protocolVersion();
}

void ZigbeeBridgeControllerSilabs::setState(ControllerState state)
{
    if (m_controllerState == state)
        return;

    qCDebug(dcZigbeeController()) << "Controller state changed" << state;
    m_controllerState = state;
    emit controllerStateChanged(m_controllerState);
}

ZigbeeInterfaceSilabsReply *ZigbeeBridgeControllerSilabs::createCompositeReply(Silabs::EzspFrameId frameId, int timeout)
{
    ZigbeeInterfaceSilabsReply *composite = new ZigbeeInterfaceSilabsReply(frameId, QByteArray(), this, timeout);
    composite->startTimer();
    return composite;
}

void ZigbeeBridgeControllerSilabs::finishComposite(ZigbeeInterfaceSilabsReply *composite, Silabs::EzspStatus status, quint32 commandStatus)
{
    composite->finishWithCommandStatus(status, commandStatus);
}

void ZigbeeBridgeControllerSilabs::sendStep(ZigbeeInterfaceSilabsReply *composite, Silabs::EzspFrameId frameId, const QByteArray &payload, ResponseHandler handler, int timeout)
{
    QPointer<ZigbeeInterfaceSilabsReply> compositePointer(composite);
    if (composite->m_finished)
        return;

    ZigbeeInterfaceSilabsReply *reply = m_interface->sendCommand(frameId, payload, timeout);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [=](){
        if (compositePointer.isNull() || compositePointer->m_finished) {
            // The operation timed out or has been aborted in the meantime
            return;
        }

        if (reply->status() != Silabs::EzspStatusSuccess) {
            qCWarning(dcZigbeeController()) << "Command" << frameId << "failed:" << reply->status();
            finishComposite(compositePointer, reply->status());
            return;
        }

        Ezsp::PayloadReader reader(reply->responsePayload(), protocolVersion());
        handler(reader);
    });
}

void ZigbeeBridgeControllerSilabs::waitForStackStatus(quint32 slStatus, int timeout, StackStatusHandler handler)
{
    StackStatusWaiter *waiter = new StackStatusWaiter;
    waiter->status = slStatus;
    waiter->handler = handler;
    waiter->timer = new QTimer();
    waiter->timer->setSingleShot(true);
    connect(waiter->timer, &QTimer::timeout, this, [this, waiter](){
        if (!m_stackStatusWaiters.removeOne(waiter))
            return;

        waiter->handler(false);
        waiter->timer->deleteLater();
        delete waiter;
    });
    m_stackStatusWaiters.append(waiter);
    waiter->timer->start(timeout);
}

void ZigbeeBridgeControllerSilabs::processStackStatus(quint32 slStatus)
{
    // 0xFFFFFFFF is used internally to cancel all waiters
    QList<StackStatusWaiter*> matching;
    foreach (StackStatusWaiter *waiter, m_stackStatusWaiters) {
        if (waiter->status == slStatus || slStatus == 0xFFFFFFFF)
            matching.append(waiter);
    }

    foreach (StackStatusWaiter *waiter, matching) {
        m_stackStatusWaiters.removeOne(waiter);
        waiter->timer->stop();
        waiter->handler(slStatus != 0xFFFFFFFF);
        waiter->timer->deleteLater();
        delete waiter;
    }

    if (slStatus == 0xFFFFFFFF)
        return;

    switch (slStatus) {
    case Silabs::SlStatusNetworkUp:
        m_networkConfiguration.networkStatus = Silabs::EmberNetworkStatusJoinedNetwork;
        break;
    case Silabs::SlStatusNetworkDown:
        m_networkConfiguration.networkStatus = Silabs::EmberNetworkStatusNoNetwork;
        if (m_controllerState == ControllerStateRunning) {
            qCWarning(dcZigbeeController()) << "The network went down";
            m_permitJoinTimer.stop();
            emit permitJoinStateChanged(0);
            setState(ControllerStateInitialized);
        }
        break;
    case Silabs::SlStatusZigbeeNetworkOpened:
        qCDebug(dcZigbeeController()) << "Network opened for joining";
        break;
    case Silabs::SlStatusZigbeeNetworkClosed:
        qCDebug(dcZigbeeController()) << "Network closed for joining";
        if (m_permitJoinTimer.isActive()) {
            m_permitJoinTimer.stop();
            emit permitJoinStateChanged(0);
        }
        break;
    default:
        break;
    }
}

QList<ZigbeeBridgeControllerSilabs::ConfigValue> ZigbeeBridgeControllerSilabs::configuration() const
{
    // Values that are marked as minimum are only raised, never lowered, since the firmware
    // may have been built with larger tables already.
    QList<ConfigValue> values;
    values << ConfigValue { Silabs::EzspConfigIdIndirectTransmissionTimeout, 7680, false };
    values << ConfigValue { Silabs::EzspConfigIdStackProfile, 2, false };
    values << ConfigValue { Silabs::EzspConfigIdSecurityLevel, 5, false };
    values << ConfigValue { Silabs::EzspConfigIdSupportedNetworks, 1, true };
    values << ConfigValue { Silabs::EzspConfigIdMulticastTableSize, 16, true };
    values << ConfigValue { Silabs::EzspConfigIdTrustCenterAddressCacheSize, 2, true };
    values << ConfigValue { Silabs::EzspConfigIdAddressTableSize, 16, true };
    values << ConfigValue { Silabs::EzspConfigIdPanIdConflictReportThreshold, 2, false };
    values << ConfigValue { Silabs::EzspConfigIdKeyTableSize, 4, true };
    values << ConfigValue { Silabs::EzspConfigIdMaxEndDeviceChildren, 32, true };
    values << ConfigValue { Silabs::EzspConfigIdApplicationZdoFlags, EMBER_ZDO_FLAGS, false };
    // Source routing: the NCP keeps the routes itself (high RAM concentrator)
    values << ConfigValue { Silabs::EzspConfigIdSourceRouteTableSize, 200, true };
    // Must be set last: all remaining RAM goes to packet buffers
    values << ConfigValue { Silabs::EzspConfigIdPacketBufferCount, 0xFF, false };
    return values;
}

void ZigbeeBridgeControllerSilabs::writeConfiguration(ZigbeeInterfaceSilabsReply *composite, QList<ConfigValue> values, std::function<void()> done)
{
    if (values.isEmpty()) {
        done();
        return;
    }

    ConfigValue configValue = values.takeFirst();

    auto writeValue = [=](){
        Ezsp::PayloadWriter writer(protocolVersion());
        writer.writeUInt8(configValue.configId);
        writer.writeUInt16(configValue.value);
        sendStep(composite, Silabs::EzspFrameIdSetConfigurationValue, writer.payload(), [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            if (status != Silabs::SlStatusOk) {
                // Not fatal, the firmware may not allow changing some values
                qCDebug(dcZigbeeController()) << "Could not set" << configValue.configId << "to" << configValue.value << "status" << status;
            }
            writeConfiguration(composite, values, done);
        });
    };

    if (!configValue.minimum) {
        writeValue();
        return;
    }

    QByteArray payload(1, static_cast<char>(configValue.configId));
    sendStep(composite, Silabs::EzspFrameIdGetConfigurationValue, payload, [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        quint16 current = reader.readUInt16();
        if (status == Silabs::SlStatusOk && current >= configValue.value) {
            qCDebug(dcZigbeeControllerDebug()) << configValue.configId << "is already" << current;
            writeConfiguration(composite, values, done);
            return;
        }
        writeValue();
    });
}

void ZigbeeBridgeControllerSilabs::writePolicies(ZigbeeInterfaceSilabsReply *composite, QList<QPair<Silabs::EzspPolicyId, quint8>> policies, std::function<void()> done)
{
    if (policies.isEmpty()) {
        done();
        return;
    }

    QPair<Silabs::EzspPolicyId, quint8> policy = policies.takeFirst();
    Ezsp::PayloadWriter writer(protocolVersion());
    writer.writeUInt8(policy.first);
    writer.writeUInt8(policy.second);
    sendStep(composite, Silabs::EzspFrameIdSetPolicy, writer.payload(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status != Silabs::SlStatusOk)
            qCWarning(dcZigbeeController()) << "Could not set policy" << policy.first << "to" << policy.second << "status" << status;

        writePolicies(composite, policies, done);
    });
}

void ZigbeeBridgeControllerSilabs::registerEndpoints(ZigbeeInterfaceSilabsReply *composite, QList<Endpoint> endpoints, std::function<void()> done)
{
    if (endpoints.isEmpty()) {
        done();
        return;
    }

    Endpoint endpoint = endpoints.takeFirst();
    QByteArray payload = Ezsp::buildAddEndpoint(protocolVersion(), endpoint.endpointId, endpoint.profile, endpoint.deviceId,
                                                endpoint.deviceVersion, endpoint.inputClusters, endpoint.outputClusters);
    sendStep(composite, Silabs::EzspFrameIdAddEndpoint, payload, [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status != Silabs::SlStatusOk) {
            // Happens if the endpoint already exists (e.g. after a host restart without NCP reset)
            qCDebug(dcZigbeeController()) << "Could not add endpoint" << endpoint.endpointId << "status" << status;
        } else {
            qCDebug(dcZigbeeController()) << "Registered endpoint" << endpoint.endpointId << endpoint.profile;
        }
        registerEndpoints(composite, endpoints, done);
    });
}

void ZigbeeBridgeControllerSilabs::readManufacturingToken(ZigbeeInterfaceSilabsReply *composite, quint8 tokenId, std::function<void (const QString &)> done)
{
    ZigbeeInterfaceSilabsReply *reply = m_interface->sendCommand(Silabs::EzspFrameIdGetMfgToken, QByteArray(1, static_cast<char>(tokenId)));
    QPointer<ZigbeeInterfaceSilabsReply> compositePointer(composite);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [=](){
        if (compositePointer.isNull() || compositePointer->m_finished)
            return;

        QString value;
        if (reply->status() == Silabs::EzspStatusSuccess) {
            Ezsp::PayloadReader reader(reply->responsePayload(), protocolVersion());
            QByteArray data = reader.readLVBytes();
            // Tokens are fixed length and padded with 0xFF or 0x00
            while (!data.isEmpty() && (static_cast<quint8>(data.at(data.length() - 1)) == 0xFF || data.at(data.length() - 1) == 0x00))
                data.chop(1);

            value = QString::fromUtf8(data);
        }
        // Optional information, ignore errors
        done(value);
    });
}

void ZigbeeBridgeControllerSilabs::postStartup(ZigbeeInterfaceSilabsReply *composite)
{
    sendStep(composite, Silabs::EzspFrameIdGetNetworkParameters, QByteArray(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        Silabs::EmberNodeType nodeType = static_cast<Silabs::EmberNodeType>(reader.readUInt8());
        Ezsp::NetworkParameters parameters = Ezsp::readNetworkParameters(reader);
        if (status != Silabs::SlStatusOk || !reader.ok()) {
            qCWarning(dcZigbeeController()) << "Could not read network parameters" << static_cast<Silabs::SlStatus>(status);
            finishComposite(composite, Silabs::EzspStatusSuccess, status != Silabs::SlStatusOk ? status : static_cast<quint32>(Silabs::SlStatusFail));
            return;
        }

        qCDebug(dcZigbeeController()) << "Network parameters:" << nodeType << parameters;
        if (nodeType != Silabs::EmberNodeTypeCoordinator)
            qCWarning(dcZigbeeController()) << "The NCP is not the coordinator of its network but" << nodeType;

        m_networkConfiguration.nodeType = nodeType;
        m_networkConfiguration.panId = parameters.panId;
        m_networkConfiguration.extendedPanId = parameters.extendedPanId;
        m_networkConfiguration.currentChannel = parameters.radioChannel;
        m_networkConfiguration.channelMask = ZigbeeChannelMask(parameters.channels);
        m_networkConfiguration.nwkUpdateId = parameters.nwkUpdateId;
        m_networkConfiguration.txPower = parameters.radioTxPower;

        sendStep(composite, Silabs::EzspFrameIdGetNodeId, QByteArray(), [=](Ezsp::PayloadReader &reader){
            m_networkConfiguration.shortAddress = reader.readUInt16();

            // Many-to-one routing: the coordinator acts as high RAM concentrator, routers send
            // route records and the NCP keeps the source routes in its own table.
            Ezsp::PayloadWriter writer(protocolVersion());
            writer.writeBool(true);
            writer.writeUInt16(EMBER_HIGH_RAM_CONCENTRATOR);
            writer.writeUInt16(10); // min time between MTORRs (s)
            writer.writeUInt16(60); // max time between MTORRs (s)
            writer.writeUInt8(3);   // route error threshold
            writer.writeUInt8(1);   // delivery failure threshold
            writer.writeUInt8(0);   // max hops (0 = use the max hops of the stack)
            sendStep(composite, Silabs::EzspFrameIdSetConcentrator, writer.payload(), [=](Ezsp::PayloadReader &reader){
                quint32 status = reader.readStatus();
                if (status != Silabs::SlStatusOk)
                    qCWarning(dcZigbeeController()) << "Could not enable the concentrator" << static_cast<Silabs::SlStatus>(status);

                // Reschedule route discovery (1 = reschedule), returns the remaining time
                sendStep(composite, Silabs::EzspFrameIdSetSourceRouteDiscoveryMode, QByteArray(1, 0x01), [=](Ezsp::PayloadReader &){

                    ZigbeeInterfaceSilabsReply *keyInfoReply = readNetworkKeyInfo();
                    connect(keyInfoReply, &ZigbeeInterfaceSilabsReply::finished, this, [=](){
                        if (!keyInfoReply->succeeded())
                            qCDebug(dcZigbeeController()) << "Could not read network key info" << keyInfoReply->status() << keyInfoReply->commandStatus();

                        if (composite->m_finished)
                            return;

                        qCDebug(dcZigbeeController()) << "Network running" << m_networkConfiguration;
                        emit networkConfigurationChanged(m_networkConfiguration);
                        setState(ControllerStateRunning);
                        finishComposite(composite, Silabs::EzspStatusSuccess);
                    });
                });
            });
        });
    });
}

void ZigbeeBridgeControllerSilabs::leaveNetworkIfJoined(ZigbeeInterfaceSilabsReply *composite, std::function<void()> done)
{
    sendStep(composite, Silabs::EzspFrameIdNetworkState, QByteArray(), [=](Ezsp::PayloadReader &reader){
        Silabs::EmberNetworkStatus networkStatus = static_cast<Silabs::EmberNetworkStatus>(reader.readUInt8());
        if (networkStatus == Silabs::EmberNetworkStatusNoNetwork) {
            done();
            return;
        }

        qCDebug(dcZigbeeController()) << "Leaving the current network first" << networkStatus;
        bool *leaveStarted = new bool(false);
        waitForStackStatus(Silabs::SlStatusNetworkDown, 10000, [=](bool reached){
            bool started = *leaveStarted;
            delete leaveStarted;
            if (!started)
                return;

            if (!reached)
                qCWarning(dcZigbeeController()) << "The network did not go down after leaving, continuing anyway";

            m_networkConfiguration.networkStatus = Silabs::EmberNetworkStatusNoNetwork;
            done();
        });

        QByteArray payload;
        if (protocolVersion() >= 14)
            payload.append(static_cast<char>(0x00)); // sl_zigbee_leave_network_option_t: no option

        sendStep(composite, Silabs::EzspFrameIdLeaveNetwork, payload, [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            if (status == Silabs::SlStatusOk) {
                *leaveStarted = true;
                return;
            }

            qCWarning(dcZigbeeController()) << "Leave network failed" << static_cast<Silabs::SlStatus>(status) << ", continuing anyway";
            processStackStatus(0xFFFFFFFF);
            done();
        });
    });
}

void ZigbeeBridgeControllerSilabs::selectChannel(ZigbeeInterfaceSilabsReply *composite, const SilabsCommissionParameters &parameters, std::function<void (quint8)> done)
{
    if (parameters.channel >= 11 && parameters.channel <= 26) {
        done(parameters.channel);
        return;
    }

    quint32 mask = parameters.channelMask.toUInt32() & ZigbeeChannelMask::ChannelConfigurationAllChannels;
    if (mask == 0)
        mask = ZigbeeChannelMask::ChannelConfigurationAllChannels;

    // Prefer the channels recommended for ZLL compatibility and least WiFi overlap
    QList<quint8> preferred = { 15, 20, 25, 11 };
    auto fallback = [=](){
        foreach (quint8 channel, preferred) {
            if (mask & (1 << channel))
                return channel;
        }
        for (quint8 channel = 11; channel <= 26; channel++) {
            if (mask & (1 << channel))
                return channel;
        }
        return static_cast<quint8>(15);
    };

    qCDebug(dcZigbeeController()) << "Running energy scan to select a channel. Mask:" << ZigbeeChannelMask(mask);
    m_energyScanResults.clear();

    QPointer<ZigbeeInterfaceSilabsReply> compositePointer(composite);
    QTimer *scanTimeout = new QTimer(this);
    scanTimeout->setSingleShot(true);

    auto evaluate = [=](){
        scanTimeout->stop();
        scanTimeout->deleteLater();
        m_scanCompleteHandler = nullptr;
        if (compositePointer.isNull() || compositePointer->m_finished)
            return;

        if (m_energyScanResults.isEmpty()) {
            quint8 channel = fallback();
            qCWarning(dcZigbeeController()) << "No energy scan results, using channel" << channel;
            done(channel);
            return;
        }

        // Pick the quietest channel, prefer the preferred channels on a tie (within 3 dB)
        quint8 best = 0;
        qint8 bestRssi = 127;
        for (quint8 channel = 11; channel <= 26; channel++) {
            if (!m_energyScanResults.contains(channel) || !(mask & (1 << channel)))
                continue;

            qint8 rssi = m_energyScanResults.value(channel);
            qint8 adjusted = preferred.contains(channel) ? rssi - 3 : rssi;
            if (adjusted < bestRssi) {
                bestRssi = adjusted;
                best = channel;
            }
        }

        if (best == 0)
            best = fallback();

        qCDebug(dcZigbeeController()) << "Selected channel" << best;
        done(best);
    };

    connect(scanTimeout, &QTimer::timeout, this, [=](){
        qCWarning(dcZigbeeController()) << "The energy scan did not complete in time";
        evaluate();
    });

    m_scanCompleteHandler = evaluate;
    scanTimeout->start(15000);

    Ezsp::PayloadWriter writer(protocolVersion());
    writer.writeUInt8(EZSP_ENERGY_SCAN);
    writer.writeUInt32(mask);
    writer.writeUInt8(3); // scan duration exponent: ~ 61 ms per channel
    sendStep(composite, Silabs::EzspFrameIdStartScan, writer.payload(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status != Silabs::SlStatusOk) {
            qCWarning(dcZigbeeController()) << "Could not start energy scan" << static_cast<Silabs::SlStatus>(status);
            evaluate();
        }
    });
}

void ZigbeeBridgeControllerSilabs::formNetwork(ZigbeeInterfaceSilabsReply *composite, const SilabsCommissionParameters &parameters, quint8 channel)
{
    Ezsp::InitialSecurityState securityState;
    securityState.bitmask = Silabs::EmberInitialSecurityTrustCenterGlobalLinkKey
            | Silabs::EmberInitialSecurityHavePreconfiguredKey
            | Silabs::EmberInitialSecurityHaveNetworkKey
            | Silabs::EmberInitialSecurityRequireEncryptedKey;
    if (parameters.networkFrameCounter > 0)
        securityState.bitmask |= Silabs::EmberInitialSecurityNoFrameCounterReset;

    securityState.preconfiguredKey = parameters.trustCenterLinkKey.toByteArray();
    securityState.networkKey = parameters.networkKey.toByteArray();
    securityState.networkKeySequenceNumber = 0;

    Ezsp::PayloadWriter securityWriter(protocolVersion());
    Ezsp::writeInitialSecurityState(securityWriter, securityState);
    sendStep(composite, Silabs::EzspFrameIdSetInitialSecurityState, securityWriter.payload(), [=](Ezsp::PayloadReader &reader){
        quint32 status = reader.readStatus();
        if (status != Silabs::SlStatusOk) {
            qCWarning(dcZigbeeController()) << "Could not set the initial security state" << static_cast<Silabs::SlStatus>(status);
            finishComposite(composite, Silabs::EzspStatusSuccess, status);
            return;
        }

        Ezsp::NetworkParameters networkParameters;
        networkParameters.extendedPanId = parameters.extendedPanId;
        networkParameters.panId = parameters.panId;
        networkParameters.radioTxPower = parameters.txPower;
        networkParameters.radioChannel = channel;
        networkParameters.joinMethod = 0; // MAC association
        networkParameters.nwkManagerId = 0x0000;
        networkParameters.nwkUpdateId = 0;
        networkParameters.channels = (1 << channel);

        bool *formStarted = new bool(false);
        waitForStackStatus(Silabs::SlStatusNetworkUp, 20000, [=](bool reached){
            bool started = *formStarted;
            delete formStarted;
            if (!started)
                return;

            if (!reached) {
                qCWarning(dcZigbeeController()) << "The network did not come up after forming";
                finishComposite(composite, Silabs::EzspStatusSuccess, Silabs::SlStatusTimeout);
                return;
            }

            qCDebug(dcZigbeeController()) << "Network formed successfully";
            postStartup(composite);
        });

        Ezsp::PayloadWriter writer(protocolVersion());
        Ezsp::writeNetworkParameters(writer, networkParameters);
        qCDebug(dcZigbeeController()) << "Forming network" << networkParameters;
        sendStep(composite, Silabs::EzspFrameIdFormNetwork, writer.payload(), [=](Ezsp::PayloadReader &reader){
            quint32 status = reader.readStatus();
            if (status == Silabs::SlStatusOk) {
                *formStarted = true;
                return;
            }

            qCWarning(dcZigbeeController()) << "Could not form network" << static_cast<Silabs::SlStatus>(status);
            processStackStatus(0xFFFFFFFF);
            finishComposite(composite, Silabs::EzspStatusSuccess, status);
        });
    });
}

void ZigbeeBridgeControllerSilabs::handleIncomingMessage(const QByteArray &payload)
{
    Ezsp::IncomingMessage message;
    if (!Ezsp::parseIncomingMessage(protocolVersion(), payload, &message)) {
        qCWarning(dcZigbeeController()) << "Could not parse incoming message" << payload.toHex();
        return;
    }

    Zigbee::ApsdeDataIndication indication;
    indication.sourceAddressMode = Zigbee::SourceAddressModeShortAddress;
    indication.sourceShortAddress = message.sender;
    indication.sourceIeeeAddress = message.senderEui64;
    indication.sourceEndpoint = message.apsFrame.sourceEndpoint;
    indication.destinationEndpoint = message.apsFrame.destinationEndpoint;
    indication.profileId = message.apsFrame.profileId;
    indication.clusterId = message.apsFrame.clusterId;
    indication.asdu = message.message;
    indication.lqi = message.lastHopLqi;
    indication.rssi = message.lastHopRssi;

    switch (message.type) {
    case Silabs::EmberIncomingMessageTypeMulticast:
    case Silabs::EmberIncomingMessageTypeMulticastLoopback:
        indication.destinationAddressMode = Zigbee::DestinationAddressModeGroup;
        indication.destinationShortAddress = message.apsFrame.groupId;
        break;
    case Silabs::EmberIncomingMessageTypeBroadcast:
    case Silabs::EmberIncomingMessageTypeBroadcastLoopback:
        indication.destinationAddressMode = Zigbee::DestinationAddressModeShortAddress;
        indication.destinationShortAddress = Zigbee::BroadcastAddressAllNonSleepingNodes;
        break;
    default:
        indication.destinationAddressMode = Zigbee::DestinationAddressModeShortAddress;
        indication.destinationShortAddress = m_networkConfiguration.shortAddress;
        break;
    }

    qCDebug(dcZigbeeController()) << "Incoming message" << message.type << message.apsFrame << "from" << ZigbeeUtils::convertUint16ToHexString(message.sender);
    emit apsDataIndicationReceived(indication);
}

void ZigbeeBridgeControllerSilabs::handleMessageSent(const QByteArray &payload)
{
    Ezsp::MessageSent messageSent;
    if (!Ezsp::parseMessageSent(protocolVersion(), payload, &messageSent)) {
        qCWarning(dcZigbeeController()) << "Could not parse message sent callback" << payload.toHex();
        return;
    }

    Zigbee::ApsdeDataConfirm confirm;
    confirm.requestId = static_cast<quint8>(messageSent.messageTag);
    confirm.destinationEndpoint = messageSent.apsFrame.destinationEndpoint;
    confirm.sourceEndpoint = messageSent.apsFrame.sourceEndpoint;
    if (messageSent.type == Silabs::EmberOutgoingMessageTypeMulticast) {
        confirm.destinationAddressMode = Zigbee::DestinationAddressModeGroup;
        confirm.destinationShortAddress = messageSent.apsFrame.groupId;
    } else {
        confirm.destinationAddressMode = Zigbee::DestinationAddressModeShortAddress;
        confirm.destinationShortAddress = messageSent.indexOrDestination;
    }

    if (messageSent.status == Silabs::SlStatusOk) {
        confirm.zigbeeStatusCode = Zigbee::ZigbeeApsStatusSuccess;
    } else {
        // EmberZNet only reports that the delivery failed (no APS ACK, no route...)
        qCDebug(dcZigbeeController()) << "Message delivery failed" << static_cast<Silabs::SlStatus>(messageSent.status) << "request id" << confirm.requestId;
        confirm.zigbeeStatusCode = Zigbee::ZigbeeApsStatusNoAck;
    }

    emit apsDataConfirmReceived(confirm);
}

void ZigbeeBridgeControllerSilabs::handleTrustCenterJoin(const QByteArray &payload)
{
    Ezsp::TrustCenterJoin join;
    if (!Ezsp::parseTrustCenterJoin(payload, &join)) {
        qCWarning(dcZigbeeController()) << "Could not parse trust center join callback" << payload.toHex();
        return;
    }

    ZigbeeAddress ieeeAddress(join.newNodeEui64);
    qCDebug(dcZigbeeController()) << "Trust center join handler:" << ZigbeeUtils::convertUint16ToHexString(join.newNodeId) << ieeeAddress.toString()
                                  << join.status << join.policyDecision << "parent" << ZigbeeUtils::convertUint16ToHexString(join.parentOfNewNodeId);

    if (join.status == Silabs::EmberDeviceUpdateDeviceLeft) {
        emit nodeLeft(ieeeAddress);
        return;
    }

    if (join.policyDecision == Silabs::EmberJoinDecisionDenyJoin) {
        qCDebug(dcZigbeeController()) << "Join of" << ieeeAddress.toString() << "has been denied";
        return;
    }

    emit deviceJoined(join.newNodeId, ieeeAddress);
}

QDebug operator<<(QDebug debug, const SilabsNetworkConfiguration &configuration)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "SilabsNetworkConfiguration(" << configuration.ieeeAddress.toString()
                    << ", NWK: " << ZigbeeUtils::convertUint16ToHexString(configuration.shortAddress)
                    << ", PAN ID: " << ZigbeeUtils::convertUint16ToHexString(configuration.panId)
                    << ", extended PAN ID: " << ZigbeeAddress(configuration.extendedPanId).toString()
                    << ", channel: " << configuration.currentChannel
                    << ", TX power: " << configuration.txPower
                    << ", frame counter: " << configuration.networkFrameCounter
                    << ", " << configuration.nodeType << ")";
    return debug;
}
