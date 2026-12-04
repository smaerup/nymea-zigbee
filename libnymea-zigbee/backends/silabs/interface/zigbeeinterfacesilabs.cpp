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

#include "zigbeeinterfacesilabs.h"
#include "loggingcategory.h"

#include <QDataStream>

ZigbeeInterfaceSilabs::ZigbeeInterfaceSilabs(QObject *parent) :
    QObject(parent)
{
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(5000);
    connect(m_reconnectTimer, &QTimer::timeout, this, &ZigbeeInterfaceSilabs::onReconnectTimeout);

    m_ash = new AshProtocol(this);
    connect(m_ash, &AshProtocol::writeRequested, this, &ZigbeeInterfaceSilabs::onAshWriteRequested);
    connect(m_ash, &AshProtocol::connectionEstablished, this, &ZigbeeInterfaceSilabs::onAshConnectionEstablished);
    connect(m_ash, &AshProtocol::dataReceived, this, &ZigbeeInterfaceSilabs::onAshDataReceived);
    connect(m_ash, &AshProtocol::linkFailed, this, &ZigbeeInterfaceSilabs::onAshLinkFailed);
}

ZigbeeInterfaceSilabs::~ZigbeeInterfaceSilabs()
{
    abortAllCommands(Silabs::EzspStatusAshCancelled);
}

bool ZigbeeInterfaceSilabs::available() const
{
    return m_available;
}

QString ZigbeeInterfaceSilabs::serialPort() const
{
    return m_serialPort ? m_serialPort->portName() : QString();
}

quint8 ZigbeeInterfaceSilabs::protocolVersion() const
{
    return m_protocolVersion;
}

quint8 ZigbeeInterfaceSilabs::stackType() const
{
    return m_stackType;
}

quint16 ZigbeeInterfaceSilabs::stackVersion() const
{
    return m_stackVersion;
}

QString ZigbeeInterfaceSilabs::stackVersionString() const
{
    return Silabs::ezspVersionString(m_stackVersion);
}

Silabs::NcpResetCode ZigbeeInterfaceSilabs::lastResetCode() const
{
    return m_lastResetCode;
}

AshProtocol *ZigbeeInterfaceSilabs::ash() const
{
    return m_ash;
}

ZigbeeInterfaceSilabsReply *ZigbeeInterfaceSilabs::sendCommand(Silabs::EzspFrameId frameId, const QByteArray &payload, int timeout)
{
    if (!m_available) {
        qCWarning(dcZigbeeInterface()) << "Cannot send" << frameId << "the interface is not available";
        ZigbeeInterfaceSilabsReply *reply = new ZigbeeInterfaceSilabsReply(frameId, payload, this, timeout);
        // Finish asynchronously so the caller has a chance to connect to the finished signal
        QTimer::singleShot(0, reply, [reply](){ reply->finish(Silabs::EzspStatusNotConnected); });
        return reply;
    }

    return enqueueCommand(frameId, payload, timeout);
}

bool ZigbeeInterfaceSilabs::enable(const QString &serialPort, qint32 baudrate, bool hardwareFlowControl)
{
    qCDebug(dcZigbeeInterface()) << "Starting EZSP UART interface" << serialPort << baudrate << (hardwareFlowControl ? "RTS/CTS" : "no flow control");

    if (m_serialPort) {
        m_ash->close();
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
    }

    m_serialPort = new QSerialPort(serialPort, this);
    m_serialPort->setBaudRate(baudrate);
    m_serialPort->setDataBits(QSerialPort::Data8);
    m_serialPort->setStopBits(QSerialPort::OneStop);
    m_serialPort->setParity(QSerialPort::NoParity);
    m_serialPort->setFlowControl(hardwareFlowControl ? QSerialPort::HardwareControl : QSerialPort::NoFlowControl);

    connect(m_serialPort, &QSerialPort::readyRead, this, &ZigbeeInterfaceSilabs::onReadyRead);
    connect(m_serialPort, &QSerialPort::errorOccurred, this, &ZigbeeInterfaceSilabs::onError);

    if (!m_serialPort->open(QSerialPort::ReadWrite)) {
        qCWarning(dcZigbeeInterface()) << "Could not open serial port" << serialPort << baudrate << m_serialPort->errorString();
        m_reconnectTimer->start();
        return false;
    }

    qCDebug(dcZigbeeInterface()) << "Serial port opened successfully" << serialPort << baudrate;
    m_serialPort->clear();
    m_ash->reset();
    return true;
}

