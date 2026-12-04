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

#include "ashprotocol.h"
#include "loggingcategory.h"

AshProtocol::AshProtocol(QObject *parent) :
    QObject(parent)
{
    m_ackTimer = new QTimer(this);
    m_ackTimer->setSingleShot(true);
    connect(m_ackTimer, &QTimer::timeout, this, &AshProtocol::onAckTimeout);

    m_resetTimer = new QTimer(this);
    m_resetTimer->setSingleShot(true);
    m_resetTimer->setInterval(ResetTimeout);
    connect(m_resetTimer, &QTimer::timeout, this, &AshProtocol::onResetTimeout);
}

AshProtocol::State AshProtocol::state() const
{
    return m_state;
}

bool AshProtocol::connected() const
{
    return m_state == StateConnected;
}

int AshProtocol::windowSize() const
{
    return m_windowSize;
}

void AshProtocol::setWindowSize(int windowSize)
{
    m_windowSize = qBound(1, windowSize, 7);
}

int AshProtocol::ackTimeout() const
{
    return m_ackTimeout;
}

int AshProtocol::pendingFrameCount() const
{
    return m_unackedFrames.count() + m_transmitQueue.count();
}

void AshProtocol::reset()
{
    qCDebug(dcZigbeeInterface()) << "ASH: resetting link";
    clearState();
    m_resetAttempts = 0;
    setState(StateResetting);
    sendResetRequest();
}

void AshProtocol::close()
{
    clearState();
    setState(StateDisconnected);
}

bool AshProtocol::sendData(const QByteArray &payload)
{
    if (m_state != StateConnected) {
        qCWarning(dcZigbeeInterface()) << "ASH: cannot send data, the link is not connected";
        return false;
    }

    if (payload.isEmpty() || payload.length() > MaxDataLength) {
        qCWarning(dcZigbeeInterface()) << "ASH: invalid DATA frame length" << payload.length();
        return false;
    }

    m_transmitQueue.enqueue(payload);
    transmitPending();
    return true;
}

void AshProtocol::processReceivedData(const QByteArray &data)
{
    for (int i = 0; i < data.length(); i++) {
        quint8 byte = static_cast<quint8>(data.at(i));
        switch (byte) {
        case Ash::Cancel:
            // Terminates a frame in progress
            m_receiveBuffer.clear();
            m_receiveBufferCorrupted = false;
            break;
        case Ash::Substitute:
            // Replaces a byte received with a low level communication error. Discard until the next flag.
            m_receiveBufferCorrupted = true;
            break;
        case Ash::Xon:
        case Ash::Xoff:
            // Only relevant with software flow control, which we don't use.
            break;
        case Ash::Flag: {
            if (m_receiveBufferCorrupted) {
                qCDebug(dcZigbeeInterface()) << "ASH: discarding corrupted frame";
                handleInvalidFrame();
            } else if (!m_receiveBuffer.isEmpty()) {
                qCDebug(dcZigbeeInterfaceTraffic()) << "ASH <--" << m_receiveBuffer.toHex();
                bool ok = false;
                QByteArray unstuffed = AshFrame::unstuff(m_receiveBuffer, &ok);
                AshFrame frame = ok ? AshFrame::decode(unstuffed) : AshFrame();
                if (frame.isValid()) {
                    handleFrame(frame);
                } else {
                    qCDebug(dcZigbeeInterface()) << "ASH: received invalid frame" << m_receiveBuffer.toHex();
                    handleInvalidFrame();
                }
            }
            m_receiveBuffer.clear();
            m_receiveBufferCorrupted = false;
            break;
        }
        default:
            if (m_receiveBuffer.length() >= MaxReceiveBufferSize) {
                qCWarning(dcZigbeeInterface()) << "ASH: receive buffer overflow, discarding data";
                m_receiveBuffer.clear();
                m_receiveBufferCorrupted = true;
            }
            m_receiveBuffer.append(static_cast<char>(byte));
            break;
        }
    }
}

void AshProtocol::onAckTimeout()
{
    if (m_state != StateConnected || m_unackedFrames.isEmpty())
        return;

    m_consecutiveTimeouts++;
    updateAckTimeout(m_ackTimeout * 2);
    qCDebug(dcZigbeeInterface()) << "ASH: ACK timeout" << m_consecutiveTimeouts << "of" << MaxAckTimeouts << "new timeout" << m_ackTimeout << "ms";

    if (m_consecutiveTimeouts >= MaxAckTimeouts) {
        qCWarning(dcZigbeeInterface()) << "ASH: exceeded maximum ACK timeout count. The NCP is not responding.";
        failLink(Silabs::EzspStatusAshErrorTimeouts, Silabs::NcpResetCodeExceededMaximumAckTimeoutCount);
        return;
    }

    retransmitFrom(m_unackedFrames.first().frameNumber);
}

