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

#include "ezspcodec.h"

#include <QHash>

namespace Ezsp {

bool usesSlStatus(quint8 protocolVersion)
{
    return protocolVersion >= 14;
}

quint32 emberToSlStatus(quint8 emberStatus)
{
    static const QHash<quint8, quint32> map = {
        { Silabs::EmberStatusSuccess, Silabs::SlStatusOk },
        { Silabs::EmberStatusErrFatal, Silabs::SlStatusFail },
        { Silabs::EmberStatusBadArgument, Silabs::SlStatusInvalidParameter },
        { Silabs::EmberStatusInvalidEndpoint, Silabs::SlStatusInvalidParameter },
        { Silabs::EmberStatusNotFound, Silabs::SlStatusNotFound },
        { Silabs::EmberStatusInvalidCall, Silabs::SlStatusInvalidState },
        { Silabs::EmberStatusMessageTooLong, Silabs::SlStatusMessageTooLong },
        { Silabs::EmberStatusTableEntryErased, Silabs::SlStatusNotFound },
        { Silabs::EmberStatusTableFull, Silabs::SlStatusFull },
        { Silabs::EmberStatusIndexOutOfRange, Silabs::SlStatusInvalidIndex },
        { Silabs::EmberStatusNotJoined, Silabs::SlStatusNotJoined },
        { Silabs::EmberStatusJoinFailed, Silabs::SlStatusNotJoined },
        { Silabs::EmberStatusCannotJoinAsRouter, Silabs::SlStatusNotJoined },
        { Silabs::EmberStatusNetworkUp, Silabs::SlStatusNetworkUp },
        { Silabs::EmberStatusNetworkDown, Silabs::SlStatusNetworkDown },
        { Silabs::EmberStatusNoBeacons, Silabs::SlStatusNoBeacons },
        { Silabs::EmberStatusMoveFailed, Silabs::SlStatusZigbeeMoveFailed },
        { Silabs::EmberStatusNodeIdChanged, Silabs::SlStatusZigbeeNodeIdChanged },
        { Silabs::EmberStatusPanIdChanged, Silabs::SlStatusZigbeePanIdChanged },
        { Silabs::EmberStatusChannelChanged, Silabs::SlStatusZigbeeChannelChanged },
        { Silabs::EmberStatusNetworkOpened, Silabs::SlStatusZigbeeNetworkOpened },
        { Silabs::EmberStatusNetworkClosed, Silabs::SlStatusZigbeeNetworkClosed },
        { Silabs::EmberStatusMacNoAckReceived, Silabs::SlStatusMacNoAckReceived },
        { Silabs::EmberStatusNetworkBusy, Silabs::SlStatusBusy },
        { Silabs::EmberStatusDeliveryFailed, Silabs::SlStatusZigbeeDeliveryFailed },
        { Silabs::EmberStatusMaxMessageLimitReached, Silabs::SlStatusZigbeeMaxMessageLimitReached },
        { Silabs::EmberStatusSourceRouteFailure, Silabs::SlStatusZigbeeSourceRouteFailure },
        { Silabs::EmberStatusManyToOneRouteFailure, Silabs::SlStatusZigbeeManyToOneRouteFailure },
        { Silabs::EmberStatusApsEncryptionError, Silabs::SlStatusZigbeeApsEncryptionError },
        { Silabs::EmberStatusNoBuffers, Silabs::SlStatusAllocationFailed },
        { Silabs::EmberStatusSecurityStateNotSet, Silabs::SlStatusZigbeeSecurityStateNotSet },
        { Silabs::EmberStatusSecurityConfigurationInvalid, Silabs::SlStatusInvalidConfiguration },
        { Silabs::EmberStatusInsufficientRandomData, Silabs::SlStatusZigbeeInsufficientRandomData },
        { Silabs::EmberStatusStackAndHardwareMismatch, Silabs::SlStatusZigbeeStackAndHardwareMismatch }
    };

    return map.value(emberStatus, Silabs::SlStatusFail);
}

quint32 normalizeStatus(quint32 rawStatus, quint8 protocolVersion)
{
    if (usesSlStatus(protocolVersion))
        return rawStatus;

    return emberToSlStatus(static_cast<quint8>(rawStatus));
}

PayloadReader::PayloadReader(const QByteArray &payload, quint8 protocolVersion) :
    m_payload(payload),
    m_protocolVersion(protocolVersion)
{

}

bool PayloadReader::require(int count)
{
    if (!m_ok || m_position + count > m_payload.length()) {
        m_ok = false;
        return false;
    }
    return true;
}

quint8 PayloadReader::readUInt8()
{
    if (!require(1))
        return 0;

    return static_cast<quint8>(m_payload.at(m_position++));
}

qint8 PayloadReader::readInt8()
{
    return static_cast<qint8>(readUInt8());
}

quint16 PayloadReader::readUInt16()
{
    if (!require(2))
        return 0;

    quint16 value = static_cast<quint8>(m_payload.at(m_position)) | (static_cast<quint16>(static_cast<quint8>(m_payload.at(m_position + 1))) << 8);
    m_position += 2;
    return value;
}

quint32 PayloadReader::readUInt32()
{
    quint32 low = readUInt16();
    quint32 high = readUInt16();
    return low | (high << 16);
}

quint64 PayloadReader::readUInt64()
{
    quint64 low = readUInt32();
    quint64 high = readUInt32();
    return low | (high << 32);
}

bool PayloadReader::readBool()
{
    return readUInt8() != 0;
}

QByteArray PayloadReader::readBytes(int count)
{
    if (!require(count))
        return QByteArray();

    QByteArray data = m_payload.mid(m_position, count);
    m_position += count;
    return data;
}

QByteArray PayloadReader::readLVBytes()
{
    quint8 length = readUInt8();
    return readBytes(length);
}

quint32 PayloadReader::readStatus()
{
    if (usesSlStatus(m_protocolVersion))
        return readUInt32();

    return normalizeStatus(readUInt8(), m_protocolVersion);
}

quint16 PayloadReader::readMessageTag()
{
    if (usesSlStatus(m_protocolVersion))
        return readUInt16();

    return readUInt8();
}

bool PayloadReader::ok() const
{
    return m_ok;
}

bool PayloadReader::atEnd() const
{
    return m_position >= m_payload.length();
}

QByteArray PayloadReader::remaining() const
{
    return m_payload.mid(m_position);
}

PayloadWriter::PayloadWriter(quint8 protocolVersion) :
    m_protocolVersion(protocolVersion)
{

}

PayloadWriter &PayloadWriter::writeUInt8(quint8 value)
{
    m_payload.append(static_cast<char>(value));
    return *this;
}

PayloadWriter &PayloadWriter::writeInt8(qint8 value)
{
    return writeUInt8(static_cast<quint8>(value));
}

PayloadWriter &PayloadWriter::writeUInt16(quint16 value)
{
    writeUInt8(value & 0xFF);
    return writeUInt8(value >> 8);
}

PayloadWriter &PayloadWriter::writeUInt32(quint32 value)
{
    writeUInt16(value & 0xFFFF);
    return writeUInt16(value >> 16);
}

PayloadWriter &PayloadWriter::writeUInt64(quint64 value)
{
    writeUInt32(value & 0xFFFFFFFF);
    return writeUInt32(value >> 32);
}

PayloadWriter &PayloadWriter::writeBool(bool value)
{
    return writeUInt8(value ? 1 : 0);
}

PayloadWriter &PayloadWriter::writeBytes(const QByteArray &data)
{
    m_payload.append(data);
    return *this;
}

PayloadWriter &PayloadWriter::writeLVBytes(const QByteArray &data)
{
    writeUInt8(static_cast<quint8>(data.length()));
    return writeBytes(data.left(255));
}

PayloadWriter &PayloadWriter::writeStatus(quint32 status)
{
    if (usesSlStatus(m_protocolVersion))
        return writeUInt32(status);

    return writeUInt8(static_cast<quint8>(status));
}

PayloadWriter &PayloadWriter::writeMessageTag(quint16 tag)
{
    if (usesSlStatus(m_protocolVersion))
        return writeUInt16(tag);

    return writeUInt8(static_cast<quint8>(tag));
}

void writeApsFrame(PayloadWriter &writer, const ApsFrame &frame)
{
    writer.writeUInt16(frame.profileId)
            .writeUInt16(frame.clusterId)
            .writeUInt8(frame.sourceEndpoint)
            .writeUInt8(frame.destinationEndpoint)
            .writeUInt16(frame.options)
            .writeUInt16(frame.groupId)
            .writeUInt8(frame.sequence);
}

ApsFrame readApsFrame(PayloadReader &reader)
{
    ApsFrame frame;
    frame.profileId = reader.readUInt16();
    frame.clusterId = reader.readUInt16();
    frame.sourceEndpoint = reader.readUInt8();
    frame.destinationEndpoint = reader.readUInt8();
    frame.options = reader.readUInt16();
    frame.groupId = reader.readUInt16();
    frame.sequence = reader.readUInt8();
    return frame;
}

void writeNetworkParameters(PayloadWriter &writer, const NetworkParameters &parameters)
{
    writer.writeUInt64(parameters.extendedPanId)
            .writeUInt16(parameters.panId)
            .writeInt8(parameters.radioTxPower)
            .writeUInt8(parameters.radioChannel)
            .writeUInt8(parameters.joinMethod)
            .writeUInt16(parameters.nwkManagerId)
            .writeUInt8(parameters.nwkUpdateId)
            .writeUInt32(parameters.channels);
}

NetworkParameters readNetworkParameters(PayloadReader &reader)
{
    NetworkParameters parameters;
    parameters.extendedPanId = reader.readUInt64();
    parameters.panId = reader.readUInt16();
    parameters.radioTxPower = reader.readInt8();
    parameters.radioChannel = reader.readUInt8();
    parameters.joinMethod = reader.readUInt8();
    parameters.nwkManagerId = reader.readUInt16();
    parameters.nwkUpdateId = reader.readUInt8();
    parameters.channels = reader.readUInt32();
    return parameters;
}

void writeInitialSecurityState(PayloadWriter &writer, const InitialSecurityState &state)
{
    writer.writeUInt16(state.bitmask)
            .writeBytes(state.preconfiguredKey.leftJustified(16, 0, true))
            .writeBytes(state.networkKey.leftJustified(16, 0, true))
            .writeUInt8(state.networkKeySequenceNumber)
            .writeUInt64(state.preconfiguredTrustCenterEui64);
}

QByteArray buildSendUnicast(quint8 protocolVersion, quint16 destination, const ApsFrame &apsFrame, quint16 messageTag, const QByteArray &message)
{
    PayloadWriter writer(protocolVersion);
    writer.writeUInt8(Silabs::EmberOutgoingMessageTypeDirect);
    writer.writeUInt16(destination);
    writeApsFrame(writer, apsFrame);
    writer.writeMessageTag(messageTag);
    writer.writeLVBytes(message);
    return writer.payload();
}

QByteArray buildSendBroadcast(quint8 protocolVersion, quint16 destination, const ApsFrame &apsFrame, quint8 radius, quint16 messageTag, const QByteArray &message)
{
    PayloadWriter writer(protocolVersion);
    if (protocolVersion >= 14) {
        // alias, destination, nwk sequence (both only used if an alias is set)
        writer.writeUInt16(0x0000);
        writer.writeUInt16(destination);
        writer.writeUInt8(0);
    } else {
        writer.writeUInt16(destination);
    }
    writeApsFrame(writer, apsFrame);
    writer.writeUInt8(radius);
    writer.writeMessageTag(messageTag);
    writer.writeLVBytes(message);
    return writer.payload();
}

QByteArray buildSendMulticast(quint8 protocolVersion, const ApsFrame &apsFrame, quint8 hops, quint8 nonMemberRadius, quint16 messageTag, const QByteArray &message)
{
    PayloadWriter writer(protocolVersion);
    writeApsFrame(writer, apsFrame);
    writer.writeUInt8(hops);
    if (protocolVersion >= 14) {
        // broadcast address, alias, nwk sequence
        writer.writeUInt16(0xFFFD); // RxOnWhenIdle broadcast for non members
        writer.writeUInt16(0x0000);
        writer.writeUInt8(0);
    } else {
        writer.writeUInt8(nonMemberRadius);
    }
    writer.writeMessageTag(messageTag);
    writer.writeLVBytes(message);
    return writer.payload();
}

QByteArray buildAddEndpoint(quint8 protocolVersion, quint8 endpoint, quint16 profileId, quint16 deviceId, quint8 deviceVersion, const QList<quint16> &inputClusters, const QList<quint16> &outputClusters)
{
    PayloadWriter writer(protocolVersion);
    writer.writeUInt8(endpoint)
            .writeUInt16(profileId)
            .writeUInt16(deviceId)
            .writeUInt8(deviceVersion)
            .writeUInt8(static_cast<quint8>(inputClusters.count()))
            .writeUInt8(static_cast<quint8>(outputClusters.count()));
    foreach (quint16 clusterId, inputClusters)
        writer.writeUInt16(clusterId);

    foreach (quint16 clusterId, outputClusters)
        writer.writeUInt16(clusterId);

    return writer.payload();
}

bool parseIncomingMessage(quint8 protocolVersion, const QByteArray &payload, IncomingMessage *message)
{
    PayloadReader reader(payload, protocolVersion);
    message->type = static_cast<Silabs::EmberIncomingMessageType>(reader.readUInt8());
    message->apsFrame = readApsFrame(reader);
    if (protocolVersion >= 14) {
        // sl_zigbee_rx_packet_info_t
        message->sender = reader.readUInt16();
        message->senderEui64 = reader.readUInt64();
        message->bindingIndex = reader.readUInt8();
        message->addressIndex = reader.readUInt8();
        message->lastHopLqi = reader.readUInt8();
        message->lastHopRssi = reader.readInt8();
        reader.readUInt32(); // last hop timestamp
    } else {
        message->lastHopLqi = reader.readUInt8();
        message->lastHopRssi = reader.readInt8();
        message->sender = reader.readUInt16();
        message->bindingIndex = reader.readUInt8();
        message->addressIndex = reader.readUInt8();
    }
    message->message = reader.readLVBytes();
    return reader.ok();
}

QByteArray buildIncomingMessage(quint8 protocolVersion, const IncomingMessage &message)
{
    PayloadWriter writer(protocolVersion);
    writer.writeUInt8(message.type);
    writeApsFrame(writer, message.apsFrame);
    if (protocolVersion >= 14) {
        writer.writeUInt16(message.sender)
                .writeUInt64(message.senderEui64)
                .writeUInt8(message.bindingIndex)
                .writeUInt8(message.addressIndex)
                .writeUInt8(message.lastHopLqi)
                .writeInt8(message.lastHopRssi)
                .writeUInt32(0);
    } else {
        writer.writeUInt8(message.lastHopLqi)
                .writeInt8(message.lastHopRssi)
                .writeUInt16(message.sender)
                .writeUInt8(message.bindingIndex)
                .writeUInt8(message.addressIndex);
    }
    writer.writeLVBytes(message.message);
    return writer.payload();
}

bool parseMessageSent(quint8 protocolVersion, const QByteArray &payload, MessageSent *messageSent)
{
    PayloadReader reader(payload, protocolVersion);
    if (protocolVersion >= 14) {
        messageSent->status = reader.readStatus();
        messageSent->type = static_cast<Silabs::EmberOutgoingMessageType>(reader.readUInt8());
        messageSent->indexOrDestination = reader.readUInt16();
        messageSent->apsFrame = readApsFrame(reader);
        messageSent->messageTag = reader.readMessageTag();
    } else {
        messageSent->type = static_cast<Silabs::EmberOutgoingMessageType>(reader.readUInt8());
        messageSent->indexOrDestination = reader.readUInt16();
        messageSent->apsFrame = readApsFrame(reader);
        messageSent->messageTag = reader.readMessageTag();
        messageSent->status = reader.readStatus();
    }
    messageSent->message = reader.readLVBytes();
    return reader.ok();
}

QByteArray buildMessageSent(quint8 protocolVersion, const MessageSent &messageSent, quint32 rawStatus)
{
    PayloadWriter writer(protocolVersion);
    if (protocolVersion >= 14) {
        writer.writeStatus(rawStatus);
        writer.writeUInt8(messageSent.type);
        writer.writeUInt16(messageSent.indexOrDestination);
        writeApsFrame(writer, messageSent.apsFrame);
        writer.writeMessageTag(messageSent.messageTag);
    } else {
        writer.writeUInt8(messageSent.type);
        writer.writeUInt16(messageSent.indexOrDestination);
        writeApsFrame(writer, messageSent.apsFrame);
        writer.writeMessageTag(messageSent.messageTag);
        writer.writeStatus(rawStatus);
    }
    writer.writeLVBytes(messageSent.message);
    return writer.payload();
}

bool parseTrustCenterJoin(const QByteArray &payload, TrustCenterJoin *join)
{
    PayloadReader reader(payload, 0);
    join->newNodeId = reader.readUInt16();
    join->newNodeEui64 = reader.readUInt64();
    join->status = static_cast<Silabs::EmberDeviceUpdate>(reader.readUInt8());
    join->policyDecision = static_cast<Silabs::EmberJoinDecision>(reader.readUInt8());
    join->parentOfNewNodeId = reader.readUInt16();
    return reader.ok();
}

QByteArray buildSecurityManagerContext(quint8 coreKeyType, quint8 keyIndex)
{
    // sl_zb_sec_man_context_t
    PayloadWriter writer(0);
    writer.writeUInt8(coreKeyType)  // core_key_type
            .writeUInt8(keyIndex)   // key_index
            .writeUInt16(0)         // derived_type: none
            .writeUInt64(0)         // eui64
            .writeUInt8(0)          // multi_network_index
            .writeUInt8(0)          // flags
            .writeUInt32(0);        // psa_key_alg_permission
    return writer.payload();
}

}

QDebug operator<<(QDebug debug, const Ezsp::ApsFrame &frame)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "ApsFrame(profile: 0x" << Qt::hex << frame.profileId
                    << ", cluster: 0x" << frame.clusterId
                    << ", src ep: " << Qt::dec << frame.sourceEndpoint
                    << ", dst ep: " << frame.destinationEndpoint
                    << ", options: 0x" << Qt::hex << frame.options
                    << ", group: 0x" << frame.groupId
                    << ", seq: " << Qt::dec << frame.sequence << ")";
    return debug;
}

QDebug operator<<(QDebug debug, const Ezsp::NetworkParameters &parameters)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "NetworkParameters(extended PAN: 0x" << Qt::hex << parameters.extendedPanId
                    << ", PAN: 0x" << parameters.panId
                    << ", channel: " << Qt::dec << parameters.radioChannel
                    << ", TX power: " << parameters.radioTxPower
                    << ", manager: 0x" << Qt::hex << parameters.nwkManagerId
                    << ", update id: " << Qt::dec << parameters.nwkUpdateId
                    << ", channels: 0x" << Qt::hex << parameters.channels << ")";
    return debug;
}
