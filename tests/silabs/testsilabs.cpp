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

#include <QtTest>
#include <QSignalSpy>

#include "silabs.h"
#include "ashframe.h"
#include "ashprotocol.h"
#include "ezspframe.h"
#include "zigbeeinterfacesilabs.h"
#include "zigbeeinterfacesilabsreply.h"

#include "simulatedncp.h"

class TestSilabs : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    // ASH codec
    void ashCrcVectors();
    void ashRandomizeSequence();
    void ashStuffing();
    void ashDataFrameRoundTrip_data();
    void ashDataFrameRoundTrip();
    void ashDecodeRejectsBadCrc();
    void ashControlFrames();

    // EZSP codec
    void ezspLegacyFrame();
    void ezspExtendedFrame();
    void ezspCallbackFlags();

    // ASH link layer
    void ashConnect();
    void ashResetRetries();
    void ashDataExchange();
    void ashSequenceWraps();
    void ashRetransmitOnTimeout();
    void ashRetransmitOnNak();
    void ashDuplicateFrameIsAckedOnce();
    void ashOutOfSequenceFrameIsNaked();
    void ashCorruptedFrameIsNaked();
    void ashUnexpectedResetFailsLink();
    void ashErrorFrameFailsLink();
    void ashTooManyTimeoutsFailLink();
    void ashWindowSize();

    // EZSP interface over a pseudo terminal
    void interfaceNegotiatesVersion();
    void interfaceRejectsOldVersion();
    void interfaceSendsCommands();
    void interfaceInvalidCommand();
    void interfaceCallbacks();
    void interfaceQueuesCommands();
    void interfaceCommandTimeout();
    void interfaceRecoversFromNcpReset();
    void interfaceNotAvailable();

private:
    struct ReplyResult {
        bool finished = false;
        Silabs::EzspStatus status = Silabs::EzspStatusErrorNoResponse;
        QByteArray payload;
        bool timedOut = false;
    };
    // Replies delete themselves once finished, so capture the result when the signal fires
    ReplyResult waitForReply(ZigbeeInterfaceSilabsReply *reply, int timeout = 5000);

    void connectDirect(AshProtocol *ash, SimulatedNcp *ncp);
    QByteArray hex(const char *hexString);
};

void TestSilabs::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false\nZigbeeInterface.debug=true");
    qRegisterMetaType<Silabs::NcpResetCode>();
    qRegisterMetaType<Silabs::EzspStatus>();
    qRegisterMetaType<Silabs::EzspFrameId>();
    qRegisterMetaType<AshProtocol::State>();
}

TestSilabs::ReplyResult TestSilabs::waitForReply(ZigbeeInterfaceSilabsReply *reply, int timeout)
{
    ReplyResult result;
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [reply, &result](){
        result.finished = true;
        result.status = reply->status();
        result.payload = reply->responsePayload();
        result.timedOut = reply->timedOut();
    });
    QElapsedTimer timer;
    timer.start();
    while (!result.finished && timer.elapsed() < timeout)
        QTest::qWait(10);
    return result;
}

QByteArray TestSilabs::hex(const char *hexString)
{
    return QByteArray::fromHex(hexString);
}

void TestSilabs::connectDirect(AshProtocol *ash, SimulatedNcp *ncp)
{
    // Queued connections mimic a real serial line and avoid deep recursion
    connect(ash, &AshProtocol::writeRequested, ncp, &SimulatedNcp::processReceivedData, Qt::QueuedConnection);
    connect(ncp, &SimulatedNcp::writeRequested, ash, &AshProtocol::processReceivedData, Qt::QueuedConnection);
}

void TestSilabs::ashCrcVectors()
{
    // Examples from UG101
    QCOMPARE(AshFrame::buildRst(), hex("c038bc7e"));
    QCOMPARE(AshFrame::buildAck(1), hex("8160597e"));
    QCOMPARE(AshFrame::buildNak(6), hex("a634dc7e"));
    QCOMPARE(AshFrame::buildRstAck(Silabs::NcpResetCodePowerOn), hex("c102029b7b7e"));
    QCOMPARE(AshFrame::crc16(hex("c0")), static_cast<quint16>(0x38bc));
}

