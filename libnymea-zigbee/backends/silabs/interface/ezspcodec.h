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

#ifndef EZSPCODEC_H
#define EZSPCODEC_H

#include <QList>
#include <QDebug>
#include <QByteArray>
#include <QDataStream>

#include "silabs.h"

// Encoding and decoding of the EZSP command and callback parameters used by the
// nymea backend. All multi byte values are little endian.
//
// The parameter layout of several frames changed with EZSP 14 (EmberZNet 8 / Simplicity SDK):
// all EmberStatus / EzspStatus fields became 32 bit sl_status_t values, message tags became
// 16 bit, and some frames gained new fields. The functions in here take the negotiated
// protocol version into account so the controller doesn't have to.

namespace Ezsp {

// Statuses are normalized to sl_status_t (Silabs::SlStatus) regardless of the protocol version
bool usesSlStatus(quint8 protocolVersion);
quint32 emberToSlStatus(quint8 emberStatus);
quint32 normalizeStatus(quint32 rawStatus, quint8 protocolVersion);

class PayloadReader
{
public:
    PayloadReader(const QByteArray &payload, quint8 protocolVersion);

    quint8 protocolVersion() const { return m_protocolVersion; }

    quint8 readUInt8();
    qint8 readInt8();
    quint16 readUInt16();
    quint32 readUInt32();
    quint64 readUInt64();
    bool readBool();
    QByteArray readBytes(int count);
    // uint8 length followed by data
    QByteArray readLVBytes();
    // An EmberStatus/EzspStatus (EZSP < 14) or sl_status_t (EZSP >= 14), normalized to sl_status_t
    quint32 readStatus();
    // A message tag: uint8 (EZSP < 14) or uint16 (EZSP >= 14)
    quint16 readMessageTag();

    bool ok() const;
    bool atEnd() const;
    QByteArray remaining() const;

private:
    QByteArray m_payload;
    int m_position = 0;
    bool m_ok = true;
    quint8 m_protocolVersion = 0;

    bool require(int count);
};

class PayloadWriter
{
public:
    explicit PayloadWriter(quint8 protocolVersion);

    QByteArray payload() const { return m_payload; }

    PayloadWriter &writeUInt8(quint8 value);
    PayloadWriter &writeInt8(qint8 value);
    PayloadWriter &writeUInt16(quint16 value);
    PayloadWriter &writeUInt32(quint32 value);
    PayloadWriter &writeUInt64(quint64 value);
    PayloadWriter &writeBool(bool value);
    PayloadWriter &writeBytes(const QByteArray &data);
    PayloadWriter &writeLVBytes(const QByteArray &data);
    // Writes an EmberStatus (uint8) or sl_status_t (uint32). Used by the simulated NCP.
    PayloadWriter &writeStatus(quint32 status);
    PayloadWriter &writeMessageTag(quint16 tag);

private:
    QByteArray m_payload;
    quint8 m_protocolVersion = 0;
};

struct ApsFrame {
    quint16 profileId = 0;
    quint16 clusterId = 0;
    quint8 sourceEndpoint = 0;
    quint8 destinationEndpoint = 0;
    quint16 options = 0;
    quint16 groupId = 0;
    quint8 sequence = 0;
};

void writeApsFrame(PayloadWriter &writer, const ApsFrame &frame);
ApsFrame readApsFrame(PayloadReader &reader);

struct NetworkParameters {
    quint64 extendedPanId = 0;
    quint16 panId = 0;
    qint8 radioTxPower = 0;
    quint8 radioChannel = 0;
    quint8 joinMethod = 0;
    quint16 nwkManagerId = 0;
    quint8 nwkUpdateId = 0;
    quint32 channels = 0;
};

void writeNetworkParameters(PayloadWriter &writer, const NetworkParameters &parameters);
NetworkParameters readNetworkParameters(PayloadReader &reader);

struct InitialSecurityState {
    quint16 bitmask = 0;
    QByteArray preconfiguredKey = QByteArray(16, 0);
    QByteArray networkKey = QByteArray(16, 0);
    quint8 networkKeySequenceNumber = 0;
    quint64 preconfiguredTrustCenterEui64 = 0;
};

void writeInitialSecurityState(PayloadWriter &writer, const InitialSecurityState &state);

// sendUnicast / sendBroadcast / sendMulticast command parameters
QByteArray buildSendUnicast(quint8 protocolVersion, quint16 destination, const ApsFrame &apsFrame, quint16 messageTag, const QByteArray &message);
QByteArray buildSendBroadcast(quint8 protocolVersion, quint16 destination, const ApsFrame &apsFrame, quint8 radius, quint16 messageTag, const QByteArray &message);
QByteArray buildSendMulticast(quint8 protocolVersion, const ApsFrame &apsFrame, quint8 hops, quint8 nonMemberRadius, quint16 messageTag, const QByteArray &message);

// addEndpoint command parameters
QByteArray buildAddEndpoint(quint8 protocolVersion, quint8 endpoint, quint16 profileId, quint16 deviceId, quint8 deviceVersion, const QList<quint16> &inputClusters, const QList<quint16> &outputClusters);

// incomingMessageHandler callback
struct IncomingMessage {
    Silabs::EmberIncomingMessageType type = Silabs::EmberIncomingMessageTypeUnicast;
    ApsFrame apsFrame;
    quint8 lastHopLqi = 0;
    qint8 lastHopRssi = 0;
    quint16 sender = 0;
    quint64 senderEui64 = 0; // Only provided by EZSP >= 14
    quint8 bindingIndex = 0xFF;
    quint8 addressIndex = 0xFF;
    QByteArray message;
};
bool parseIncomingMessage(quint8 protocolVersion, const QByteArray &payload, IncomingMessage *message);
QByteArray buildIncomingMessage(quint8 protocolVersion, const IncomingMessage &message);

// messageSentHandler callback
struct MessageSent {
    quint32 status = 0; // normalized sl_status_t
    Silabs::EmberOutgoingMessageType type = Silabs::EmberOutgoingMessageTypeDirect;
    quint16 indexOrDestination = 0;
    ApsFrame apsFrame;
    quint16 messageTag = 0;
    QByteArray message;
};
bool parseMessageSent(quint8 protocolVersion, const QByteArray &payload, MessageSent *messageSent);
QByteArray buildMessageSent(quint8 protocolVersion, const MessageSent &messageSent, quint32 rawStatus);

// trustCenterJoinHandler callback (same layout in all versions)
struct TrustCenterJoin {
    quint16 newNodeId = 0;
    quint64 newNodeEui64 = 0;
    Silabs::EmberDeviceUpdate status = Silabs::EmberDeviceUpdateStandardSecurityUnsecuredJoin;
    Silabs::EmberJoinDecision policyDecision = Silabs::EmberJoinDecisionNoAction;
    quint16 parentOfNewNodeId = 0;
};
bool parseTrustCenterJoin(const QByteArray &payload, TrustCenterJoin *join);

// Network key info (getNetworkKeyInfo EZSP >= 13, getKey EZSP < 13)
struct NetworkKeyInfo {
    bool networkKeySet = false;
    quint8 sequenceNumber = 0;
    quint32 frameCounter = 0;
};

// The sl_zb_sec_man_context_t used by exportKey (EZSP >= 13)
QByteArray buildSecurityManagerContext(quint8 coreKeyType, quint8 keyIndex = 0);

}

QDebug operator<<(QDebug debug, const Ezsp::ApsFrame &frame);
QDebug operator<<(QDebug debug, const Ezsp::NetworkParameters &parameters);

#endif // EZSPCODEC_H