void ZigbeeInterfaceSilabs::reconnectController()
{
    if (!m_serialPort)
        return;

    QString portName = m_serialPort->portName();
    qint32 baudrate = m_serialPort->baudRate();
    bool hardwareFlowControl = m_serialPort->flowControl() == QSerialPort::HardwareControl;

    m_ash->close();
    setAvailable(false);
    abortAllCommands(Silabs::EzspStatusNotConnected);

    if (m_serialPort->isOpen())
        m_serialPort->close();

    delete m_serialPort;
    m_serialPort = nullptr;

    enable(portName, baudrate, hardwareFlowControl);
}

void ZigbeeInterfaceSilabs::resetNcp()
{
    if (!m_serialPort || !m_serialPort->isOpen())
        return;

    qCDebug(dcZigbeeInterface()) << "Resetting NCP";
    setAvailable(false);
    abortAllCommands(Silabs::EzspStatusAshCancelled);
    m_ash->reset();
}

void ZigbeeInterfaceSilabs::disable()
{
    m_reconnectTimer->stop();
    m_ash->close();
    abortAllCommands(Silabs::EzspStatusNotConnected);

    if (m_serialPort) {
        if (m_serialPort->isOpen())
            m_serialPort->close();

        delete m_serialPort;
        m_serialPort = nullptr;
    }

    setAvailable(false);
    qCDebug(dcZigbeeInterface()) << "Interface disabled";
}

void ZigbeeInterfaceSilabs::onReconnectTimeout()
{
    if (!m_serialPort)
        return;

    if (!m_serialPort->isOpen()) {
        qCDebug(dcZigbeeInterface()) << "Reconnecting to serial port" << m_serialPort->portName();
        if (!m_serialPort->open(QSerialPort::ReadWrite)) {
            qCDebug(dcZigbeeInterface()) << "Reconnecting failed" << m_serialPort->portName() << m_serialPort->errorString();
            m_reconnectTimer->start();
            return;
        }
        m_serialPort->clear();
    }

    qCDebug(dcZigbeeInterface()) << "Trying to reconnect to the NCP";
    m_ash->reset();
}

void ZigbeeInterfaceSilabs::onReadyRead()
{
    m_ash->processReceivedData(m_serialPort->readAll());
}

void ZigbeeInterfaceSilabs::onError(QSerialPort::SerialPortError error)
{
    if (error != QSerialPort::NoError && m_serialPort->isOpen()) {
        qCWarning(dcZigbeeInterface()) << "Serial port error:" << error << m_serialPort->errorString();
        m_ash->close();
        setAvailable(false);
        abortAllCommands(Silabs::EzspStatusNotConnected);
        m_serialPort->close();
        m_reconnectTimer->start();
    }
}

void ZigbeeInterfaceSilabs::onAshWriteRequested(const QByteArray &data)
{
    if (!m_serialPort || !m_serialPort->isOpen()) {
        qCWarning(dcZigbeeInterface()) << "Cannot write data, the serial port is not open";
        return;
    }

    if (m_serialPort->write(data) < 0) {
        qCWarning(dcZigbeeInterface()) << "Could not write data to serial port" << m_serialPort->errorString();
    }
}

void ZigbeeInterfaceSilabs::onAshConnectionEstablished(Silabs::NcpResetCode resetCode)
{
    m_lastResetCode = resetCode;
    m_reconnectTimer->stop();

    // The very first command must be the version command in the legacy frame format.
    // We ask for version 4, the NCP will answer with the version it actually supports.
    m_protocolVersion = 4;
    m_sequenceNumber = 0;
    negotiateVersion(4, false);
}

