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

#include "zigbeenetworkrequest.h"
#include "backends/silabs/zigbeebridgecontrollersilabs.h"

#include "simulatedncp.h"
#include "simulatedstack.h"

Q_DECLARE_METATYPE(Zigbee::ApsdeDataConfirm)
Q_DECLARE_METATYPE(Zigbee::ApsdeDataIndication)
Q_DECLARE_METATYPE(ZigbeeAddress)

// Runs the bridge controller against the simulated NCP and stack, for the legacy (EmberStatus)
// and the new (sl_status_t, EZSP >= 14) parameter layouts.

class TestSilabsController : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void codecRoundTrip_data();
    void codecRoundTrip();

    void initAndCommission_data();
    void initAndCommission();
    void restoreNetwork_data();
    void restoreNetwork();
    void startExistingNetwork_data();
    void startExistingNetwork();
    void sendRequests_data();
    void sendRequests();
    void deliveryFailure_data();
    void deliveryFailure();
    void incomingMessage_data();
    void incomingMessage();
    void deviceLeft_data();
    void deviceLeft();
    void permitJoin_data();
    void permitJoin();
    void networkDown_data();
    void networkDown();
    void factoryReset_data();
    void factoryReset();

private:
    struct Result {
        bool finished = false;
        bool succeeded = false;
        Silabs::EzspStatus status = Silabs::EzspStatusErrorNoResponse;
        quint32 commandStatus = 0;
    };
    Result waitFor(ZigbeeInterfaceSilabsReply *reply, int timeout = 20000);

    void addVersions();
    // Bring the controller into the running state with a formed network
    bool startRunning(ZigbeeBridgeControllerSilabs *controller, SimulatedNcp *ncp, SimulatedStack *stack);
};

void TestSilabsController::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false\nZigbeeController.debug=true");
    qRegisterMetaType<Zigbee::ApsdeDataConfirm>();
    qRegisterMetaType<Zigbee::ApsdeDataIndication>();
    qRegisterMetaType<ZigbeeAddress>();
    qRegisterMetaType<ZigbeeBridgeControllerSilabs::ControllerState>();
}

TestSilabsController::Result TestSilabsController::waitFor(ZigbeeInterfaceSilabsReply *reply, int timeout)
{
    Result result;
    connect(reply, &ZigbeeInterfaceSilabsReply::finished, this, [reply, &result](){
        result.finished = true;
        result.succeeded = reply->succeeded();
        result.status = reply->status();
        result.commandStatus = reply->commandStatus();
    });
    QElapsedTimer timer;
    timer.start();
    while (!result.finished && timer.elapsed() < timeout)
        QTest::qWait(10);
    return result;
}

void TestSilabsController::addVersions()
{
    QTest::addColumn<int>("version");
    QTest::newRow("EZSP 8") << 8;
    QTest::newRow("EZSP 13") << 13;
    QTest::newRow("EZSP 14") << 14;
    QTest::newRow("EZSP 17") << 17;
}

bool TestSilabsController::startRunning(ZigbeeBridgeControllerSilabs *controller, SimulatedNcp *ncp, SimulatedStack *stack)
{
    Q_UNUSED(stack)
    QString port = ncp->openPty();
    if (port.isEmpty() || !controller->enable(port, 115200, false))
        return false;

    if (!QTest::qWaitFor([controller](){ return controller->available(); }, 5000))
        return false;

    if (!waitFor(controller->init()).succeeded)
        return false;

    SilabsCommissionParameters parameters;
    parameters.panId = 0x1234;
    parameters.extendedPanId = 0x0102030405060708;
    parameters.channel = 15;
    parameters.networkKey = ZigbeeNetworkKey(QString("00112233445566778899AABBCCDDEEFF"));
    return waitFor(controller->commission(parameters)).succeeded && controller->state() == ZigbeeBridgeControllerSilabs::ControllerStateRunning;
}

void TestSilabsController::codecRoundTrip_data()
{
    addVersions();
}