void AshProtocol::onResetTimeout()
{
    if (m_state != StateResetting)
        return;

    m_resetAttempts++;
    if (m_resetAttempts >= MaxResetAttempts) {
        qCWarning(dcZigbeeInterface()) << "ASH: NCP did not respond to" << m_resetAttempts << "reset requests";
        failLink(Silabs::EzspStatusAshErrorResetFail);
        return;
    }

    qCDebug(dcZigbeeInterface()) << "ASH: no RSTACK received, retrying reset" << m_resetAttempts;
    sendResetRequest();
}

void AshProtocol::setState(State state)
{
    if (m_state == state)
        return;

    m_state = state;
    emit stateChanged(m_state);
}

void AshProtocol::handleFrame(const AshFrame &frame)
{
    qCDebug(dcZigbeeInterfaceTraffic()) << "ASH <--" << frame;

    switch (frame.type()) {
    case Ash::FrameTypeRstAck: {
        if (frame.version() != Ash::ProtocolVersion) {
            qCWarning(dcZigbeeInterface()) << "ASH: unsupported protocol version" << frame.version();
            failLink(Silabs::EzspStatusAshErrorVersion, frame.code());
            return;
        }

        Silabs::NcpResetCode resetCode = static_cast<Silabs::NcpResetCode>(frame.code());
        if (m_state == StateResetting) {
            m_resetTimer->stop();
            clearState();
            setState(StateConnected);
            qCDebug(dcZigbeeInterface()) << "ASH: link connected. NCP reset reason:" << resetCode;
            emit connectionEstablished(resetCode);
        } else if (m_state == StateConnected) {
            qCWarning(dcZigbeeInterface()) << "ASH: unexpected RSTACK, the NCP has been reset:" << resetCode;
            failLink(Silabs::EzspStatusAshErrorNcpReset, frame.code());
        }
        return;
    }
    case Ash::FrameTypeError:
        qCWarning(dcZigbeeInterface()) << "ASH: NCP entered the FAILED state, error code" << static_cast<Silabs::NcpResetCode>(frame.code());
        failLink(Silabs::EzspStatusAshNcpFatalError, frame.code());
        return;
    case Ash::FrameTypeRst:
        // The host never receives RST frames
        return;
    default:
        break;
    }

    if (m_state != StateConnected) {
        // Ignore anything but RSTACK while not connected
        return;
    }

    switch (frame.type()) {
    case Ash::FrameTypeData:
        if (frame.frameNumber() == m_expectedFrameNumber) {
            m_rejectCondition = false;
            m_expectedFrameNumber = (m_expectedFrameNumber + 1) & 0x07;
            handleAckNumber(frame.ackNumber());
            emit writeRequested(AshFrame::buildAck(m_expectedFrameNumber));
            emit dataReceived(frame.data());
        } else if (frame.retransmitted()) {
            // A retransmission of a frame we already received (our ACK got lost). Acknowledge again and drop it.
            handleAckNumber(frame.ackNumber());
            emit writeRequested(AshFrame::buildAck(m_expectedFrameNumber));
        } else {
            qCDebug(dcZigbeeInterface()) << "ASH: out of sequence DATA frame" << frame.frameNumber() << "expected" << m_expectedFrameNumber;
            handleAckNumber(frame.ackNumber());
            if (!m_rejectCondition) {
                m_rejectCondition = true;
                emit writeRequested(AshFrame::buildNak(m_expectedFrameNumber));
            }
        }
        break;
    case Ash::FrameTypeAck:
        handleAckNumber(frame.ackNumber());
        break;
    case Ash::FrameTypeNak:
        handleAckNumber(frame.ackNumber());
        if (!m_unackedFrames.isEmpty() && m_unackedFrames.first().frameNumber == frame.ackNumber()) {
            qCDebug(dcZigbeeInterface()) << "ASH: NAK received, retransmitting from frame" << frame.ackNumber();
            retransmitFrom(frame.ackNumber());
        }
        break;
    default:
        break;
    }

    transmitPending();
}