void TestSilabs::ashRandomizeSequence()
{
    // The first bytes of the pseudo random sequence as listed in UG101
    QCOMPARE(AshFrame::randomize(QByteArray(5, 0)), hex("4221a8542a"));
    QByteArray data = hex("0102030405060708090a0b0c0d0e0f");
    QCOMPARE(AshFrame::randomize(AshFrame::randomize(data)), data);
}

void TestSilabs::ashStuffing()
{
    QByteArray reserved = hex("7e7d1113181a");
    QByteArray stuffed = AshFrame::stuff(reserved);
    QCOMPARE(stuffed, hex("7d5e7d5d7d317d337d387d3a"));

    bool ok = false;
    QCOMPARE(AshFrame::unstuff(stuffed, &ok), reserved);
    QVERIFY(ok);

    AshFrame::unstuff(hex("017d"), &ok);
    QVERIFY(!ok);

    QByteArray plain = hex("0001027f80ff");
    QCOMPARE(AshFrame::stuff(plain), plain);
}

void TestSilabs::ashDataFrameRoundTrip_data()
{
    QTest::addColumn<int>("frameNumber");
    QTest::addColumn<int>("ackNumber");
    QTest::addColumn<bool>("retransmitted");
    QTest::addColumn<QByteArray>("payload");

    QTest::newRow("version command") << 0 << 0 << false << hex("00000004");
    QTest::newRow("reserved bytes") << 5 << 3 << true << hex("7e7d1113181a7e7e");
    QTest::newRow("max numbers") << 7 << 7 << false << QByteArray(200, static_cast<char>(0x42));
}

void TestSilabs::ashDataFrameRoundTrip()
{
    QFETCH(int, frameNumber);
    QFETCH(int, ackNumber);
    QFETCH(bool, retransmitted);
    QFETCH(QByteArray, payload);

    QByteArray raw = AshFrame::buildData(frameNumber, ackNumber, retransmitted, payload);
    QCOMPARE(static_cast<quint8>(raw.at(raw.length() - 1)), static_cast<quint8>(Ash::Flag));

    // No reserved byte may appear unescaped within the frame
    QByteArray body = raw.left(raw.length() - 1);
    for (int i = 0; i < body.length(); i++) {
        quint8 byte = static_cast<quint8>(body.at(i));
        QVERIFY2(byte != Ash::Flag && byte != Ash::Cancel && byte != Ash::Substitute && byte != Ash::Xon && byte != Ash::Xoff,
                 qPrintable(QString("unescaped reserved byte at %1").arg(i)));
    }

    AshFrame frame = AshFrame::decode(AshFrame::unstuff(body));
    QCOMPARE(frame.type(), Ash::FrameTypeData);
    QCOMPARE(static_cast<int>(frame.frameNumber()), frameNumber);
    QCOMPARE(static_cast<int>(frame.ackNumber()), ackNumber);
    QCOMPARE(frame.retransmitted(), retransmitted);
    QCOMPARE(frame.data(), payload);
}

void TestSilabs::ashDecodeRejectsBadCrc()
{
    QByteArray raw = AshFrame::unstuff(AshFrame::buildData(1, 2, false, hex("010203")).chopped(1));
    raw[raw.length() - 1] = static_cast<char>(raw.at(raw.length() - 1) ^ 0x01);
    QVERIFY(!AshFrame::decode(raw).isValid());
    QVERIFY(!AshFrame::decode(hex("c0")).isValid());
}