void TestSilabsController::codecRoundTrip()
{
    QFETCH(int, version);

    Ezsp::IncomingMessage message;
    message.type = Silabs::EmberIncomingMessageTypeBroadcast;
    message.apsFrame.profileId = 0x0104;
    message.apsFrame.clusterId = 0x0006;
    message.apsFrame.sourceEndpoint = 3;
    message.apsFrame.destinationEndpoint = 1;
    message.apsFrame.options = 0x0140;
    message.apsFrame.groupId = 0;
    message.apsFrame.sequence = 0x77;
    message.lastHopLqi = 200;
    message.lastHopRssi = -45;
    message.sender = 0xabcd;
    message.senderEui64 = version >= 14 ? 0x1122334455667788 : 0;
    message.message = QByteArray::fromHex("18010a0000");

    Ezsp::IncomingMessage parsed;
    QVERIFY(Ezsp::parseIncomingMessage(version, Ezsp::buildIncomingMessage(version, message), &parsed));
    QCOMPARE(parsed.type, message.type);
    QCOMPARE(parsed.apsFrame.clusterId, message.apsFrame.clusterId);
    QCOMPARE(parsed.apsFrame.sequence, message.apsFrame.sequence);
    QCOMPARE(parsed.lastHopLqi, message.lastHopLqi);
    QCOMPARE(parsed.lastHopRssi, message.lastHopRssi);
    QCOMPARE(parsed.sender, message.sender);
    QCOMPARE(parsed.senderEui64, message.senderEui64);
    QCOMPARE(parsed.message, message.message);

    // Legacy layout as documented in UG100: type(1) apsFrame(11) lqi(1) rssi(1) sender(2) binding(1) address(1) length(1)
    // EZSP 14: type(1) apsFrame(11) packet info(2+8+1+1+1+1+4) length(1)
    int expectedLength = (version >= 14 ? 1 + 11 + 18 + 1 : 1 + 11 + 6 + 1) + message.message.length();
    QCOMPARE(Ezsp::buildIncomingMessage(version, message).length(), expectedLength);

    Ezsp::MessageSent sent;
    sent.type = Silabs::EmberOutgoingMessageTypeDirect;
    sent.indexOrDestination = 0x1234;
    sent.apsFrame = message.apsFrame;
    sent.messageTag = 0x42;
    Ezsp::MessageSent parsedSent;
    quint32 rawFailure = version >= 14 ? static_cast<quint32>(Silabs::SlStatusZigbeeDeliveryFailed) : static_cast<quint32>(Silabs::EmberStatusDeliveryFailed);
    QVERIFY(Ezsp::parseMessageSent(version, Ezsp::buildMessageSent(version, sent, rawFailure), &parsedSent));
    QCOMPARE(parsedSent.status, static_cast<quint32>(Silabs::SlStatusZigbeeDeliveryFailed));
    QCOMPARE(parsedSent.indexOrDestination, sent.indexOrDestination);
    QCOMPARE(parsedSent.messageTag, sent.messageTag);

    // Unicast layout: type(1) dest(2) apsFrame(11) tag(1|2) length(1) message
    QByteArray unicast = Ezsp::buildSendUnicast(version, 0x1234, message.apsFrame, 0x42, message.message);
    QCOMPARE(unicast.length(), 1 + 2 + 11 + (version >= 14 ? 2 : 1) + 1 + message.message.length());
    QCOMPARE(unicast.mid(1, 2), QByteArray::fromHex("3412"));

    // Network parameters are 20 bytes
    Ezsp::PayloadWriter writer(version);
    Ezsp::NetworkParameters parameters;
    parameters.extendedPanId = 0x0102030405060708;
    parameters.panId = 0xbeef;
    parameters.radioChannel = 25;
    parameters.radioTxPower = -3;
    parameters.channels = 1 << 25;
    Ezsp::writeNetworkParameters(writer, parameters);
    QCOMPARE(writer.payload().length(), 20);
    Ezsp::PayloadReader reader(writer.payload(), version);
    Ezsp::NetworkParameters parsedParameters = Ezsp::readNetworkParameters(reader);
    QVERIFY(reader.ok());
    QCOMPARE(parsedParameters.extendedPanId, parameters.extendedPanId);
    QCOMPARE(parsedParameters.panId, parameters.panId);
    QCOMPARE(parsedParameters.radioTxPower, parameters.radioTxPower);
    QCOMPARE(parsedParameters.channels, parameters.channels);

    // Reading past the end is detected
    Ezsp::PayloadReader shortReader(QByteArray::fromHex("01"), version);
    shortReader.readUInt16();
    QVERIFY(!shortReader.ok());
}

void TestSilabsController::initAndCommission_data()
{
    addVersions();
}