void AshProtocol::handleAckNumber(quint8 ackNumber)
{
    if (m_unackedFrames.isEmpty())
        return;

    // The ackNumber is the number of the next frame the NCP expects. It acknowledges all frames
    // up to ackNumber - 1. It is valid if it lies within [oldest unacked + 1, next frame number].
    quint8 oldest = m_unackedFrames.first().frameNumber;
    int acknowledgedCount = (ackNumber - oldest) & 0x07;
    if (acknowledgedCount == 0)
        return;

    if (acknowledgedCount > m_unackedFrames.count()) {
        qCDebug(dcZigbeeInterface()) << "ASH: ignoring invalid ackNum" << ackNumber;
        return;
    }

    bool retransmitted = false;
    for (int i = 0; i < acknowledgedCount; i++) {
        PendingFrame frame = m_unackedFrames.takeFirst();
        retransmitted |= frame.retransmitted;
    }

    // Only adapt the timeout from frames that were not retransmitted (Karn's algorithm)
    if (!retransmitted && m_ackStopwatch.isValid()) {
        int delta = static_cast<int>(m_ackStopwatch.elapsed());
        updateAckTimeout((7 * m_ackTimeout) / 8 + delta / 2);
    }
    m_consecutiveTimeouts = 0;

    if (m_unackedFrames.isEmpty()) {
        m_ackTimer->stop();
        m_ackStopwatch.invalidate();
    } else {
        restartAckTimer();
    }
}

void AshProtocol::handleInvalidFrame()
{
    if (m_state != StateConnected)
        return;

    if (!m_rejectCondition) {
        m_rejectCondition = true;
        emit writeRequested(AshFrame::buildNak(m_expectedFrameNumber));
    }
}

void AshProtocol::retransmitFrom(quint8 frameNumber)
{
    bool found = false;
    for (int i = 0; i < m_unackedFrames.count(); i++) {
        if (m_unackedFrames.at(i).frameNumber == frameNumber)
            found = true;

        if (found) {
            m_unackedFrames[i].retransmitted = true;
            writeDataFrame(m_unackedFrames[i]);
        }
    }

    if (found)
        restartAckTimer();
}

void AshProtocol::transmitPending()
{
    while (m_state == StateConnected && !m_transmitQueue.isEmpty() && m_unackedFrames.count() < m_windowSize) {
        PendingFrame frame;
        frame.frameNumber = m_nextFrameNumber;
        frame.payload = m_transmitQueue.dequeue();
        m_nextFrameNumber = (m_nextFrameNumber + 1) & 0x07;
        m_unackedFrames.append(frame);
        writeDataFrame(m_unackedFrames.last());
        if (!m_ackTimer->isActive())
            restartAckTimer();
    }
}

void AshProtocol::writeDataFrame(PendingFrame &frame)
{
    QByteArray data = AshFrame::buildData(frame.frameNumber, m_expectedFrameNumber, frame.retransmitted, frame.payload);
    qCDebug(dcZigbeeInterfaceTraffic()) << "ASH -->" << "DATA frmNum:" << frame.frameNumber << "ackNum:" << m_expectedFrameNumber
                                         << (frame.retransmitted ? "reTx" : "") << frame.payload.toHex();
    emit writeRequested(data);
}

void AshProtocol::restartAckTimer()
{
    m_ackStopwatch.start();
    m_ackTimer->start(m_ackTimeout);
}

void AshProtocol::updateAckTimeout(int newTimeout)
{
    m_ackTimeout = qBound(AckTimeoutMin, newTimeout, AckTimeoutMax);
}

void AshProtocol::sendResetRequest()
{
    // The CANCEL byte discards anything the NCP may have received so far
    QByteArray data;
    data.append(static_cast<char>(Ash::Cancel));
    data.append(AshFrame::buildRst());
    qCDebug(dcZigbeeInterfaceTraffic()) << "ASH --> RST" << data.toHex();
    emit writeRequested(data);
    m_resetTimer->start();
}

void AshProtocol::failLink(Silabs::EzspStatus reason, quint8 ncpCode)
{
    clearState();
    setState(StateDisconnected);
    emit linkFailed(reason, ncpCode);
}

void AshProtocol::clearState()
{
    m_ackTimer->stop();
    m_resetTimer->stop();
    m_ackStopwatch.invalidate();
    m_receiveBuffer.clear();
    m_receiveBufferCorrupted = false;
    m_unackedFrames.clear();
    m_transmitQueue.clear();
    m_nextFrameNumber = 0;
    m_expectedFrameNumber = 0;
    m_rejectCondition = false;
    m_ackTimeout = AckTimeoutInitial;
    m_consecutiveTimeouts = 0;
}