void ZigbeeInterfaceSilabs::negotiateVersion(quint8 desiredVersion, bool finalAttempt)
{
    m_negotiating = true;

    QByteArray payload(1, static_cast<char>(desiredVersion));
    ZigbeeInterfaceSilabsReply *reply = enqueueCommand(Silabs::EzspFrameIdVersion, payload, 3000);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply, finalAttempt](){
        if (reply->status() != Silabs::EzspStatusSuccess || reply->responsePayload().length() < 4) {
            qCWarning(dcZigbeeInterface()) << "EZSP version negotiation failed:" << reply->status() << reply->responsePayload().toHex();
            m_negotiating = false;
            if (reply->status() != Silabs::EzspStatusAshCancelled) {
                m_ash->close();
                m_reconnectTimer->start();
            }
            return;
        }

        QDataStream stream(reply->responsePayload());
        stream.setByteOrder(QDataStream::LittleEndian);
        quint8 version = 0; quint8 stackType = 0; quint16 stackVersion = 0;
        stream >> version >> stackType >> stackVersion;

        if (version < SILABS_EZSP_MIN_PROTOCOL_VERSION) {
            qCWarning(dcZigbeeInterface()) << "The NCP speaks EZSP version" << version << "which is too old. Version"
                                           << SILABS_EZSP_MIN_PROTOCOL_VERSION << "or newer is required. Please update the NCP firmware.";
            m_negotiating = false;
            m_ash->close();
            emit ncpFailure(Silabs::EzspStatusErrorVersionNotSet);
            return;
        }

        if (version != m_protocolVersion) {
            if (finalAttempt) {
                qCWarning(dcZigbeeInterface()) << "The NCP did not accept EZSP version" << m_protocolVersion << "but replied with" << version;
                m_negotiating = false;
                m_ash->close();
                m_reconnectTimer->start();
                return;
            }

            if (version > SILABS_EZSP_MAX_PROTOCOL_VERSION) {
                qCWarning(dcZigbeeInterface()) << "The NCP speaks EZSP version" << version << "which is newer than the latest tested version"
                                               << SILABS_EZSP_MAX_PROTOCOL_VERSION << ". Trying anyway.";
            }

            qCDebug(dcZigbeeInterface()) << "Switching to EZSP protocol version" << version;
            m_protocolVersion = version;
            negotiateVersion(version, true);
            return;
        }

        m_negotiating = false;
        m_stackType = stackType;
        m_stackVersion = stackVersion;
        qCDebug(dcZigbeeInterface()) << "EZSP protocol version" << m_protocolVersion << "stack type" << m_stackType << "stack version" << stackVersionString();
        setAvailable(true);
        sendNextCommand();
    });
}

void ZigbeeInterfaceSilabs::onAshDataReceived(const QByteArray &data)
{
    EzspFrame frame;
    if (!EzspFrame::parse(data, m_protocolVersion, &frame)) {
        qCWarning(dcZigbeeInterface()) << "Could not parse EZSP frame" << data.toHex();
        return;
    }

    qCDebug(dcZigbeeInterfaceTraffic()) << "EZSP <--" << frame;

    if (!frame.isResponse()) {
        qCWarning(dcZigbeeInterface()) << "Received EZSP frame in the wrong direction" << frame;
        return;
    }

    if (frame.truncated())
        qCWarning(dcZigbeeInterface()) << "The NCP truncated the response" << frame;

    if (frame.overflow())
        qCWarning(dcZigbeeInterface()) << "The NCP ran out of memory, a callback may have been lost.";

    if (frame.isCallback()) {
        emit callbackReceived(static_cast<Silabs::EzspFrameId>(frame.frameId()), frame.parameters());
        return;
    }

    if (m_currentReply.isNull() || m_currentReply->sequenceNumber() != frame.sequenceNumber()) {
        qCWarning(dcZigbeeInterface()) << "Received unexpected EZSP response, probably for a timed out command:" << frame;
        return;
    }

    ZigbeeInterfaceSilabsReply *reply = m_currentReply;
    m_currentReply.clear();

    if (frame.frameId() == Silabs::EzspFrameIdInvalidCommand) {
        Silabs::EzspStatus status = frame.parameters().isEmpty() ? Silabs::EzspStatusErrorInvalidFrameId
                                                                 : static_cast<Silabs::EzspStatus>(static_cast<quint8>(frame.parameters().at(0)));
        qCWarning(dcZigbeeInterface()) << "The NCP rejected" << reply->frameId() << "as invalid command:" << status;
        reply->finish(status);
    } else if (frame.frameId() != reply->frameId()) {
        qCWarning(dcZigbeeInterface()) << "Response frame id" << frame.frameId() << "does not match the request" << reply->frameId();
        reply->finish(Silabs::EzspStatusErrorInvalidFrameId, frame.parameters());
    } else {
        reply->finish(Silabs::EzspStatusSuccess, frame.parameters());
    }

    sendNextCommand();
}