void TestSilabsController::initAndCommission()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    QString port = ncp.openPty();

    ZigbeeBridgeControllerSilabs controller;
    QSignalSpy stateSpy(&controller, &ZigbeeBridgeControllerSilabs::controllerStateChanged);
    QVERIFY(controller.enable(port, 115200, false));
    QTRY_VERIFY(controller.available());

    Result init = waitFor(controller.init());
    QVERIFY(init.succeeded);
    QCOMPARE(controller.state(), ZigbeeBridgeControllerSilabs::ControllerStateInitialized);
    QCOMPARE(controller.networkConfiguration().ieeeAddress, ZigbeeAddress(stack.eui64));
    QCOMPARE(controller.firmwareVersion(), QString("7.4.4.0 build 123"));
    QCOMPARE(controller.manufacturerName(), QString("Nabu Casa"));
    QCOMPARE(controller.boardName(), QString("ZBC-M2"));
    QCOMPARE(stack.addedEndpoints, QList<quint8>({1, 12}));
    QVERIFY(!stack.configuredIds.isEmpty());
    QCOMPARE(stack.configuredIds.last(), static_cast<quint8>(Silabs::EzspConfigIdPacketBufferCount));

    // No network on the NCP yet
    Result start = waitFor(controller.start());
    QVERIFY(start.finished);
    QCOMPARE(start.status, Silabs::EzspStatusSuccess);
    QCOMPARE(start.commandStatus, static_cast<quint32>(Silabs::SlStatusNotJoined));

    SilabsCommissionParameters parameters;
    parameters.panId = 0x1234;
    parameters.extendedPanId = 0x0102030405060708;
    parameters.networkKey = ZigbeeNetworkKey(QString("00112233445566778899AABBCCDDEEFF"));
    // channel 0 -> energy scan, the simulated stack reports channel 20 as quietest

    Result commission = waitFor(controller.commission(parameters));
    QVERIFY2(commission.succeeded, qPrintable(QString("status %1 command status 0x%2").arg(commission.status).arg(commission.commandStatus, 0, 16)));
    QCOMPARE(controller.state(), ZigbeeBridgeControllerSilabs::ControllerStateRunning);
    QCOMPARE(stack.networkParameters.radioChannel, static_cast<quint8>(20));
    QCOMPARE(stack.networkParameters.panId, static_cast<quint16>(0x1234));
    QCOMPARE(stack.networkParameters.extendedPanId, static_cast<quint64>(0x0102030405060708));
    QCOMPARE(stack.securityState.networkKey, parameters.networkKey.toByteArray());
    QCOMPARE(stack.securityState.preconfiguredKey, QByteArray("ZigBeeAlliance09"));
    QVERIFY(!(stack.securityState.bitmask & Silabs::EmberInitialSecurityNoFrameCounterReset));
    QVERIFY(stack.securityState.bitmask & Silabs::EmberInitialSecurityHaveNetworkKey);

    SilabsNetworkConfiguration configuration = controller.networkConfiguration();
    QCOMPARE(configuration.panId, static_cast<quint16>(0x1234));
    QCOMPARE(configuration.currentChannel, static_cast<quint8>(20));
    QCOMPARE(configuration.shortAddress, static_cast<quint16>(0x0000));
    QCOMPARE(configuration.nodeType, Silabs::EmberNodeTypeCoordinator);
    QCOMPARE(configuration.networkFrameCounter, stack.networkFrameCounter);
    QCOMPARE(stateSpy.last().first().value<ZigbeeBridgeControllerSilabs::ControllerState>(), ZigbeeBridgeControllerSilabs::ControllerStateRunning);
}

void TestSilabsController::restoreNetwork_data()
{
    addVersions();
}

void TestSilabsController::restoreNetwork()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    // The NCP still has another network: it must be left first
    stack.networkStored = true;
    stack.networkUp = true;
    QString port = ncp.openPty();

    ZigbeeBridgeControllerSilabs controller;
    controller.enable(port, 115200, false);
    QTRY_VERIFY(controller.available());
    QVERIFY(waitFor(controller.init()).succeeded);

    SilabsCommissionParameters parameters;
    parameters.panId = 0x4321;
    parameters.extendedPanId = 0x1111111111111111;
    parameters.channel = 25;
    parameters.networkKey = ZigbeeNetworkKey::generateKey();
    parameters.networkFrameCounter = 100000;

    Result commission = waitFor(controller.commission(parameters));
    QVERIFY(commission.succeeded);
    QCOMPARE(stack.leaveCount, 1);
    QCOMPARE(stack.restoredFrameCounter, static_cast<quint32>(100000));
    QVERIFY(stack.securityState.bitmask & Silabs::EmberInitialSecurityNoFrameCounterReset);
    QCOMPARE(stack.networkParameters.radioChannel, static_cast<quint8>(25));
    QCOMPARE(controller.networkConfiguration().networkFrameCounter, static_cast<quint32>(100000));
}

