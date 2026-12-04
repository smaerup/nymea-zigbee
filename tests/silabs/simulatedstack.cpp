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

#include "simulatedstack.h"

#include <QTimer>

SimulatedStack::SimulatedStack(SimulatedNcp *ncp, QObject *parent) :
    QObject(parent),
    m_ncp(ncp)
{
    networkParameters.panId = 0x1a62;
    networkParameters.extendedPanId = 0xdddddddddddddddd;
    networkParameters.radioChannel = 15;
    networkParameters.radioTxPower = 8;
    networkParameters.channels = 1 << 15;

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetEui64, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeUInt64(eui64);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetValue, [this](const QByteArray &parameters){
        Ezsp::PayloadWriter writer(version());
        if (!parameters.isEmpty() && static_cast<quint8>(parameters.at(0)) == Silabs::EzspValueIdVersionInfo) {
            Ezsp::PayloadWriter value(version());
            value.writeUInt16(123).writeUInt8(firmwareVersion.at(0)).writeUInt8(firmwareVersion.at(1)).writeUInt8(firmwareVersion.at(2)).writeUInt8(firmwareVersion.at(3));
            writer.writeBytes(status(Silabs::SlStatusOk, Silabs::EmberStatusSuccess));
            writer.writeLVBytes(value.payload());
        } else {
            writer.writeBytes(status(Silabs::SlStatusInvalidParameter, 0x36));
            writer.writeUInt8(0);
        }
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetValue, [this](const QByteArray &parameters){
        Ezsp::PayloadReader reader(parameters, version());
        quint8 valueId = reader.readUInt8();
        QByteArray value = reader.readLVBytes();
        if (valueId == Silabs::EzspValueIdNwkFrameCounter && value.length() == 4) {
            Ezsp::PayloadReader counterReader(value, version());
            restoredFrameCounter = counterReader.readUInt32();
            networkFrameCounter = restoredFrameCounter;
        }
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetMfgToken, [this](const QByteArray &parameters){
        Ezsp::PayloadWriter writer(version());
        quint8 token = parameters.isEmpty() ? 0 : static_cast<quint8>(parameters.at(0));
        QByteArray value = token == 0x01 ? QByteArray("Nabu Casa") : QByteArray("ZBC-M2");
        value.append(QByteArray(16 - value.length(), static_cast<char>(0xFF)));
        writer.writeLVBytes(value);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetConfigurationValue, [this](const QByteArray &parameters){
        Ezsp::PayloadWriter writer(version());
        writer.writeBytes(status(Silabs::SlStatusOk, 0));
        if (static_cast<quint8>(parameters.at(0)) == Silabs::EzspConfigIdRouteTableSize) {
            writer.writeUInt16(4);
        } else {
            writer.writeUInt16(1);
        }
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdLaunchStandaloneBootloader, [this](const QByteArray &){
        bootloaderLaunches++;
        emit bootloaderLaunched();
        return QByteArray(1, 0x00); // EmberStatus on all versions
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdNeighborCount, [this](const QByteArray &){
        return QByteArray(1, static_cast<char>(neighbors.count()));
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetNeighbor, [this](const QByteArray &parameters){
        int index = static_cast<quint8>(parameters.at(0));
        Ezsp::PayloadWriter writer(version());
        if (index >= neighbors.count()) {
            writer.writeBytes(status(Silabs::SlStatusInvalidIndex, 0x0B));
            writer.writeUInt16(0xFFFF).writeUInt8(0).writeUInt8(0).writeUInt8(0).writeUInt8(0).writeUInt64(0);
            return writer.payload();
        }
        Neighbor neighbor = neighbors.at(index);
        writer.writeBytes(status(Silabs::SlStatusOk, 0));
        writer.writeUInt16(neighbor.shortAddress).writeUInt8(neighbor.lqi).writeUInt8(1).writeUInt8(1).writeUInt8(3).writeUInt64(neighbor.ieeeAddress);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetRouteTableEntry, [this](const QByteArray &parameters){
        int index = static_cast<quint8>(parameters.at(0));
        Ezsp::PayloadWriter writer(version());
        writer.writeBytes(status(Silabs::SlStatusOk, 0));
        if (index >= routes.count()) {
            // Unused entry
            writer.writeUInt16(0xFFFF).writeUInt16(0xFFFF).writeUInt8(3).writeUInt8(0).writeUInt8(0).writeUInt8(0);
        } else {
            writer.writeUInt16(routes.at(index).first).writeUInt16(routes.at(index).second).writeUInt8(0).writeUInt8(1).writeUInt8(0).writeUInt8(0);
        }
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetConfigurationValue, [this](const QByteArray &parameters){
        configuredIds.append(static_cast<quint8>(parameters.at(0)));
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetPolicy, [this](const QByteArray &){
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdAddEndpoint, [this](const QByteArray &parameters){
        addedEndpoints.append(static_cast<quint8>(parameters.at(0)));
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdNetworkState, [this](const QByteArray &){
        return QByteArray(1, static_cast<char>(networkUp ? Silabs::EmberNetworkStatusJoinedNetwork : Silabs::EmberNetworkStatusNoNetwork));
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdNetworkInit, [this](const QByteArray &){
        if (!networkStored)
            return status(Silabs::SlStatusNotJoined, Silabs::EmberStatusNotJoined);

        networkUp = true;
        stackStatusLater(Silabs::SlStatusNetworkUp, Silabs::EmberStatusNetworkUp);
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdLeaveNetwork, [this](const QByteArray &){
        leaveCount++;
        networkUp = false;
        networkStored = false;
        stackStatusLater(Silabs::SlStatusNetworkDown, Silabs::EmberStatusNetworkDown);
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdClearKeyTable, [this](const QByteArray &){
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdTokenFactoryReset, [this](const QByteArray &){
        factoryResets++;
        networkStored = false;
        return QByteArray();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdStartScan, [this](const QByteArray &){
        // Channel 20 is the quietest
        for (quint8 channel = 11; channel <= 26; channel++) {
            Ezsp::PayloadWriter writer(version());
            writer.writeUInt8(channel);
            writer.writeInt8(channel == 20 ? -95 : -60);
            callbackLater(Silabs::EzspFrameIdEnergyScanResultHandler, writer.payload(), 5 + channel);
        }
        Ezsp::PayloadWriter complete(version());
        complete.writeUInt8(26);
        complete.writeBytes(status(Silabs::SlStatusOk, 0));
        callbackLater(Silabs::EzspFrameIdScanCompleteHandler, complete.payload(), 50);
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetInitialSecurityState, [this](const QByteArray &parameters){
        Ezsp::PayloadReader reader(parameters, version());
        securityState.bitmask = reader.readUInt16();
        securityState.preconfiguredKey = reader.readBytes(16);
        securityState.networkKey = reader.readBytes(16);
        securityState.networkKeySequenceNumber = reader.readUInt8();
        securityState.preconfiguredTrustCenterEui64 = reader.readUInt64();
        return status(reader.ok() ? Silabs::SlStatusOk : Silabs::SlStatusInvalidParameter, reader.ok() ? 0 : 0x02);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdFormNetwork, [this](const QByteArray &parameters){
        Ezsp::PayloadReader reader(parameters, version());
        networkParameters = Ezsp::readNetworkParameters(reader);
        networkStored = true;
        networkUp = true;
        stackStatusLater(Silabs::SlStatusNetworkUp, Silabs::EmberStatusNetworkUp);
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetNetworkParameters, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeBytes(status(Silabs::SlStatusOk, 0));
        writer.writeUInt8(Silabs::EmberNodeTypeCoordinator);
        Ezsp::writeNetworkParameters(writer, networkParameters);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetNodeId, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeUInt16(0x0000);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetConcentrator, [this](const QByteArray &){
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSetSourceRouteDiscoveryMode, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeUInt32(1000);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetNetworkKeyInfo, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeUInt32(Silabs::SlStatusOk); // always sl_status_t
        writer.writeBool(networkUp).writeBool(false).writeUInt8(0).writeUInt8(0).writeUInt32(networkFrameCounter);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdGetKey, [this](const QByteArray &){
        Ezsp::PayloadWriter writer(version());
        writer.writeBytes(status(Silabs::SlStatusOk, 0));
        writer.writeUInt16(0x0003).writeUInt8(0x03).writeBytes(QByteArray(16, 0x11))
                .writeUInt32(networkFrameCounter).writeUInt32(0).writeUInt8(0).writeUInt64(0);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdPermitJoining, [this](const QByteArray &parameters){
        permitJoinOpen = static_cast<quint8>(parameters.at(0)) > 0;
        return status(Silabs::SlStatusOk, 0);
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdLookupNodeIdByEui64, [this](const QByteArray &parameters){
        Ezsp::PayloadReader reader(parameters, version());
        quint64 eui = reader.readUInt64();
        Ezsp::PayloadWriter writer(version());
        if (version() >= 14)
            writer.writeUInt32(eui == 0x1122334455667788 ? Silabs::SlStatusOk : Silabs::SlStatusNotFound);
        writer.writeUInt16(eui == 0x1122334455667788 ? 0x4321 : 0xFFFF);
        return writer.payload();
    });

    m_ncp->setCommandHandler(Silabs::EzspFrameIdSendUnicast, [this](const QByteArray &parameters){
        return handleSend(Silabs::EzspFrameIdSendUnicast, parameters);
    });
    m_ncp->setCommandHandler(Silabs::EzspFrameIdSendBroadcast, [this](const QByteArray &parameters){
        return handleSend(Silabs::EzspFrameIdSendBroadcast, parameters);
    });
    m_ncp->setCommandHandler(Silabs::EzspFrameIdSendMulticast, [this](const QByteArray &parameters){
        return handleSend(Silabs::EzspFrameIdSendMulticast, parameters);
    });
}

void SimulatedStack::deliverIncomingMessage(const Ezsp::IncomingMessage &message)
{
    m_ncp->sendCallback(Silabs::EzspFrameIdIncomingMessageHandler, Ezsp::buildIncomingMessage(version(), message));
}

void SimulatedStack::deviceLeft(quint64 eui64, quint16 nodeId)
{
    Ezsp::PayloadWriter writer(version());
    writer.writeUInt16(nodeId).writeUInt64(eui64)
            .writeUInt8(Silabs::EmberDeviceUpdateDeviceLeft)
            .writeUInt8(Silabs::EmberJoinDecisionNoAction)
            .writeUInt16(0x0000);
    m_ncp->sendCallback(Silabs::EzspFrameIdTrustCenterJoinHandler, writer.payload());
}

void SimulatedStack::networkGoesDown()
{
    networkUp = false;
    stackStatusLater(Silabs::SlStatusNetworkDown, Silabs::EmberStatusNetworkDown, 0);
}

quint8 SimulatedStack::version() const
{
    return m_ncp->ezspVersion;
}

QByteArray SimulatedStack::status(quint32 slStatus, quint8 emberStatus) const
{
    Ezsp::PayloadWriter writer(version());
    writer.writeStatus(Ezsp::usesSlStatus(version()) ? slStatus : emberStatus);
    return writer.payload();
}

void SimulatedStack::callbackLater(Silabs::EzspFrameId frameId, const QByteArray &payload, int delay)
{
    QTimer::singleShot(delay, this, [this, frameId, payload](){
        m_ncp->sendCallback(frameId, payload);
    });
}

void SimulatedStack::stackStatusLater(quint32 slStatus, quint8 emberStatus, int delay)
{
    callbackLater(Silabs::EzspFrameIdStackStatusHandler, status(slStatus, emberStatus), delay);
}

QByteArray SimulatedStack::handleSend(Silabs::EzspFrameId frameId, const QByteArray &parameters)
{
    Ezsp::PayloadReader reader(parameters, version());
    quint16 destination = 0;
    Ezsp::ApsFrame apsFrame;
    quint16 tag = 0;
    Silabs::EmberOutgoingMessageType type = Silabs::EmberOutgoingMessageTypeDirect;

    if (frameId == Silabs::EzspFrameIdSendUnicast) {
        reader.readUInt8(); // type
        destination = reader.readUInt16();
        apsFrame = Ezsp::readApsFrame(reader);
        tag = reader.readMessageTag();
    } else if (frameId == Silabs::EzspFrameIdSendBroadcast) {
        type = Silabs::EmberOutgoingMessageTypeBroadcast;
        if (version() >= 14) {
            reader.readUInt16(); // alias
            destination = reader.readUInt16();
            reader.readUInt8(); // nwk sequence
        } else {
            destination = reader.readUInt16();
        }
        apsFrame = Ezsp::readApsFrame(reader);
        reader.readUInt8(); // radius
        tag = reader.readMessageTag();
    } else {
        type = Silabs::EmberOutgoingMessageTypeMulticast;
        apsFrame = Ezsp::readApsFrame(reader);
        reader.readUInt8(); // hops
        if (version() >= 14) {
            reader.readUInt16();
            reader.readUInt16();
            reader.readUInt8();
        } else {
            reader.readUInt8(); // non member radius
        }
        tag = reader.readMessageTag();
        destination = apsFrame.groupId;
    }
    QByteArray message = reader.readLVBytes();

    sentFrameIds.append(frameId);
    sentFrames.append(apsFrame);
    sentDestinations.append(destination);
    sentMessages.append(message);

    if (!reader.ok() || !reader.atEnd())
        return status(Silabs::SlStatusInvalidParameter, Silabs::EmberStatusBadArgument);

    if (!sendStatusOk)
        return status(Silabs::SlStatusNetworkDown, Silabs::EmberStatusNetworkDown);

    apsFrame.sequence = apsSequence++;

    Ezsp::MessageSent sent;
    sent.type = type;
    sent.indexOrDestination = destination;
    sent.apsFrame = apsFrame;
    sent.messageTag = tag;
    quint32 rawStatus = deliverySucceeds ? 0 : (Ezsp::usesSlStatus(version()) ? static_cast<quint32>(Silabs::SlStatusZigbeeDeliveryFailed) : static_cast<quint32>(Silabs::EmberStatusDeliveryFailed));
    callbackLater(Silabs::EzspFrameIdMessageSentHandler, Ezsp::buildMessageSent(version(), sent, rawStatus), 20);

    Ezsp::PayloadWriter writer(version());
    writer.writeBytes(status(Silabs::SlStatusOk, 0));
    writer.writeUInt8(apsFrame.sequence);
    return writer.payload();
}
