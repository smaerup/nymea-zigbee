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

#include "zigbeeinterfacesilabsreply.h"

ZigbeeInterfaceSilabsReply::ZigbeeInterfaceSilabsReply(Silabs::EzspFrameId frameId, const QByteArray &requestPayload, QObject *parent, int timeout) :
    QObject(parent),
    m_timer(new QTimer(this)),
    m_frameId(frameId),
    m_requestPayload(requestPayload)
{
    m_timer->setInterval(timeout);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &ZigbeeInterfaceSilabsReply::onTimeout);

    // We'll auto-delete ourselves once finished
    connect(this, &ZigbeeInterfaceSilabsReply::finished, this, &QObject::deleteLater, Qt::QueuedConnection);
}

Silabs::EzspFrameId ZigbeeInterfaceSilabsReply::frameId() const
{
    return m_frameId;
}

QByteArray ZigbeeInterfaceSilabsReply::requestPayload() const
{
    return m_requestPayload;
}

quint8 ZigbeeInterfaceSilabsReply::sequenceNumber() const
{
    return m_sequenceNumber;
}

Silabs::EzspStatus ZigbeeInterfaceSilabsReply::status() const
{
    return m_status;
}

QByteArray ZigbeeInterfaceSilabsReply::responsePayload() const
{
    return m_responsePayload;
}

quint32 ZigbeeInterfaceSilabsReply::commandStatus() const
{
    return m_commandStatus;
}

bool ZigbeeInterfaceSilabsReply::succeeded() const
{
    return m_status == Silabs::EzspStatusSuccess && m_commandStatus == 0;
}

bool ZigbeeInterfaceSilabsReply::timedOut() const
{
    return m_timedOut;
}

bool ZigbeeInterfaceSilabsReply::aborted() const
{
    return m_aborted;
}

void ZigbeeInterfaceSilabsReply::abort()
{
    if (m_finished)
        return;

    m_aborted = true;
    finish(Silabs::EzspStatusAshCancelled);
}

void ZigbeeInterfaceSilabsReply::onTimeout()
{
    if (m_finished)
        return;

    m_timedOut = true;
    emit timeout();
    finish(Silabs::EzspStatusErrorNoResponse);
}

void ZigbeeInterfaceSilabsReply::startTimer()
{
    m_timer->start();
}

void ZigbeeInterfaceSilabsReply::finish(Silabs::EzspStatus status, const QByteArray &responsePayload)
{
    if (m_finished)
        return;

    m_finished = true;
    m_timer->stop();
    m_status = status;
    m_responsePayload = responsePayload;
    emit finished();
}

void ZigbeeInterfaceSilabsReply::finishWithCommandStatus(Silabs::EzspStatus status, quint32 commandStatus)
{
    if (m_finished)
        return;

    m_commandStatus = commandStatus;
    finish(status, m_responsePayload);
}
