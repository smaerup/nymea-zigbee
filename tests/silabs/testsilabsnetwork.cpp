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
#include <QTemporaryDir>

#include "zigbeenode.h"
#include "zigbeenodeendpoint.h"
#include "zigbeenetworkreply.h"
#include "zigbeenetworkrequest.h"
#include "zcl/zigbeeclusterlibrary.h"
#include "backends/silabs/zigbeenetworksilabs.h"

#include "simulatedncp.h"
#include "simulatedstack.h"

class TestSilabsNetwork : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void networkLifecycle_data();
    void networkLifecycle();
    void hardwareChanged();
    void sendRequests();
    void coordinatorTables();
    void permitJoin();
    void factoryReset();

private:
    struct Setup {
        QTemporaryDir directory;
        SimulatedNcp *ncp = nullptr;
        SimulatedStack *stack = nullptr;
        ZigbeeNetworkSilabs *network = nullptr;
        QString port;
    };

    bool startNetwork(Setup &setup, int version = 14);
    void cleanupSetup(Setup &setup);
    ZigbeeNetworkReply::Error sendAndWait(ZigbeeNetworkSilabs *network, const ZigbeeNetworkRequest &request);
    ZigbeeNetworkRequest buildZclRequest(ZigbeeNetworkSilabs *network, quint16 destination);
};

void TestSilabsNetwork::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false\nZigbeeNetwork.debug=true");
}

bool TestSilabsNetwork::startNetwork(Setup &setup, int version)
{
    if (!setup.directory.isValid())
        return false;

    setup.ncp = new SimulatedNcp(this);
    setup.ncp->ezspVersion = static_cast<quint8>(version);
    setup.stack = new SimulatedStack(setup.ncp, this);
    setup.port = setup.ncp->openPty();
    if (setup.port.isEmpty())
        return false;

    setup.network = new ZigbeeNetworkSilabs(QUuid::createUuid(), this);
    setup.network->setSettingsDirectory(QDir(setup.directory.path()));
    setup.network->setSerialPortName(setup.port);
    setup.network->setSerialBaudrate(115200);
    setup.network->startNetwork();

    return QTest::qWaitFor([&setup](){ return setup.network->state() == ZigbeeNetwork::StateRunning; }, 20000);
}

void TestSilabsNetwork::cleanupSetup(Setup &setup)
{
    if (setup.network) {
        setup.network->stopNetwork();
        delete setup.network;
        setup.network = nullptr;
    }
    delete setup.stack;
    setup.stack = nullptr;
    delete setup.ncp;
}

ZigbeeNetworkReply::Error TestSilabsNetwork::sendAndWait(ZigbeeNetworkSilabs *network, const ZigbeeNetworkRequest &request)
{
    bool finished = false;
    ZigbeeNetworkReply::Error error = ZigbeeNetworkReply::ErrorTimeout;
    ZigbeeNetworkReply *reply = network->sendRequest(request);
    connect(reply, &ZigbeeNetworkReply::finished, this, [reply, &finished, &error](){
        finished = true;
        error = reply->error();
    });
    if (!QTest::qWaitFor([&finished](){ return finished; }, 25000))
        return ZigbeeNetworkReply::ErrorTimeout;
    return error;
}

ZigbeeNetworkRequest TestSilabsNetwork::buildZclRequest(ZigbeeNetworkSilabs *network, quint16 destination)
{
    ZigbeeNetworkRequest request;
    request.setRequestId(network->generateSequenceNumber());
    request.setDestinationAddressMode(Zigbee::DestinationAddressModeShortAddress);
    request.setDestinationShortAddress(destination);
    request.setDestinationEndpoint(1);
    request.setSourceEndpoint(1);
    request.setProfileId(Zigbee::ZigbeeProfileHomeAutomation);
    request.setClusterId(0x0006);
    request.setTxOptions(Zigbee::ZigbeeTxOptions(Zigbee::ZigbeeTxOptionAckTransmission));
    request.setAsdu(QByteArray::fromHex("010001"));
    return request;
}

void TestSilabsNetwork::networkLifecycle_data()
{
    QTest::addColumn<int>("version");
    QTest::newRow("EZSP 8") << 8;
    QTest::newRow("EZSP 14") << 14;
}

