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

#ifndef ASHFRAME_H
#define ASHFRAME_H

#include <QByteArray>
#include <QDebug>

// ASH (Asynchronous Serial Host) frame codec as specified in Silicon Labs UG101.
//
// A frame on the wire looks like:  <control> [data...] <crc high> <crc low> <flag 0x7E>
// where everything except the flag byte is byte stuffed. The data field of DATA
// frames is additionally XOR'ed with a pseudo random sequence.

namespace Ash {

enum ReservedByte : quint8 {
    Flag = 0x7E,
    Escape = 0x7D,
    Xon = 0x11,
    Xoff = 0x13,
    Substitute = 0x18,
    Cancel = 0x1A
};

enum FrameType {
    FrameTypeInvalid,
    FrameTypeData,
    FrameTypeAck,
    FrameTypeNak,
    FrameTypeRst,
    FrameTypeRstAck,
    FrameTypeError
};

// The ASH protocol version as reported in RSTACK frames
static const quint8 ProtocolVersion = 0x02;

}

class AshFrame
{
public:
    AshFrame() = default;

    Ash::FrameType type() const { return m_type; }
    bool isValid() const { return m_type != Ash::FrameTypeInvalid; }

    // DATA frames only
    quint8 frameNumber() const { return m_frameNumber; }
    bool retransmitted() const { return m_retransmitted; }

    // DATA, ACK and NAK frames
    quint8 ackNumber() const { return m_ackNumber; }

    // ACK and NAK frames only
    bool notReady() const { return m_notReady; }

    // The (de-randomized) payload of DATA frames, or the raw data of RSTACK/ERROR frames.
    QByteArray data() const { return m_data; }

    // RSTACK and ERROR frames: byte 0 = ASH version, byte 1 = reset or error code
    quint8 version() const;
    quint8 code() const;

    // Build a complete, stuffed frame including the trailing flag byte.
    static QByteArray buildData(quint8 frameNumber, quint8 ackNumber, bool retransmitted, const QByteArray &payload);
    static QByteArray buildAck(quint8 ackNumber, bool notReady = false);
    static QByteArray buildNak(quint8 ackNumber, bool notReady = false);
    static QByteArray buildRst();
    // Frames sent by the NCP. Used by the simulated NCP in the tests.
    static QByteArray buildRstAck(quint8 resetCode);
    static QByteArray buildError(quint8 errorCode);

    // Decode a frame received on the wire. The input must already be unstuffed and
    // must not contain the trailing flag byte. Returns an invalid frame on any error.
    static AshFrame decode(const QByteArray &unstuffedFrame);

    // Codec helpers
    static quint16 crc16(const QByteArray &data);
    static QByteArray randomize(const QByteArray &data);
    static QByteArray stuff(const QByteArray &data);
    static QByteArray unstuff(const QByteArray &data, bool *ok = nullptr);

    static bool isReservedByte(quint8 byte);

private:
    static QByteArray finalizeFrame(const QByteArray &controlAndData);

    Ash::FrameType m_type = Ash::FrameTypeInvalid;
    quint8 m_frameNumber = 0;
    quint8 m_ackNumber = 0;
    bool m_retransmitted = false;
    bool m_notReady = false;
    QByteArray m_data;
};

QDebug operator<<(QDebug debug, const AshFrame &frame);

#endif // ASHFRAME_H