void TestSilabs::ashControlFrames()
{
    AshFrame ack = AshFrame::decode(AshFrame::unstuff(AshFrame::buildAck(5, true).chopped(1)));
    QCOMPARE(ack.type(), Ash::FrameTypeAck);
    QCOMPARE(ack.ackNumber(), static_cast<quint8>(5));
    QVERIFY(ack.notReady());

    AshFrame nak = AshFrame::decode(AshFrame::unstuff(AshFrame::buildNak(2).chopped(1)));
    QCOMPARE(nak.type(), Ash::FrameTypeNak);
    QCOMPARE(nak.ackNumber(), static_cast<quint8>(2));
    QVERIFY(!nak.notReady());

    AshFrame rstAck = AshFrame::decode(AshFrame::unstuff(AshFrame::buildRstAck(Silabs::NcpResetCodeSoftware).chopped(1)));
    QCOMPARE(rstAck.type(), Ash::FrameTypeRstAck);
    QCOMPARE(rstAck.version(), Ash::ProtocolVersion);
    QCOMPARE(rstAck.code(), static_cast<quint8>(Silabs::NcpResetCodeSoftware));

    AshFrame error = AshFrame::decode(AshFrame::unstuff(AshFrame::buildError(0x51).chopped(1)));
    QCOMPARE(error.type(), Ash::FrameTypeError);
    QCOMPARE(error.code(), static_cast<quint8>(0x51));
}

void TestSilabs::ezspLegacyFrame()
{
    QByteArray data = EzspFrame::buildCommand(7, Silabs::EzspFrameIdVersion, hex("04"), 4);
    QCOMPARE(data, hex("07000004"));

    EzspFrame frame;
    QVERIFY(EzspFrame::parse(hex("07800000"), 4, &frame) == true);
    QCOMPARE(frame.sequenceNumber(), static_cast<quint8>(7));
    QVERIFY(frame.isResponse());
    QVERIFY(!frame.isCallback());
    QCOMPARE(frame.frameId(), static_cast<quint16>(Silabs::EzspFrameIdVersion));
    QCOMPARE(frame.parameters(), hex("00"));

    QVERIFY(!EzspFrame::parse(hex("0780"), 4, &frame));
}

void TestSilabs::ezspExtendedFrame()
{
    QByteArray data = EzspFrame::buildCommand(0x42, Silabs::EzspFrameIdGetNetworkKeyInfo, QByteArray(), 13);
    QCOMPARE(data, hex("4200011601"));

    EzspFrame frame;
    QVERIFY(EzspFrame::parse(hex("42800116010099"), 13, &frame));
    QCOMPARE(frame.sequenceNumber(), static_cast<quint8>(0x42));
    QCOMPARE(frame.frameId(), static_cast<quint16>(Silabs::EzspFrameIdGetNetworkKeyInfo));
    QCOMPARE(frame.parameters(), hex("0099"));

    // Frame format version must be 1
    QVERIFY(!EzspFrame::parse(hex("4280021601"), 13, &frame));
    QVERIFY(!EzspFrame::parse(hex("42800116"), 13, &frame));

    // Network index
    QCOMPARE(EzspFrame::buildCommand(1, Silabs::EzspFrameIdNop, QByteArray(), 13, 2), hex("0140010500"));
}

void TestSilabs::ezspCallbackFlags()
{
    EzspFrame frame;
    QVERIFY(EzspFrame::parse(EzspFrame::buildResponse(0, Silabs::EzspFrameIdStackStatusHandler, hex("90"), 13,
                                                      Silabs::EzspFrameControlCallbackTypeAsync | Silabs::EzspFrameControlOverflow), 13, &frame));
    QVERIFY(frame.isResponse());
    QVERIFY(frame.isCallback());
    QVERIFY(frame.isAsyncCallback());
    QVERIFY(frame.overflow());
    QVERIFY(!frame.truncated());
}

void TestSilabs::ashConnect()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    ncp.resetCode = Silabs::NcpResetCodePowerOn;
    connectDirect(&ash, &ncp);

    QSignalSpy connectedSpy(&ash, &AshProtocol::connectionEstablished);
    ash.reset();
    QCOMPARE(ash.state(), AshProtocol::StateResetting);
    QTRY_COMPARE(connectedSpy.count(), 1);
    QCOMPARE(connectedSpy.first().first().value<Silabs::NcpResetCode>(), Silabs::NcpResetCodePowerOn);
    QVERIFY(ash.connected());
}