void ZigbeeInterfaceSilabs::onAshLinkFailed(Silabs::EzspStatus reason, quint8 ncpCode)
{
    qCWarning(dcZigbeeInterface()) << "Link to the NCP failed:" << reason << "NCP code:" << ncpCode;
    m_negotiating = false;
    setAvailable(false);
    abortAllCommands(reason);
    emit ncpFailure(reason);
    m_reconnectTimer->start();
}

void ZigbeeInterfaceSilabs::setAvailable(bool available)
{
    if (m_available == available)
        return;

    m_available = available;
    emit availableChanged(m_available);
}

ZigbeeInterfaceSilabsReply *ZigbeeInterfaceSilabs::enqueueCommand(Silabs::EzspFrameId frameId, const QByteArray &payload, int timeout)
{
    ZigbeeInterfaceSilabsReply *reply = new ZigbeeInterfaceSilabsReply(frameId, payload, this, timeout);
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [this, reply](){
        // On timeout or abort, move on with the next command
        if (m_currentReply == reply) {
            m_currentReply.clear();
            QTimer::singleShot(0, this, &ZigbeeInterfaceSilabs::sendNextCommand);
        }
    });

    m_commandQueue.enqueue(reply);
    sendNextCommand();
    return reply;
}

void ZigbeeInterfaceSilabs::sendNextCommand()
{
    if (!m_currentReply.isNull() || !m_ash->connected())
        return;

    while (!m_commandQueue.isEmpty()) {
        QPointer<ZigbeeInterfaceSilabsReply> reply = m_commandQueue.dequeue();
        if (reply.isNull() || reply->m_finished)
            continue;

        // While negotiating the version only the version command may be sent
        if (m_negotiating && reply->frameId() != Silabs::EzspFrameIdVersion) {
            m_commandQueue.prepend(reply);
            return;
        }

        reply->m_sequenceNumber = m_sequenceNumber++;
        QByteArray frame = EzspFrame::buildCommand(reply->sequenceNumber(), reply->frameId(), reply->requestPayload(), m_protocolVersion);
        qCDebug(dcZigbeeInterfaceTraffic()) << "EZSP -->" << reply->frameId() << "seq:" << reply->sequenceNumber() << reply->requestPayload().toHex();
        if (!m_ash->sendData(frame)) {
            reply->finish(Silabs::EzspStatusNotConnected);
            continue;
        }

        m_currentReply = reply;
        reply->startTimer();
        return;
    }
}

void ZigbeeInterfaceSilabs::abortAllCommands(Silabs::EzspStatus status)
{
    QPointer<ZigbeeInterfaceSilabsReply> current = m_currentReply;
    m_currentReply.clear();
    if (!current.isNull())
        current->finish(status);

    while (!m_commandQueue.isEmpty()) {
        QPointer<ZigbeeInterfaceSilabsReply> reply = m_commandQueue.dequeue();
        if (!reply.isNull())
            reply->finish(status);
    }
}
