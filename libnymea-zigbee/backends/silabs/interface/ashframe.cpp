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

#include "ashframe.h"

quint8 AshFrame::version() const
{
    return m_data.length() > 0 ? static_cast<quint8>(m_data.at(0)) : 0;
}

quint8 AshFrame::code() const
{
    return m_data.length() > 1 ? static_cast<quint8>(m_data.at(1)) : 0;
}

QByteArray AshFrame::buildData(quint8 frameNumber, quint8 ackNumber, bool retransmitted, const QByteArray &payload)
{
    quint8 control = ((frameNumber & 0x07) << 4) | (ackNumber & 0x07);
    if (retransmitted)
        control |= 0x08;

    QByteArray frame;
    frame.append(static_cast<char>(control));
    frame.append(randomize(payload));
    return finalizeFrame(frame);
}

QByteArray AshFrame::buildAck(quint8 ackNumber, bool notReady)
{
    quint8 control = 0x80 | (ackNumber & 0x07);
    if (notReady)
        control |= 0x08;

    return finalizeFrame(QByteArray(1, static_cast<char>(control)));
}

QByteArray AshFrame::buildNak(quint8 ackNumber, bool notReady)
{
    quint8 control = 0xA0 | (ackNumber & 0x07);
    if (notReady)
        control |= 0x08;

    return finalizeFrame(QByteArray(1, static_cast<char>(control)));
}

QByteArray AshFrame::buildRst()
{
    return finalizeFrame(QByteArray(1, static_cast<char>(0xC0)));
}

QByteArray AshFrame::buildRstAck(quint8 resetCode)
{
    QByteArray frame;
    frame.append(static_cast<char>(0xC1));
    frame.append(static_cast<char>(Ash::ProtocolVersion));
    frame.append(static_cast<char>(resetCode));
    return finalizeFrame(frame);
}

QByteArray AshFrame::buildError(quint8 errorCode)
{
    QByteArray frame;
    frame.append(static_cast<char>(0xC2));
    frame.append(static_cast<char>(Ash::ProtocolVersion));
    frame.append(static_cast<char>(errorCode));
    return finalizeFrame(frame);
}

AshFrame AshFrame::decode(const QByteArray &unstuffedFrame)
{
    AshFrame frame;

    // Control byte + 2 bytes CRC at least
    if (unstuffedFrame.length() < 3)
        return frame;

    QByteArray content = unstuffedFrame.left(unstuffedFrame.length() - 2);
    quint16 receivedCrc = (static_cast<quint8>(unstuffedFrame.at(unstuffedFrame.length() - 2)) << 8)
            | static_cast<quint8>(unstuffedFrame.at(unstuffedFrame.length() - 1));
    if (crc16(content) != receivedCrc)
        return frame;

    quint8 control = static_cast<quint8>(content.at(0));
    QByteArray data = content.mid(1);

    if ((control & 0x80) == 0x00) {
        // DATA: 0 frmNum(3) reTx(1) ackNum(3)
        if (data.isEmpty())
            return frame;

        frame.m_type = Ash::FrameTypeData;
        frame.m_frameNumber = (control >> 4) & 0x07;
        frame.m_retransmitted = (control & 0x08) != 0;
        frame.m_ackNumber = control & 0x07;
        frame.m_data = randomize(data);
    } else if ((control & 0xE0) == 0x80) {
        // ACK: 100 res nRdy ackNum(3)
        if (!data.isEmpty())
            return frame;

        frame.m_type = Ash::FrameTypeAck;
        frame.m_notReady = (control & 0x08) != 0;
        frame.m_ackNumber = control & 0x07;
    } else if ((control & 0xE0) == 0xA0) {
        // NAK: 101 res nRdy ackNum(3)
        if (!data.isEmpty())
            return frame;

        frame.m_type = Ash::FrameTypeNak;
        frame.m_notReady = (control & 0x08) != 0;
        frame.m_ackNumber = control & 0x07;
    } else if (control == 0xC0) {
        if (!data.isEmpty())
            return frame;

        frame.m_type = Ash::FrameTypeRst;
    } else if (control == 0xC1) {
        if (data.length() != 2)
            return frame;

        frame.m_type = Ash::FrameTypeRstAck;
        frame.m_data = data;
    } else if (control == 0xC2) {
        if (data.length() != 2)
            return frame;

        frame.m_type = Ash::FrameTypeError;
        frame.m_data = data;
    }

    return frame;
}