void TestSilabsController::startExistingNetwork_data()
{
    addVersions();
}

void TestSilabsController::startExistingNetwork()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    stack.networkStored = true;
    QString port = ncp.openPty();

    ZigbeeBridgeControllerSilabs controller;
    controller.enable(port, 115200, false);
    QTRY_VERIFY(controller.available());
    QVERIFY(waitFor(controller.init()).succeeded);

    Result start = waitFor(controller.start());
    QVERIFY(start.succeeded);
    QCOMPARE(controller.state(), ZigbeeBridgeControllerSilabs::ControllerStateRunning);
    QCOMPARE(controller.networkConfiguration().panId, stack.networkParameters.panId);
    QCOMPARE(controller.networkConfiguration().extendedPanId, stack.networkParameters.extendedPanId);
    QCOMPARE(controller.networkConfiguration().currentChannel, static_cast<quint8>(15));
    QCOMPARE(controller.networkConfiguration().networkFrameCounter, static_cast<quint32>(4242));
}

void TestSilabsController::sendRequests_data()
{
    addVersions();
}

void TestSilabsController::sendRequests()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy confirmSpy(&controller, &ZigbeeBridgeControllerSilabs::apsDataConfirmReceived);

    // Unicast ZCL with APS ACK
    ZigbeeNetworkRequest unicast;
    unicast.setRequestId(0x21);
    unicast.setDestinationAddressMode(Zigbee::DestinationAddressModeShortAddress);
    unicast.setDestinationShortAddress(0x5678);
    unicast.setDestinationEndpoint(1);
    unicast.setSourceEndpoint(1);
    unicast.setProfileId(Zigbee::ZigbeeProfileHomeAutomation);
    unicast.setClusterId(0x0006);
    unicast.setTxOptions(Zigbee::ZigbeeTxOptionAckTransmission);
    unicast.setRadius(0);
    unicast.setAsdu(QByteArray::fromHex("010a01"));
    QVERIFY(waitFor(controller.requestSendRequest(unicast)).succeeded);
    QCOMPARE(stack.sentFrameIds.last(), Silabs::EzspFrameIdSendUnicast);
    QCOMPARE(stack.sentDestinations.last(), static_cast<quint16>(0x5678));
    QCOMPARE(stack.sentFrames.last().clusterId, static_cast<quint16>(0x0006));
    QVERIFY(stack.sentFrames.last().options & Silabs::EmberApsOptionRetry);
    QCOMPARE(stack.sentMessages.last(), QByteArray::fromHex("010a01"));

    QTRY_COMPARE(confirmSpy.count(), 1);
    Zigbee::ApsdeDataConfirm confirm = confirmSpy.last().first().value<Zigbee::ApsdeDataConfirm>();
    QCOMPARE(confirm.requestId, static_cast<quint8>(0x21));
    QCOMPARE(confirm.zigbeeStatusCode, static_cast<quint8>(Zigbee::ZigbeeApsStatusSuccess));
    QCOMPARE(confirm.destinationShortAddress, static_cast<quint16>(0x5678));

    // ZDO broadcast (permit join)
    ZigbeeNetworkRequest broadcast;
    broadcast.setRequestId(0x22);
    broadcast.setDestinationAddressMode(Zigbee::DestinationAddressModeShortAddress);
    broadcast.setDestinationShortAddress(Zigbee::BroadcastAddressAllRouters);
    broadcast.setProfileId(Zigbee::ZigbeeProfileDevice);
    broadcast.setClusterId(0x0036);
    broadcast.setRadius(30);
    broadcast.setAsdu(QByteArray::fromHex("223c01"));
    QVERIFY(waitFor(controller.requestSendRequest(broadcast)).succeeded);
    QCOMPARE(stack.sentFrameIds.last(), Silabs::EzspFrameIdSendBroadcast);
    QCOMPARE(stack.sentDestinations.last(), static_cast<quint16>(0xFFFC));
    QCOMPARE(stack.sentFrames.last().options, static_cast<quint16>(0));
    QTRY_COMPARE(confirmSpy.count(), 2);
    QCOMPARE(confirmSpy.last().first().value<Zigbee::ApsdeDataConfirm>().requestId, static_cast<quint8>(0x22));

    // Group
    ZigbeeNetworkRequest group;
    group.setRequestId(0x23);
    group.setDestinationAddressMode(Zigbee::DestinationAddressModeGroup);
    group.setDestinationShortAddress(0x0b84);
    group.setProfileId(Zigbee::ZigbeeProfileHomeAutomation);
    group.setClusterId(0x0006);
    group.setSourceEndpoint(1);
    group.setRadius(0);
    group.setAsdu(QByteArray::fromHex("010b00"));
    QVERIFY(waitFor(controller.requestSendRequest(group)).succeeded);
    QCOMPARE(stack.sentFrameIds.last(), Silabs::EzspFrameIdSendMulticast);
    QCOMPARE(stack.sentFrames.last().groupId, static_cast<quint16>(0x0b84));
    QTRY_COMPARE(confirmSpy.count(), 3);
    QCOMPARE(confirmSpy.last().first().value<Zigbee::ApsdeDataConfirm>().destinationAddressMode, static_cast<quint8>(Zigbee::DestinationAddressModeGroup));

    // IEEE address: resolved through the NCP
    ZigbeeNetworkRequest ieee = unicast;
    ieee.setRequestId(0x24);
    ieee.setDestinationAddressMode(Zigbee::DestinationAddressModeIeeeAddress);
    ieee.setDestinationIeeeAddress(ZigbeeAddress(static_cast<quint64>(0x1122334455667788)));
    QVERIFY(waitFor(controller.requestSendRequest(ieee)).succeeded);
    QCOMPARE(stack.sentDestinations.last(), static_cast<quint16>(0x4321));

    ieee.setDestinationIeeeAddress(ZigbeeAddress(static_cast<quint64>(0x0101010101010101)));
    Result unknown = waitFor(controller.requestSendRequest(ieee));
    QVERIFY(!unknown.succeeded);
    QCOMPARE(unknown.commandStatus, static_cast<quint32>(Silabs::SlStatusNotFound));

    // The NCP refuses the frame
    stack.sendStatusOk = false;
    Result refused = waitFor(controller.requestSendRequest(unicast));
    QVERIFY(!refused.succeeded);
    QCOMPARE(refused.commandStatus, static_cast<quint32>(Silabs::SlStatusNetworkDown));
}

