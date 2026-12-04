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

#ifndef ASHPROTOCOL_H
#define ASHPROTOCOL_H

#include <QObject>
#include <QTimer>
#include <QQueue>
#include <QElapsedTimer>

#include "silabs.h"
#include "ashframe.h"

// Link layer state machine for ASH (UG101). This class is transport agnostic: raw bytes
// coming from the NCP are fed into processReceivedData() and bytes to be written to the
// NCP are emitted with writeRequested(). This makes it testable without a serial port.
//
// Reliability: every DATA frame we send must be acknowledged by the NCP. Unacknowledged
// frames are retransmitted after an adaptive timeout (T_RX_ACK) and the link is
// considered dead after a number of consecutive timeouts.

class AshProtocol : public QObject
{
    Q_OBJECT
public:
    enum State {
        StateDisconnected,
        StateResetting,
        StateConnected
    };
    Q_ENUM(State)

    // Timing constants from UG101, in milliseconds
    static const int AckTimeoutInitial = 1600;
    static const int AckTimeoutMin = 400;
    static const int AckTimeoutMax = 3200;
    static const int ResetTimeout = 3200;
    // Consecutive ACK timeouts before the link is declared dead
    static const int MaxAckTimeouts = 4;
    static const int MaxResetAttempts = 5;
    // Maximum EZSP frame length carried in one DATA frame
    static const int MaxDataLength = 220;
    static const int MaxReceiveBufferSize = 1024;

    explicit AshProtocol(QObject *parent = nullptr);

    State state() const;
    bool connected() const;

    // Maximum number of unacknowledged DATA frames in flight (1 - 7). Defaults to 1, which
    // is what most host implementations use since some NCP firmwares misbehave otherwise.
    int windowSize() const;
    void setWindowSize(int windowSize);

    int ackTimeout() const;
    int pendingFrameCount() const;

    // Starts the link: sends CANCEL + RST and waits for RSTACK
    void reset();
    // Stops all timers and drops all pending frames
    void close();

    // Queues an EZSP frame for transmission. Returns false if the link is not connected.
    bool sendData(const QByteArray &payload);

    // Feed bytes received from the NCP
    void processReceivedData(const QByteArray &data);

signals:
    void writeRequested(const QByteArray &data);
    void stateChanged(AshProtocol::State state);
    // RSTACK received, the link is up. resetCode tells why the NCP (re)started.
    void connectionEstablished(Silabs::NcpResetCode resetCode);
    void dataReceived(const QByteArray &payload);
    // The link went down unexpectedly. ncpCode is the code of an ERROR/RSTACK frame if any.
    void linkFailed(Silabs::EzspStatus reason, quint8 ncpCode);

private slots:
    void onAckTimeout();
    void onResetTimeout();

private:
    struct PendingFrame {
        quint8 frameNumber = 0;
        QByteArray payload;
        bool retransmitted = false;
    };

    State m_state = StateDisconnected;
    int m_windowSize = 1;

    QByteArray m_receiveBuffer;
    bool m_receiveBufferCorrupted = false;

    // Transmit side
    quint8 m_nextFrameNumber = 0;
    QList<PendingFrame> m_unackedFrames;
    QQueue<QByteArray> m_transmitQueue;
    QTimer *m_ackTimer = nullptr;
    QElapsedTimer m_ackStopwatch;
    int m_ackTimeout = AckTimeoutInitial;
    int m_consecutiveTimeouts = 0;

    // Receive side
    quint8 m_expectedFrameNumber = 0;
    bool m_rejectCondition = false;

    QTimer *m_resetTimer = nullptr;
    int m_resetAttempts = 0;

    void setState(State state);
    void handleFrame(const AshFrame &frame);
    void handleAckNumber(quint8 ackNumber);
    void handleInvalidFrame();
    void retransmitFrom(quint8 frameNumber);
    void transmitPending();
    void writeDataFrame(PendingFrame &frame);
    void restartAckTimer();
    void updateAckTimeout(int newTimeout);
    void sendResetRequest();
    void failLink(Silabs::EzspStatus reason, quint8 ncpCode = 0);
    void clearState();
};

#endif // ASHPROTOCOL_H