void TestSilabs::ashResetRetries()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    ncp.respondToReset = false;
    connectDirect(&ash, &ncp);

    QSignalSpy connectedSpy(&ash, &AshProtocol::connectionEstablished);
    ash.reset();
    QTest::qWait(AshProtocol::ResetTimeout + 500);
    QCOMPARE(connectedSpy.count(), 0);

    // The NCP comes alive, the next RST attempt succeeds
    ncp.respondToReset = true;
    QTRY_COMPARE_WITH_TIMEOUT(connectedSpy.count(), 1, AshProtocol::ResetTimeout + 1000);
}

void TestSilabs::ashDataExchange()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);

    // A version command in the legacy format, the simulated NCP answers it
    QVERIFY(ash.sendData(EzspFrame::buildCommand(0, Silabs::EzspFrameIdVersion, hex("04"), 4)));
    QTRY_COMPARE(dataSpy.count(), 1);
    QTRY_COMPARE(ash.pendingFrameCount(), 0);

    EzspFrame response;
    QVERIFY(EzspFrame::parse(dataSpy.first().first().toByteArray(), 4, &response));
    QCOMPARE(response.frameId(), static_cast<quint16>(Silabs::EzspFrameIdVersion));
    QCOMPARE(response.parameters(), hex("0d024074"));

    // The host acknowledged the NCP's DATA frame
    QTRY_COMPARE(ncp.receivedAcks(), 1);
    QCOMPARE(ncp.lastAckNumberFromHost(), static_cast<quint8>(1));
}

void TestSilabs::ashSequenceWraps()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    // 20 round trips wrap the 3 bit frame numbers on both sides more than twice
    for (int i = 0; i < 20; i++) {
        QVERIFY(ash.sendData(EzspFrame::buildCommand(static_cast<quint8>(i), Silabs::EzspFrameIdVersion, hex("04"), 4)));
        QTRY_COMPARE(dataSpy.count(), i + 1);
    }
    QTRY_COMPARE(ash.pendingFrameCount(), 0);
    QCOMPARE(ncp.receivedCommands().count(), 20);
    QCOMPARE(ncp.receivedRetransmissions(), 0);
}

void TestSilabs::ashRetransmitOnTimeout()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    ncp.dropHostFrames = 1;
    QVERIFY(ash.sendData(EzspFrame::buildCommand(0, Silabs::EzspFrameIdVersion, hex("04"), 4)));

    QTRY_COMPARE_WITH_TIMEOUT(dataSpy.count(), 1, AshProtocol::AckTimeoutInitial + 1000);
    QCOMPARE(ncp.receivedRetransmissions(), 1);
    QCOMPARE(ncp.receivedCommands().count(), 1);
    // The timeout doubled
    QVERIFY(ash.ackTimeout() > AshProtocol::AckTimeoutInitial);
}

void TestSilabs::ashRetransmitOnNak()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    ncp.nakHostFrames = 1;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(ash.sendData(EzspFrame::buildCommand(0, Silabs::EzspFrameIdVersion, hex("04"), 4)));

    QTRY_COMPARE(dataSpy.count(), 1);
    // The NAK triggers an immediate retransmission, no need to wait for the ACK timeout
    QVERIFY(timer.elapsed() < AshProtocol::AckTimeoutInitial);
    QCOMPARE(ncp.receivedRetransmissions(), 1);
}

void TestSilabs::ashDuplicateFrameIsAckedOnce()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    QByteArray ezsp = EzspFrame::buildResponse(0, Silabs::EzspFrameIdStackStatusHandler, hex("90"), 4, Silabs::EzspFrameControlCallbackTypeAsync);
    ncp.sendRawDataFrame(0, false, ezsp);
    QTRY_COMPARE(ncp.receivedAcks(), 1);
    // The NCP missed our ACK and retransmits
    ncp.sendRawDataFrame(0, true, ezsp);
    QTRY_COMPARE(ncp.receivedAcks(), 2);
    QCOMPARE(ncp.lastAckNumberFromHost(), static_cast<quint8>(1));

    QTest::qWait(50);
    QCOMPARE(dataSpy.count(), 1);
}

