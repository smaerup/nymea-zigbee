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


#include "geckobootloader.h"
#include "loggingcategory.h"

#define XMODEM_SOH 0x01
#define XMODEM_EOT 0x04
#define XMODEM_ACK 0x06
#define XMODEM_NAK 0x15
#define XMODEM_CAN 0x18
#define XMODEM_CRC_REQUEST 'C'

// Retries for waking up the menu (one per second) and per XMODEM block
#define MENU_RETRIES 10
#define BLOCK_RETRIES 10

GeckoBootloader::GeckoBootloader(QObject *parent) :
    QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &GeckoBootloader::onTimeout);
}

GeckoBootloader::~GeckoBootloader()
{
    if (m_serialPort && m_serialPort->isOpen())
        m_serialPort->close();
}

GeckoBootloader::State GeckoBootloader::state() const
{
    return m_state;
}

bool GeckoBootloader::isRunning() const
{
    return m_state != StateIdle;
}

bool GeckoBootloader::flash(const QString &serialPort, qint32 baudrate, const QByteArray &firmware)
{
    if (isRunning()) {
        qCWarning(dcZigbeeController()) << "Bootloader: a firmware upload is already running";
        return false;
    }

    if (!isGblFile(firmware)) {
        qCWarning(dcZigbeeController()) << "Bootloader: the firmware is not a GBL file";
        return false;
    }

    if (!m_serialPort) {
        m_serialPort = new QSerialPort(this);
        connect(m_serialPort, &QSerialPort::readyRead, this, &GeckoBootloader::onReadyRead);
    }

    m_serialPort->setPortName(serialPort);
    m_serialPort->setBaudRate(baudrate);
    m_serialPort->setDataBits(QSerialPort::Data8);
    m_serialPort->setStopBits(QSerialPort::OneStop);
    m_serialPort->setParity(QSerialPort::NoParity);
    // The bootloader does not use flow control
    m_serialPort->setFlowControl(QSerialPort::NoFlowControl);
    if (!m_serialPort->open(QIODevice::ReadWrite)) {
        qCWarning(dcZigbeeController()) << "Bootloader: could not open serial port" << serialPort << m_serialPort->errorString();
        return false;
    }

    m_firmware = firmware;
    m_blockCount = (m_firmware.length() + xmodemBlockSize - 1) / xmodemBlockSize;
    m_blockIndex = 0;
    m_retries = 0;
    m_lastProgress = -1;
    m_textBuffer.clear();

    qCDebug(dcZigbeeController()) << "Bootloader: uploading" << m_firmware.length() << "bytes in" << m_blockCount << "blocks on" << serialPort << baudrate;
    setState(StateWaitingForMenu);
    sendMenuWakeup();
    return true;
}

void GeckoBootloader::abort()
{
    if (!isRunning())
        return;

    if (m_state == StateTransferring || m_state == StateWaitingForEotAck) {
        m_serialPort->write(QByteArray(2, static_cast<char>(XMODEM_CAN)));
        m_serialPort->flush();
    }
    finish(false, "Aborted");
}

bool GeckoBootloader::isGblFile(const QByteArray &data)
{
    return data.length() >= 8 && data.left(4) == QByteArray::fromHex("eb17a603");
}

