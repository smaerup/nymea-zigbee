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

#include "simulatedncp.h"

#include <QDataStream>
#include <QIODevice>

#include <fcntl.h>
#include <pty.h>
#include <termios.h>
#include <unistd.h>

SimulatedNcp::SimulatedNcp(QObject *parent) :
    QObject(parent)
{

}

SimulatedNcp::~SimulatedNcp()
{
    if (m_ptyMaster >= 0)
        ::close(m_ptyMaster);
}

QString SimulatedNcp::openPty()
{
    int master = -1;
    int slave = -1;
    char name[256];
    if (openpty(&master, &slave, name, nullptr, nullptr) < 0)
        return QString();

    // Raw mode on the slave so the line discipline doesn't touch our binary data
    struct termios tio;
    tcgetattr(slave, &tio);
    cfmakeraw(&tio);
    tcsetattr(slave, TCSANOW, &tio);
    // Keep the slave open until the host opened it, otherwise the master reports EIO
    // in between. Leaking one fd per test is fine.

    fcntl(master, F_SETFL, fcntl(master, F_GETFL) | O_NONBLOCK);
    m_ptyMaster = master;

    m_notifier = new QSocketNotifier(master, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this](){
        char buffer[512];
        ssize_t count = 0;
        while ((count = ::read(m_ptyMaster, buffer, sizeof(buffer))) > 0) {
            processReceivedData(QByteArray(buffer, static_cast<int>(count)));
        }
    });

    return QString::fromLocal8Bit(name);
}

void SimulatedNcp::setCommandHandler(Silabs::EzspFrameId frameId, CommandHandler handler)
{
    m_handlers.insert(frameId, handler);
}

bool SimulatedNcp::versionAccepted() const
{
    return m_versionAccepted;
}

QList<EzspFrame> SimulatedNcp::receivedCommands() const
{
    return m_receivedCommands;
}

int SimulatedNcp::receivedRetransmissions() const
{
    return m_receivedRetransmissions;
}

int SimulatedNcp::receivedAcks() const
{
    return m_receivedAcks;
}

int SimulatedNcp::receivedNaks() const
{
    return m_receivedNaks;
}

quint8 SimulatedNcp::lastAckNumberFromHost() const
{
    return m_lastAckNumberFromHost;
}

void SimulatedNcp::sendCallback(Silabs::EzspFrameId frameId, const QByteArray &parameters)
{
    quint8 frameControl = Silabs::EzspFrameControlResponse | Silabs::EzspFrameControlCallbackTypeAsync;
    sendEzsp(EzspFrame::buildResponse(0, frameId, parameters, m_acceptedVersion, frameControl));
}

void SimulatedNcp::sendRawDataFrame(quint8 frameNumber, bool retransmitted, const QByteArray &ezspFrame)
{
    write(AshFrame::buildData(frameNumber, m_expectedFrameNumber, retransmitted, ezspFrame));
}

void SimulatedNcp::sendRstAck(quint8 code)
{
    m_nextFrameNumber = 0;
    m_expectedFrameNumber = 0;
    m_versionAccepted = false;
    m_acceptedVersion = 0;
    write(AshFrame::buildRstAck(code));
}

void SimulatedNcp::sendError(quint8 code)
{
    write(AshFrame::buildError(code));
}

void SimulatedNcp::sendRawBytes(const QByteArray &data)
{
    write(data);
}

quint8 SimulatedNcp::nextFrameNumber() const
{
    return m_nextFrameNumber;
}

void SimulatedNcp::processReceivedData(const QByteArray &data)
{
    if (rawReceiver) {
        rawReceiver(data);
        return;
    }

    for (int i = 0; i < data.length(); i++) {
        quint8 byte = static_cast<quint8>(data.at(i));
        if (byte == Ash::Cancel) {
            m_buffer.clear();
        } else if (byte == Ash::Flag) {
            if (!m_buffer.isEmpty()) {
                AshFrame frame = AshFrame::decode(AshFrame::unstuff(m_buffer));
                if (frame.isValid()) {
                    handleFrame(frame);
                } else {
                    write(AshFrame::buildNak(m_expectedFrameNumber));
                }
            }
            m_buffer.clear();
        } else {
            m_buffer.append(static_cast<char>(byte));
        }
    }
}