void TestSilabsController::deliveryFailure_data()
{
    addVersions();
}

void TestSilabsController::deliveryFailure()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy confirmSpy(&controller, &ZigbeeBridgeControllerSilabs::apsDataConfirmReceived);
    stack.deliverySucceeds = false;

    ZigbeeNetworkRequest request;
    request.setRequestId(0x99);
    request.setDestinationAddressMode(Zigbee::DestinationAddressModeShortAddress);
    request.setDestinationShortAddress(0x1111);
    request.setProfileId(Zigbee::ZigbeeProfileDevice);
    request.setClusterId(0x0002);
    request.setAsdu(QByteArray::fromHex("99"));
    QVERIFY(waitFor(controller.requestSendRequest(request)).succeeded);
    QTRY_COMPARE(confirmSpy.count(), 1);
    Zigbee::ApsdeDataConfirm confirm = confirmSpy.first().first().value<Zigbee::ApsdeDataConfirm>();
    QCOMPARE(confirm.requestId, static_cast<quint8>(0x99));
    QCOMPARE(confirm.zigbeeStatusCode, static_cast<quint8>(Zigbee::ZigbeeApsStatusNoAck));
}

void TestSilabsController::incomingMessage_data()
{
    addVersions();
}

void TestSilabsController::incomingMessage()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy indicationSpy(&controller, &ZigbeeBridgeControllerSilabs::apsDataIndicationReceived);

    Ezsp::IncomingMessage message;
    message.type = Silabs::EmberIncomingMessageTypeUnicast;
    message.apsFrame.profileId = Zigbee::ZigbeeProfileHomeAutomation;
    message.apsFrame.clusterId = 0x0402;
    message.apsFrame.sourceEndpoint = 1;
    message.apsFrame.destinationEndpoint = 1;
    message.lastHopLqi = 180;
    message.lastHopRssi = -62;
    message.sender = 0x2468;
    message.senderEui64 = 0xa1b2c3d4e5f60718;
    message.message = QByteArray::fromHex("18050a000029d007");
    stack.deliverIncomingMessage(message);

    // Device announcement as broadcast
    Ezsp::IncomingMessage announce;
    announce.type = Silabs::EmberIncomingMessageTypeBroadcast;
    announce.apsFrame.profileId = Zigbee::ZigbeeProfileDevice;
    announce.apsFrame.clusterId = 0x0013;
    announce.sender = 0x2468;
    announce.message = QByteArray::fromHex("8168241807f6e5d4c3b2a18e");
    stack.deliverIncomingMessage(announce);

    QTRY_COMPARE(indicationSpy.count(), 2);
    Zigbee::ApsdeDataIndication indication = indicationSpy.at(0).first().value<Zigbee::ApsdeDataIndication>();
    QCOMPARE(indication.sourceShortAddress, static_cast<quint16>(0x2468));
    QCOMPARE(indication.clusterId, static_cast<quint16>(0x0402));
    QCOMPARE(indication.profileId, static_cast<quint16>(Zigbee::ZigbeeProfileHomeAutomation));
    QCOMPARE(indication.sourceEndpoint, static_cast<quint8>(1));
    QCOMPARE(indication.destinationShortAddress, static_cast<quint16>(0x0000));
    QCOMPARE(indication.asdu, message.message);
    QCOMPARE(indication.lqi, static_cast<quint8>(180));
    QCOMPARE(indication.rssi, static_cast<qint8>(-62));
    QCOMPARE(indication.sourceIeeeAddress, version >= 14 ? message.senderEui64 : static_cast<quint64>(0));

    Zigbee::ApsdeDataIndication announceIndication = indicationSpy.at(1).first().value<Zigbee::ApsdeDataIndication>();
    QCOMPARE(announceIndication.clusterId, static_cast<quint16>(0x0013));
    QCOMPARE(announceIndication.destinationShortAddress, static_cast<quint16>(Zigbee::BroadcastAddressAllNonSleepingNodes));
}

