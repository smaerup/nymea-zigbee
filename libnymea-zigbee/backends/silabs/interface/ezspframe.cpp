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

#include "ezspframe.h"

bool EzspFrame::isResponse() const
{
    return (m_frameControl & Silabs::EzspFrameControlResponse) != 0;
}

bool EzspFrame::isCallback() const
{
    return isResponse() && (m_frameControl & Silabs::EzspFrameControlCallbackTypeMask) != 0;
}

bool EzspFrame::isAsyncCallback() const
{
    return isResponse() && (m_frameControl & Silabs::EzspFrameControlCallbackTypeMask) == Silabs::EzspFrameControlCallbackTypeAsync;
}

bool EzspFrame::callbackPending() const
{
    return isResponse() && (m_frameControl & Silabs::EzspFrameControlCallbackPending) != 0;
}

bool EzspFrame::truncated() const
{
    return isResponse() && (m_frameControl & Silabs::EzspFrameControlTruncated) != 0;
}

bool EzspFrame::overflow() const
{
    return isResponse() && (m_frameControl & Silabs::EzspFrameControlOverflow) != 0;
}

quint8 EzspFrame::networkIndex() const
{
    return (m_frameControl & Silabs::EzspFrameControlNetworkIndexMask) >> 5;
}

bool EzspFrame::usesExtendedFormat(quint8 protocolVersion)
{
    return protocolVersion >= 8;
}

QByteArray EzspFrame::buildCommand(quint8 sequenceNumber, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion, quint8 networkIndex)
{
    quint8 frameControl = static_cast<quint8>((networkIndex & 0x03) << 5);
    return buildFrame(sequenceNumber, frameControl, frameId, parameters, protocolVersion);
}

QByteArray EzspFrame::buildResponse(quint8 sequenceNumber, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion, quint8 frameControl)
{
    return buildFrame(sequenceNumber, frameControl | Silabs::EzspFrameControlResponse, frameId, parameters, protocolVersion);
}

bool EzspFrame::parse(const QByteArray &data, quint8 protocolVersion, EzspFrame *frame)
{
    if (usesExtendedFormat(protocolVersion)) {
        if (data.length() < 5)
            return false;

        // Bits 0-1 of the high frame control byte contain the frame format version
        quint8 frameControlHigh = static_cast<quint8>(data.at(2));
        if ((frameControlHigh & 0x03) != 0x01)
            return false;

        frame->m_sequenceNumber = static_cast<quint8>(data.at(0));
        frame->m_frameControl = static_cast<quint8>(data.at(1)) | (static_cast<quint16>(frameControlHigh) << 8);
        frame->m_frameId = static_cast<quint8>(data.at(3)) | (static_cast<quint16>(static_cast<quint8>(data.at(4))) << 8);
        frame->m_parameters = data.mid(5);
        return true;
    }

    if (data.length() < 3)
        return false;

    frame->m_sequenceNumber = static_cast<quint8>(data.at(0));
    frame->m_frameControl = static_cast<quint8>(data.at(1));
    frame->m_frameId = static_cast<quint8>(data.at(2));
    frame->m_parameters = data.mid(3);
    return true;
}

QByteArray EzspFrame::buildFrame(quint8 sequenceNumber, quint8 frameControl, quint16 frameId, const QByteArray &parameters, quint8 protocolVersion)
{
    QByteArray frame;
    frame.append(static_cast<char>(sequenceNumber));
    frame.append(static_cast<char>(frameControl));
    if (usesExtendedFormat(protocolVersion)) {
        // Frame format version 1, no security, no padding
        frame.append(static_cast<char>(0x01));
        frame.append(static_cast<char>(frameId & 0xFF));
        frame.append(static_cast<char>(frameId >> 8));
    } else {
        frame.append(static_cast<char>(frameId & 0xFF));
    }
    frame.append(parameters);
    return frame;
}

QDebug operator<<(QDebug debug, const EzspFrame &frame)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "EzspFrame(seq: " << frame.sequenceNumber()
                    << ", " << static_cast<Silabs::EzspFrameId>(frame.frameId());
    if (frame.isCallback()) {
        debug << ", callback";
    } else if (frame.isResponse()) {
        debug << ", response";
    } else {
        debug << ", command";
    }
    if (frame.truncated())
        debug << ", truncated";
    if (frame.overflow())
        debug << ", overflow";
    debug << ", " << frame.parameters().toHex() << ")";
    return debug;
}