void TestSilabs::ashOutOfSequenceFrameIsNaked()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    QByteArray ezsp = EzspFrame::buildResponse(0, Silabs::EzspFrameIdStackStatusHandler, hex("90"), 4, Silabs::EzspFrameControlCallbackTypeAsync);
    // Frame 0 got lost, frame 1 arrives
    ncp.sendRawDataFrame(1, false, ezsp);
    QTRY_COMPARE(ncp.receivedNaks(), 1);
    QCOMPARE(ncp.lastAckNumberFromHost(), static_cast<quint8>(0));
    // A second bad frame does not trigger another NAK (reject condition)
    ncp.sendRawDataFrame(2, false, ezsp);
    QTest::qWait(50);
    QCOMPARE(ncp.receivedNaks(), 1);
    QCOMPARE(dataSpy.count(), 0);

    // Retransmission of frame 0 is accepted
    ncp.sendRawDataFrame(0, true, ezsp);
    QTRY_COMPARE(dataSpy.count(), 1);
}

void TestSilabs::ashCorruptedFrameIsNaked()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy dataSpy(&ash, &AshProtocol::dataReceived);
    QByteArray frame = AshFrame::buildData(0, 0, false, hex("00901900"));
    // Flip a bit in the payload -> CRC error
    frame[1] = static_cast<char>(frame.at(1) ^ 0x04);
    ncp.sendRawBytes(frame);
    QTRY_COMPARE(ncp.receivedNaks(), 1);

    // A frame with a SUBSTITUTE byte is discarded as well
    ash.processReceivedData(hex("0102187e"));

    // Partial frame terminated by CANCEL is silently dropped
    ash.processReceivedData(hex("0102031a"));
    QTest::qWait(50);
    QCOMPARE(dataSpy.count(), 0);
}

void TestSilabs::ashUnexpectedResetFailsLink()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy failedSpy(&ash, &AshProtocol::linkFailed);
    ncp.sendRstAck(Silabs::NcpResetCodeWatchdog);
    QTRY_COMPARE(failedSpy.count(), 1);
    QCOMPARE(failedSpy.first().at(0).value<Silabs::EzspStatus>(), Silabs::EzspStatusAshErrorNcpReset);
    QCOMPARE(failedSpy.first().at(1).toUInt(), static_cast<uint>(Silabs::NcpResetCodeWatchdog));
    QCOMPARE(ash.state(), AshProtocol::StateDisconnected);
}

void TestSilabs::ashErrorFrameFailsLink()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy failedSpy(&ash, &AshProtocol::linkFailed);
    ncp.sendError(Silabs::NcpResetCodeAssert);
    QTRY_COMPARE(failedSpy.count(), 1);
    QCOMPARE(failedSpy.first().at(0).value<Silabs::EzspStatus>(), Silabs::EzspStatusAshNcpFatalError);
    QVERIFY(!ash.sendData(hex("00")));
}

void TestSilabs::ashTooManyTimeoutsFailLink()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    connectDirect(&ash, &ncp);
    ash.reset();
    QTRY_VERIFY(ash.connected());

    QSignalSpy failedSpy(&ash, &AshProtocol::linkFailed);
    ncp.dropHostFrames = 100;
    QVERIFY(ash.sendData(EzspFrame::buildCommand(0, Silabs::EzspFrameIdNop, QByteArray(), 4)));

    // 1.6 s + 3 x 3.2 s
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 15000);
    QCOMPARE(failedSpy.first().at(0).value<Silabs::EzspStatus>(), Silabs::EzspStatusAshErrorTimeouts);
    QCOMPARE(ncp.receivedRetransmissions(), AshProtocol::MaxAckTimeouts - 1);
}