void TestSilabsController::deviceLeft_data()
{
    addVersions();
}

void TestSilabsController::deviceLeft()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy leftSpy(&controller, &ZigbeeBridgeControllerSilabs::nodeLeft);
    stack.deviceLeft(0xa1b2c3d4e5f60718, 0x2468);
    QTRY_COMPARE(leftSpy.count(), 1);
    QCOMPARE(leftSpy.first().first().value<ZigbeeAddress>(), ZigbeeAddress(static_cast<quint64>(0xa1b2c3d4e5f60718)));
}

void TestSilabsController::permitJoin_data()
{
    addVersions();
}

void TestSilabsController::permitJoin()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy permitSpy(&controller, &ZigbeeBridgeControllerSilabs::permitJoinStateChanged);
    QVERIFY(waitFor(controller.requestPermitJoin(1)).succeeded);
    QVERIFY(stack.permitJoinOpen);
    QCOMPARE(permitSpy.count(), 1);
    QCOMPARE(permitSpy.first().first().toUInt(), 1u);
    // Closes after the duration
    QTRY_COMPARE_WITH_TIMEOUT(permitSpy.count(), 2, 3000);
    QCOMPARE(permitSpy.last().first().toUInt(), 0u);
}

void TestSilabsController::networkDown_data()
{
    addVersions();
}

void TestSilabsController::networkDown()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    stack.networkGoesDown();
    QTRY_COMPARE(controller.state(), ZigbeeBridgeControllerSilabs::ControllerStateInitialized);
}

void TestSilabsController::factoryReset_data()
{
    addVersions();
}

void TestSilabsController::factoryReset()
{
    QFETCH(int, version);
    SimulatedNcp ncp;
    ncp.ezspVersion = static_cast<quint8>(version);
    SimulatedStack stack(&ncp);
    ZigbeeBridgeControllerSilabs controller;
    QVERIFY(startRunning(&controller, &ncp, &stack));

    QSignalSpy availableSpy(&controller, &ZigbeeBridgeControllerSilabs::availableChanged);
    QVERIFY(waitFor(controller.factoryReset()).succeeded);
    QCOMPARE(stack.leaveCount, 1);
    QCOMPARE(stack.factoryResets, version >= 13 ? 1 : 0);
    QVERIFY(!stack.networkStored);
    QCOMPARE(controller.state(), ZigbeeBridgeControllerSilabs::ControllerStateDown);

    // The NCP restarts and becomes available again
    QTRY_COMPARE(availableSpy.count(), 2);
    QVERIFY(controller.available());
}

int runTestSilabsController(int argc, char **argv)
{
    TestSilabsController test;
    return QTest::qExec(&test, argc, argv);
}

#include "testsilabscontroller.moc"