void TestSilabsNetwork::networkLifecycle()
{
    QFETCH(int, version);
    Setup setup;
    QVERIFY(startNetwork(setup, version));
    ZigbeeNetworkSilabs *network = setup.network;
    SimulatedStack *stack = setup.stack;

    // A new network has been formed with a generated key on the quietest channel
    QCOMPARE(network->macAddress(), ZigbeeAddress(stack->eui64));
    QVERIFY(network->panId() != 0);
    QVERIFY(network->extendedPanId() != 0);
    QCOMPARE(network->channel(), 20u);
    QCOMPARE(stack->networkParameters.panId, network->panId());
    QVERIFY(!network->securityConfiguration().networkKey().isNull());
    QCOMPARE(stack->securityState.networkKey, network->securityConfiguration().networkKey().toByteArray());
    QCOMPARE(network->firmwareVersion(), QString("7.4.4.0 build 123"));
    QCOMPARE(network->storedFrameCounter(), stack->networkFrameCounter);

    // The coordinator node is initialized from the locally answered ZDO requests
    QTRY_VERIFY_WITH_TIMEOUT(network->coordinatorNode() && network->coordinatorNode()->state() == ZigbeeNode::StateInitialized, 10000);
    ZigbeeNode *coordinator = network->coordinatorNode();
    QCOMPARE(coordinator->shortAddress(), static_cast<quint16>(0x0000));
    QCOMPARE(coordinator->extendedAddress(), ZigbeeAddress(stack->eui64));
    QVERIFY(coordinator->nodeDescriptorAvailable());
    QCOMPARE(coordinator->nodeDescriptor().nodeType, ZigbeeDeviceProfile::NodeTypeCoordinator);
    QCOMPARE(coordinator->nodeDescriptor().manufacturerCode, static_cast<quint16>(0x1049));
    QCOMPARE(coordinator->endpoints().count(), 2);
    QVERIFY(coordinator->getEndpoint(1));
    QVERIFY(coordinator->getEndpoint(1)->hasInputCluster(ZigbeeClusterLibrary::ClusterIdBasic));
    QVERIFY(coordinator->getEndpoint(12));
    QTRY_COMPARE(coordinator->manufacturerName(), QString("Nabu Casa"));
    QCOMPARE(coordinator->modelName(), QString("ZBC-M2"));
    // No ZDO frame for the coordinator went over the air
    QVERIFY(stack->sentFrames.isEmpty());

    quint16 panId = network->panId();
    quint64 extendedPanId = network->extendedPanId();
    ZigbeeNetworkKey networkKey = network->securityConfiguration().networkKey();

    // Restart: the stored network is resumed, not formed again
    int leaveCount = stack->leaveCount;
    network->stopNetwork();
    QCOMPARE(network->state(), ZigbeeNetwork::StateOffline);
    stack->networkUp = false;
    network->startNetwork();
    QTRY_COMPARE_WITH_TIMEOUT(network->state(), ZigbeeNetwork::StateRunning, 20000);
    QCOMPARE(stack->leaveCount, leaveCount);
    QCOMPARE(network->panId(), panId);
    QCOMPARE(stack->restoredFrameCounter, 0u);

    // The NCP lost its configuration (e.g. NVM erased by a firmware update): restore the network
    stack->networkFrameCounter = 50000;
    QTRY_COMPARE_WITH_TIMEOUT(network->state(), ZigbeeNetwork::StateRunning, 20000);
    network->stopNetwork();
    quint32 storedCounter = network->storedFrameCounter();
    stack->networkUp = false;
    stack->networkStored = false;
    stack->networkParameters = Ezsp::NetworkParameters();
    stack->securityState = Ezsp::InitialSecurityState();
    network->startNetwork();
    QTRY_COMPARE_WITH_TIMEOUT(network->state(), ZigbeeNetwork::StateRunning, 30000);
    QCOMPARE(stack->restoredFrameCounter, storedCounter + ZigbeeNetworkSilabs::frameCounterRestoreMargin);
    QCOMPARE(stack->networkParameters.panId, panId);
    QCOMPARE(stack->networkParameters.extendedPanId, extendedPanId);
    QCOMPARE(stack->networkParameters.radioChannel, static_cast<quint8>(20));
    QCOMPARE(stack->securityState.networkKey, networkKey.toByteArray());
    QCOMPARE(network->macAddress(), ZigbeeAddress(stack->eui64));
    QCOMPARE(network->panId(), panId);

    cleanupSetup(setup);
}

void TestSilabsNetwork::hardwareChanged()
{
    Setup setup;
    QVERIFY(startNetwork(setup));
    setup.network->stopNetwork();

    // Another adapter without a network is connected
    setup.stack->eui64 = 0x00124b00aabbccdd;
    setup.stack->networkStored = false;
    setup.stack->networkUp = false;
    int formCount = setup.stack->leaveCount;
    setup.network->startNetwork();
    QTRY_COMPARE_WITH_TIMEOUT(setup.network->error(), ZigbeeNetwork::ErrorHardwareModuleChanged, 20000);
    QVERIFY(setup.network->state() != ZigbeeNetwork::StateRunning);
    QCOMPARE(setup.stack->leaveCount, formCount);

    cleanupSetup(setup);
}