quint16 GeckoBootloader::xmodemCrc(const QByteArray &data)
{
    quint16 crc = 0x0000;
    for (int i = 0; i < data.length(); i++) {
        crc ^= static_cast<quint16>(static_cast<quint8>(data.at(i)) << 8);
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

QByteArray GeckoBootloader::buildXmodemPacket(quint8 blockNumber, const QByteArray &data)
{
    QByteArray block = data.left(xmodemBlockSize);
    // Pad the last block with SUB characters
    if (block.length() < xmodemBlockSize)
        block.append(QByteArray(xmodemBlockSize - block.length(), static_cast<char>(0x1A)));

    QByteArray packet;
    packet.append(static_cast<char>(XMODEM_SOH));
    packet.append(static_cast<char>(blockNumber));
    packet.append(static_cast<char>(~blockNumber));
    packet.append(block);
    quint16 crc = xmodemCrc(block);
    packet.append(static_cast<char>(crc >> 8));
    packet.append(static_cast<char>(crc & 0xFF));
    return packet;
}

void GeckoBootloader::onReadyRead()
{
    QByteArray data = m_serialPort->readAll();

    switch (m_state) {
    case StateIdle:
        break;
    case StateWaitingForMenu:
        m_textBuffer.append(data);
        if (m_textBuffer.contains("BL >")) {
            int versionIndex = m_textBuffer.indexOf("Gecko Bootloader");
            if (versionIndex >= 0) {
                qCDebug(dcZigbeeController()) << "Bootloader:" << m_textBuffer.mid(versionIndex, m_textBuffer.indexOf('\n', versionIndex) - versionIndex).trimmed();
            }
            m_textBuffer.clear();
            m_retries = 0;
            setState(StateWaitingForTransfer);
            m_serialPort->write("1");
            m_timer.start(10000);
        }
        break;
    case StateWaitingForTransfer:
        if (data.contains(XMODEM_CRC_REQUEST)) {
            setState(StateTransferring);
            emit progressChanged(0);
            sendCurrentBlock();
        }
        break;
    case StateTransferring:
        for (int i = 0; i < data.length() && m_state == StateTransferring; i++) {
            quint8 byte = static_cast<quint8>(data.at(i));
            if (byte == XMODEM_ACK) {
                m_blockIndex++;
                m_retries = 0;
                int progress = m_blockIndex * 100 / m_blockCount;
                if (progress != m_lastProgress) {
                    m_lastProgress = progress;
                    emit progressChanged(progress);
                }

                if (m_blockIndex >= m_blockCount) {
                    setState(StateWaitingForEotAck);
                    m_serialPort->write(QByteArray(1, static_cast<char>(XMODEM_EOT)));
                    m_timer.start(2000);
                } else {
                    sendCurrentBlock();
                }
            } else if (byte == XMODEM_NAK) {
                if (++m_retries > BLOCK_RETRIES) {
                    finish(false, QString("Block %1 rejected too often").arg(m_blockIndex + 1));
                    return;
                }
                sendCurrentBlock();
            } else if (byte == XMODEM_CAN) {
                finish(false, "The bootloader cancelled the upload");
                return;
            }
            // Ignore anything else, e.g. remaining 'C' requests
        }
        break;
    case StateWaitingForEotAck:
        if (data.contains(XMODEM_ACK)) {
            setState(StateWaitingForUploadResult);
            m_textBuffer = data.mid(data.indexOf(XMODEM_ACK) + 1);
            m_timer.start(10000);
            checkUploadResult();
        } else if (data.contains(XMODEM_NAK)) {
            m_serialPort->write(QByteArray(1, static_cast<char>(XMODEM_EOT)));
            m_timer.start(2000);
        }
        break;
    case StateWaitingForUploadResult:
        m_textBuffer.append(data);
        checkUploadResult();
        break;
    case StateRunningApplication:
        break;
    }
}

void GeckoBootloader::onTimeout()
{
    switch (m_state) {
    case StateIdle:
        break;
    case StateWaitingForMenu:
        if (++m_retries > MENU_RETRIES) {
            finish(false, "The bootloader did not respond. Is the device in bootloader mode?");
            return;
        }
        sendMenuWakeup();
        break;
    case StateWaitingForTransfer:
        finish(false, "The bootloader did not start the transfer");
        break;
    case StateTransferring:
        if (++m_retries > BLOCK_RETRIES) {
            finish(false, QString("No response for block %1").arg(m_blockIndex + 1));
            return;
        }
        sendCurrentBlock();
        break;
    case StateWaitingForEotAck:
        if (++m_retries > BLOCK_RETRIES) {
            finish(false, "The bootloader did not acknowledge the end of the transfer");
            return;
        }
        m_serialPort->write(QByteArray(1, static_cast<char>(XMODEM_EOT)));
        m_timer.start(2000);
        break;
    case StateWaitingForUploadResult:
        finish(false, "The bootloader did not report the upload result");
        break;
    case StateRunningApplication:
        finish(true);
        break;
    }
}

void GeckoBootloader::setState(State state)
{
    if (m_state == state)
        return;

    m_state = state;
    m_timer.stop();
}

void GeckoBootloader::checkUploadResult()
{
    if (m_textBuffer.contains("aborted")) {
        finish(false, QString("Upload aborted by the bootloader: %1").arg(QString::fromLatin1(m_textBuffer).simplified()));
        return;
    }

    if (m_textBuffer.contains("BL >")) {
        qCDebug(dcZigbeeController()) << "Bootloader: upload complete, starting the application";
        setState(StateRunningApplication);
        m_serialPort->write("2");
        m_serialPort->flush();
        // Give the device some time to leave the bootloader before the port is released
        m_timer.start(1000);
    }
}

void GeckoBootloader::sendMenuWakeup()
{
    m_serialPort->write("\r\n");
    m_timer.start(1000);
}

void GeckoBootloader::sendCurrentBlock()
{
    // Block numbers start at 1 and wrap around
    quint8 blockNumber = static_cast<quint8>((m_blockIndex + 1) & 0xFF);
    m_serialPort->write(buildXmodemPacket(blockNumber, m_firmware.mid(m_blockIndex * xmodemBlockSize, xmodemBlockSize)));
    m_timer.start(2000);
}

void GeckoBootloader::finish(bool success, const QString &errorString)
{
    m_timer.stop();
    m_state = StateIdle;
    m_firmware.clear();
    m_textBuffer.clear();
    if (m_serialPort && m_serialPort->isOpen())
        m_serialPort->close();

    if (success) {
        qCDebug(dcZigbeeController()) << "Bootloader: firmware upload finished successfully";
    } else {
        qCWarning(dcZigbeeController()) << "Bootloader: firmware upload failed:" << errorString;
    }
    emit finished(success, errorString);
}