void TestSilabs::ashWindowSize()
{
    AshProtocol ash;
    SimulatedNcp ncp;
    QList<QByteArray> written;
    connect(&ash, &AshProtocol::writeRequested, this, [&written](const QByteArray &data){ written.append(data); });
    connect(&ncp, &SimulatedNcp::writeRequested, &ash, &AshProtocol::processReceivedData);

    ash.reset();
    ncp.sendRstAck(Silabs::NcpResetCodeSoftware);
    QVERIFY(ash.connected());
    written.clear();

    // Window size 1: the second frame waits for the first ACK
    ash.sendData(hex("01"));
    ash.sendData(hex("02"));
    QCOMPARE(written.count(), 1);
    QCOMPARE(ash.pendingFrameCount(), 2);
    ash.processReceivedData(AshFrame::buildAck(1));
    QCOMPARE(written.count(), 2);
    ash.processReceivedData(AshFrame::buildAck(2));
    QCOMPARE(ash.pendingFrameCount(), 0);

    // Window size 3: three frames go out at once, a cumulative ACK releases all of them
    written.clear();
    ash.setWindowSize(3);
    for (int i = 0; i < 4; i++)
        ash.sendData(QByteArray(1, static_cast<char>(i)));
    QCOMPARE(written.count(), 3);
    ash.processReceivedData(AshFrame::buildAck(5));
    QCOMPARE(written.count(), 4);
    QCOMPARE(ash.pendingFrameCount(), 1);

    // An ACK number outside the window is ignored
    ash.processReceivedData(AshFrame::buildAck(1));
    QCOMPARE(ash.pendingFrameCount(), 1);
}

void TestSilabs::interfaceNegotiatesVersion()
{
    SimulatedNcp ncp;
    ncp.ezspVersion = 13;
    ncp.stackVersion = 0x7440;
    QString port = ncp.openPty();
    QVERIFY(!port.isEmpty());

    ZigbeeInterfaceSilabs interface;
    QSignalSpy availableSpy(&interface, &ZigbeeInterfaceSilabs::availableChanged);
    QVERIFY(interface.enable(port, 115200, false));

    QTRY_VERIFY(interface.available());
    QCOMPARE(availableSpy.count(), 1);
    QCOMPARE(interface.protocolVersion(), static_cast<quint8>(13));
    QCOMPARE(interface.stackType(), static_cast<quint8>(Silabs::EzspStackTypeMesh));
    QCOMPARE(interface.stackVersionString(), QString("7.4.4.0"));
    QVERIFY(ncp.versionAccepted());

    // Legacy version request first, then the extended one with the NCP's version
    QCOMPARE(ncp.receivedCommands().count(), 2);
    QCOMPARE(ncp.receivedCommands().at(0).parameters(), hex("04"));
    QCOMPARE(ncp.receivedCommands().at(1).parameters(), hex("0d"));
    QCOMPARE(ncp.receivedCommands().at(1).frameControl(), static_cast<quint16>(0x0100));
}

void TestSilabs::interfaceRejectsOldVersion()
{
    SimulatedNcp ncp;
    ncp.ezspVersion = 7;
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    QSignalSpy failureSpy(&interface, &ZigbeeInterfaceSilabs::ncpFailure);
    interface.enable(port, 115200, false);
    QTRY_COMPARE(failureSpy.count(), 1);
    QCOMPARE(failureSpy.first().first().value<Silabs::EzspStatus>(), Silabs::EzspStatusErrorVersionNotSet);
    QVERIFY(!interface.available());
}

void TestSilabs::interfaceSendsCommands()
{
    SimulatedNcp ncp;
    ncp.ezspVersion = 14;
    ncp.setCommandHandler(Silabs::EzspFrameIdGetEui64, [](const QByteArray &){
        return QByteArray::fromHex("0102030405060708");
    });
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());
    QCOMPARE(interface.protocolVersion(), static_cast<quint8>(14));

    ReplyResult result = waitForReply(interface.sendCommand(Silabs::EzspFrameIdGetEui64));
    QVERIFY(result.finished);
    QCOMPARE(result.status, Silabs::EzspStatusSuccess);
    QCOMPARE(result.payload, hex("0102030405060708"));
    QCOMPARE(ncp.receivedCommands().last().frameId(), static_cast<quint16>(Silabs::EzspFrameIdGetEui64));

    // Echo, with bytes that need escaping
    QByteArray echoData = hex("057e7d11131a");
    result = waitForReply(interface.sendCommand(Silabs::EzspFrameIdEcho, echoData));
    QVERIFY(result.finished);
    QCOMPARE(result.payload, echoData);
}