void TestSilabsNetwork::sendRequests()
{
    Setup setup;
    QVERIFY(startNetwork(setup));
    ZigbeeNetworkSilabs *network = setup.network;

    // The reply finishes with the APS confirm
    QCOMPARE(sendAndWait(network, buildZclRequest(network, 0x4321)), ZigbeeNetworkReply::ErrorNoError);
    QCOMPARE(setup.stack->sentDestinations.last(), static_cast<quint16>(0x4321));

    setup.stack->deliverySucceeds = false;
    QCOMPARE(sendAndWait(network, buildZclRequest(network, 0x4321)), ZigbeeNetworkReply::ErrorZigbeeApsStatusError);

    setup.stack->deliverySucceeds = true;
    setup.stack->sendStatusOk = false;
    QCOMPARE(sendAndWait(network, buildZclRequest(network, 0x4321)), ZigbeeNetworkReply::ErrorInterfaceError);

    // Offline networks finish right away
    network->stopNetwork();
    ZigbeeNetworkReply *offlineReply = network->sendRequest(buildZclRequest(network, 0x4321));
    QCOMPARE(offlineReply->error(), ZigbeeNetworkReply::ErrorNetworkOffline);

    cleanupSetup(setup);
}

void TestSilabsNetwork::coordinatorTables()
{
    Setup setup;
    QVERIFY(startNetwork(setup));
    setup.stack->neighbors.append({0x1111, 200, 0x1122334455667711});
    setup.stack->neighbors.append({0x2222, 150, 0x1122334455667722});
    setup.stack->routes.append(qMakePair<quint16, quint16>(0x3333, 0x1111));

    QTRY_VERIFY_WITH_TIMEOUT(setup.network->coordinatorNode() && setup.network->coordinatorNode()->state() == ZigbeeNode::StateInitialized, 10000);
    ZigbeeNode *coordinator = setup.network->coordinatorNode();

    ZigbeeReply *lqiReply = coordinator->readLqiTableEntries();
    QSignalSpy lqiSpy(lqiReply, &ZigbeeReply::finished);
    QVERIFY(lqiSpy.wait(10000));
    QCOMPARE(coordinator->neighborTableRecords().count(), 2);
    bool found = false;
    foreach (const ZigbeeDeviceProfile::NeighborTableListRecord &record, coordinator->neighborTableRecords()) {
        if (record.shortAddress == 0x2222) {
            found = true;
            QCOMPARE(record.lqi, static_cast<quint8>(150));
            QCOMPARE(record.ieeeAddress, ZigbeeAddress(static_cast<quint64>(0x1122334455667722)));
            QCOMPARE(record.extendedPanId, setup.network->extendedPanId());
        }
    }
    QVERIFY(found);

    ZigbeeReply *rtgReply = coordinator->readRoutingTableEntries();
    QSignalSpy rtgSpy(rtgReply, &ZigbeeReply::finished);
    QVERIFY(rtgSpy.wait(10000));
    QCOMPARE(coordinator->routingTableRecords().count(), 1);
    QCOMPARE(coordinator->routingTableRecords().first().destinationAddress, static_cast<quint16>(0x3333));
    QCOMPARE(coordinator->routingTableRecords().first().nextHopAddress, static_cast<quint16>(0x1111));

    cleanupSetup(setup);
}

void TestSilabsNetwork::permitJoin()
{
    Setup setup;
    QVERIFY(startNetwork(setup));
    ZigbeeNetworkSilabs *network = setup.network;

    network->setPermitJoining(60);
    QTRY_VERIFY_WITH_TIMEOUT(network->permitJoiningEnabled(), 5000);
    QVERIFY(setup.stack->permitJoinOpen);
    // The routers are opened with a broadcast Mgmt_Permit_Join_req
    QTRY_VERIFY_WITH_TIMEOUT(!setup.stack->sentFrames.isEmpty(), 5000);
    QCOMPARE(setup.stack->sentFrames.last().clusterId, static_cast<quint16>(ZigbeeDeviceProfile::MgmtPermitJoinRequest));
    QCOMPARE(setup.stack->sentDestinations.last(), static_cast<quint16>(Zigbee::BroadcastAddressAllRouters));
    QCOMPARE(static_cast<quint8>(setup.stack->sentMessages.last().at(1)), static_cast<quint8>(60));

    network->setPermitJoining(0);
    QTRY_VERIFY_WITH_TIMEOUT(!network->permitJoiningEnabled(), 5000);
    QVERIFY(!setup.stack->permitJoinOpen);

    cleanupSetup(setup);
}

void TestSilabsNetwork::factoryReset()
{
    Setup setup;
    QVERIFY(startNetwork(setup));
    ZigbeeNetworkSilabs *network = setup.network;
    quint16 oldPanId = network->panId();
    QVERIFY(QFile::exists(setup.directory.path() + "/zigbee-network-" + network->networkUuid().toString().remove('{').remove('}') + "-silabs.conf"));

    network->factoryResetNetwork();
    QTRY_COMPARE_WITH_TIMEOUT(setup.stack->factoryResets + setup.stack->leaveCount > 0, true, 10000);
    // A fresh network is formed afterwards
    QTRY_VERIFY_WITH_TIMEOUT(network->state() == ZigbeeNetwork::StateRunning && network->panId() != oldPanId, 30000);
    QCOMPARE(network->macAddress(), ZigbeeAddress(setup.stack->eui64));

    cleanupSetup(setup);
}

int runTestSilabsNetwork(int argc, char **argv)
{
    TestSilabsNetwork test;
    return QTest::qExec(&test, argc, argv);
}

#include "testsilabsnetwork.moc"
