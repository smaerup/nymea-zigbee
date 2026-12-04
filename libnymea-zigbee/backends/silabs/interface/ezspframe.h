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

#ifndef EZSPFRAME_H
#define EZSPFRAME_H

#include <QByteArray>
#include <QDebug>

#include "silabs.h"

// EZSP frame header codec (UG100).
//
// Legacy format (protocol version < 8, and always for the very first version command):
//   <sequence> <frame control> <frame id> [parameters...]
// Extended format (protocol version >= 8):
//   <sequence> <frame control low> <frame control high> <frame id low> <frame id high> [parameters...]
//
// The high frame control byte carries the frame format version (1) in bits 0-1.

class EzspFrame
{
public:
    EzspFrame() = default;

    quint8 sequenceNumber() const { return m_sequenceNumber; }
    quint16 frameControl() const { return m_frameControl; }
    quint16 frameId() const { return m_frameId; }
    QByteArray parameters() const { return m_parameters; }

    bool isResponse() const;
    bool isCallback() const;
    bool isAsyncCallback() const;
    bool callbackPending() const;
    bool truncated() const;
    bool overflow() const;
    quint8 networkIndex() const;

    // True if frames for this protocol version use the extended (16 bit frame id) format
    static bool usesExtendedFormat(quint8 protocolVersion);

    // Build a command frame sent from the host to the NCP
    static QByteArray buildCommand(quint8 sequenceNumber, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion, quint8 networkIndex = 0);

    // Build a response or callback frame as the NCP would send it. Used by the simulated NCP.
    static QByteArray buildResponse(quint8 sequenceNumber, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion, quint8 frameControl = Silabs::EzspFrameControlResponse);

    // Parse a received frame. Returns false if the data is too short for the given format.
    static bool parse(const QByteArray &data, quint8 protocolVersion, EzspFrame *frame);

private:
    static QByteArray buildFrame(quint8 sequenceNumber, quint8 frameControl, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion);

    quint8 m_sequenceNumber = 0;
    quint16 m_frameControl = 0;
    quint16 m_frameId = 0;
    QByteArray m_parameters;
};

QDebug operator<<(QDebug debug, const EzspFrame &frame);

#endif // EZSPFRAME_H