void SimulatedNcp::write(const QByteArray &data)
{
    if (m_ptyMaster >= 0) {
        ssize_t written = ::write(m_ptyMaster, data.constData(), static_cast<size_t>(data.length()));
        Q_UNUSED(written)
    }
    emit writeRequested(data);
}

void SimulatedNcp::handleFrame(const AshFrame &frame)
{
    switch (frame.type()) {
    case Ash::FrameTypeRst:
        if (respondToReset)
            sendRstAck(resetCode);
        break;
    case Ash::FrameTypeAck:
        m_receivedAcks++;
        m_lastAckNumberFromHost = frame.ackNumber();
        break;
    case Ash::FrameTypeNak:
        m_receivedNaks++;
        m_lastAckNumberFromHost = frame.ackNumber();
        break;
    case Ash::FrameTypeData:
        m_lastAckNumberFromHost = frame.ackNumber();
        if (frame.retransmitted())
            m_receivedRetransmissions++;

        if (dropHostFrames > 0) {
            dropHostFrames--;
            return;
        }

        if (nakHostFrames > 0) {
            nakHostFrames--;
            write(AshFrame::buildNak(m_expectedFrameNumber));
            return;
        }

        if (frame.frameNumber() != m_expectedFrameNumber) {
            // Duplicate, ACK again
            write(AshFrame::buildAck(m_expectedFrameNumber));
            return;
        }

        m_expectedFrameNumber = (m_expectedFrameNumber + 1) & 0x07;
        write(AshFrame::buildAck(m_expectedFrameNumber));
        handleEzspFrame(frame.data());
        break;
    default:
        break;
    }
}

void SimulatedNcp::handleEzspFrame(const QByteArray &data)
{
    // Until a version has been accepted, the NCP only understands the legacy format, except for
    // the version command in the extended format, which the host sends after the first negotiation.
    quint8 parseVersion = m_acceptedVersion;
    if (!m_versionAccepted) {
        parseVersion = (data.length() >= 6 && static_cast<quint8>(data.at(2)) == 0x01) ? 8 : 4;
    }

    EzspFrame frame;
    if (!EzspFrame::parse(data, parseVersion, &frame))
        return;

    m_receivedCommands.append(frame);
    emit commandReceived(frame);

    if (frame.frameId() == Silabs::EzspFrameIdVersion) {
        quint8 desired = frame.parameters().isEmpty() ? 0 : static_cast<quint8>(frame.parameters().at(0));
        if (desired == ezspVersion) {
            m_versionAccepted = true;
            m_acceptedVersion = ezspVersion;
        }

        QByteArray response;
        QDataStream stream(&response, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream << ezspVersion << stackType << stackVersion;
        sendEzsp(EzspFrame::buildResponse(frame.sequenceNumber(), frame.frameId(), response, parseVersion));
        return;
    }

    if (!m_versionAccepted) {
        // EZSP_ERROR_VERSION_NOT_SET
        sendEzsp(EzspFrame::buildResponse(frame.sequenceNumber(), Silabs::EzspFrameIdInvalidCommand,
                                          QByteArray(1, static_cast<char>(Silabs::EzspStatusErrorVersionNotSet)), parseVersion));
        return;
    }

    if (frame.frameId() == Silabs::EzspFrameIdEcho) {
        // echo: uint8 length + data -> uint8 length + data
        sendEzsp(EzspFrame::buildResponse(frame.sequenceNumber(), frame.frameId(), frame.parameters(), m_acceptedVersion));
        return;
    }

    if (m_handlers.contains(frame.frameId())) {
        QByteArray response = m_handlers.value(frame.frameId())(frame.parameters());
        sendEzsp(EzspFrame::buildResponse(frame.sequenceNumber(), frame.frameId(), response, m_acceptedVersion));
        return;
    }

    sendEzsp(EzspFrame::buildResponse(frame.sequenceNumber(), Silabs::EzspFrameIdInvalidCommand,
                                      QByteArray(1, static_cast<char>(Silabs::EzspStatusErrorInvalidFrameId)), m_acceptedVersion));
}

void SimulatedNcp::sendEzsp(const QByteArray &ezspFrame)
{
    write(AshFrame::buildData(m_nextFrameNumber, m_expectedFrameNumber, false, ezspFrame));
    m_nextFrameNumber = (m_nextFrameNumber + 1) & 0x07;
}