quint16 AshFrame::crc16(const QByteArray &data)
{
    // CRC-CCITT (polynomial 0x1021), initialized with 0xFFFF, no final XOR
    quint16 crc = 0xFFFF;
    for (int i = 0; i < data.length(); i++) {
        crc ^= static_cast<quint16>(static_cast<quint8>(data.at(i))) << 8;
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 0x8000) {
                crc = static_cast<quint16>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<quint16>(crc << 1);
            }
        }
    }
    return crc;
}

QByteArray AshFrame::randomize(const QByteArray &data)
{
    // Pseudo random sequence generated by an 8 bit LFSR seeded with 0x42.
    // Applying it twice yields the original data.
    QByteArray result(data);
    quint8 random = 0x42;
    for (int i = 0; i < result.length(); i++) {
        result[i] = static_cast<char>(static_cast<quint8>(result.at(i)) ^ random);
        if (random & 0x01) {
            random = (random >> 1) ^ 0xB8;
        } else {
            random = random >> 1;
        }
    }
    return result;
}

bool AshFrame::isReservedByte(quint8 byte)
{
    switch (byte) {
    case Ash::Flag:
    case Ash::Escape:
    case Ash::Xon:
    case Ash::Xoff:
    case Ash::Substitute:
    case Ash::Cancel:
        return true;
    default:
        return false;
    }
}

QByteArray AshFrame::stuff(const QByteArray &data)
{
    QByteArray result;
    result.reserve(data.length() * 2);
    for (int i = 0; i < data.length(); i++) {
        quint8 byte = static_cast<quint8>(data.at(i));
        if (isReservedByte(byte)) {
            result.append(static_cast<char>(Ash::Escape));
            result.append(static_cast<char>(byte ^ 0x20));
        } else {
            result.append(static_cast<char>(byte));
        }
    }
    return result;
}

QByteArray AshFrame::unstuff(const QByteArray &data, bool *ok)
{
    QByteArray result;
    result.reserve(data.length());
    bool escaped = false;
    for (int i = 0; i < data.length(); i++) {
        quint8 byte = static_cast<quint8>(data.at(i));
        if (escaped) {
            result.append(static_cast<char>(byte ^ 0x20));
            escaped = false;
        } else if (byte == Ash::Escape) {
            escaped = true;
        } else {
            result.append(static_cast<char>(byte));
        }
    }

    if (ok)
        *ok = !escaped;

    return result;
}

QByteArray AshFrame::finalizeFrame(const QByteArray &controlAndData)
{
    QByteArray frame(controlAndData);
    quint16 crc = crc16(controlAndData);
    frame.append(static_cast<char>(crc >> 8));
    frame.append(static_cast<char>(crc & 0xFF));

    QByteArray result = stuff(frame);
    result.append(static_cast<char>(Ash::Flag));
    return result;
}

QDebug operator<<(QDebug debug, const AshFrame &frame)
{
    QDebugStateSaver saver(debug);
    debug.nospace();
    switch (frame.type()) {
    case Ash::FrameTypeData:
        debug << "AshFrame(DATA, frmNum: " << frame.frameNumber() << ", ackNum: " << frame.ackNumber();
        if (frame.retransmitted())
            debug << ", reTx";
        debug << ", " << frame.data().toHex() << ")";
        break;
    case Ash::FrameTypeAck:
        debug << "AshFrame(ACK, ackNum: " << frame.ackNumber() << (frame.notReady() ? ", nRdy" : "") << ")";
        break;
    case Ash::FrameTypeNak:
        debug << "AshFrame(NAK, ackNum: " << frame.ackNumber() << (frame.notReady() ? ", nRdy" : "") << ")";
        break;
    case Ash::FrameTypeRst:
        debug << "AshFrame(RST)";
        break;
    case Ash::FrameTypeRstAck:
        debug << "AshFrame(RSTACK, version: " << frame.version() << ", reset code: 0x" << Qt::hex << frame.code() << ")";
        break;
    case Ash::FrameTypeError:
        debug << "AshFrame(ERROR, version: " << frame.version() << ", error code: 0x" << Qt::hex << frame.code() << ")";
        break;
    case Ash::FrameTypeInvalid:
        debug << "AshFrame(invalid)";
        break;
    }
    return debug;
}