void TestSilabs::interfaceInvalidCommand()
{
    SimulatedNcp ncp;
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());

    // No handler registered -> the NCP answers with invalidCommand
    ReplyResult result = waitForReply(interface.sendCommand(Silabs::EzspFrameIdGetNetworkKeyInfo));
    QVERIFY(result.finished);
    QCOMPARE(result.status, Silabs::EzspStatusErrorInvalidFrameId);
    QVERIFY(!result.timedOut);
}

void TestSilabs::interfaceCallbacks()
{
    SimulatedNcp ncp;
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    QSignalSpy callbackSpy(&interface, &ZigbeeInterfaceSilabs::callbackReceived);
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());

    ncp.sendCallback(Silabs::EzspFrameIdStackStatusHandler, hex("90"));
    QTRY_COMPARE(callbackSpy.count(), 1);
    QCOMPARE(callbackSpy.first().at(0).value<Silabs::EzspFrameId>(), Silabs::EzspFrameIdStackStatusHandler);
    QCOMPARE(callbackSpy.first().at(1).toByteArray(), hex("90"));
}

void TestSilabs::interfaceQueuesCommands()
{
    SimulatedNcp ncp;
    int counter = 0;
    ncp.setCommandHandler(Silabs::EzspFrameIdGetRandomNumber, [&counter](const QByteArray &){
        counter++;
        QByteArray response(1, 0);
        response.append(static_cast<char>(counter & 0xFF));
        response.append(static_cast<char>(0));
        return response;
    });
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());

    QList<QByteArray> results;
    for (int i = 0; i < 10; i++) {
        ZigbeeInterfaceSilabsReply *reply = interface.sendCommand(Silabs::EzspFrameIdGetRandomNumber);
        connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [reply, &results](){
            results.append(reply->responsePayload());
        });
    }

    QTRY_COMPARE(results.count(), 10);
    for (int i = 0; i < 10; i++) {
        QCOMPARE(static_cast<int>(results.at(i).at(1)), i + 1);
    }
}

void TestSilabs::interfaceCommandTimeout()
{
    SimulatedNcp ncp;
    ncp.setCommandHandler(Silabs::EzspFrameIdNop, [](const QByteArray &){ return QByteArray(); });
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());

    // The NCP stops answering. The EZSP command timeout (500 ms) fires before ASH gives up.
    ncp.dropHostFrames = 100;
    ReplyResult result = waitForReply(interface.sendCommand(Silabs::EzspFrameIdNop, QByteArray(), 500));
    QVERIFY(result.finished);
    QVERIFY(result.timedOut);
    QCOMPARE(result.status, Silabs::EzspStatusErrorNoResponse);
}

void TestSilabs::interfaceRecoversFromNcpReset()
{
    SimulatedNcp ncp;
    QString port = ncp.openPty();

    ZigbeeInterfaceSilabs interface;
    QSignalSpy failureSpy(&interface, &ZigbeeInterfaceSilabs::ncpFailure);
    interface.enable(port, 115200, false);
    QTRY_VERIFY(interface.available());

    // The NCP reboots on its own (e.g. watchdog)
    ncp.sendRstAck(Silabs::NcpResetCodeWatchdog);
    QTRY_COMPARE(failureSpy.count(), 1);
    QVERIFY(!interface.available());

    // The interface resets the link and negotiates again
    QTRY_VERIFY_WITH_TIMEOUT(interface.available(), 10000);
    QCOMPARE(interface.lastResetCode(), Silabs::NcpResetCodeSoftware);
}

void TestSilabs::interfaceNotAvailable()
{
    ZigbeeInterfaceSilabs interface;
    ReplyResult result = waitForReply(interface.sendCommand(Silabs::EzspFrameIdNop));
    QVERIFY(result.finished);
    QCOMPARE(result.status, Silabs::EzspStatusNotConnected);
}

int runTestSilabs(int argc, char **argv)
{
    TestSilabs test;
    return QTest::qExec(&test, argc, argv);
}

#include "testsilabs.moc"
