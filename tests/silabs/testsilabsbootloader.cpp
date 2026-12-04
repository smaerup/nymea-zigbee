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

#include "geckobootloader.h"
#include "simulatedncp.h"
#include "simulatedbootloader.h"

class TestSilabsBootloader : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void gblDetection();
    void xmodemCrc();
    void xmodemPacket();
    void upload_data();
    void upload();
    void uploadAborted();
    void noBootloader();
    void rejectInvalidImage();

private:
    static QByteArray buildImage(int size);
};

void TestSilabsBootloader::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false");
}

QByteArray TestSilabsBootloader::buildImage(int size)
{
    QByteArray image = QByteArray::fromHex("eb17a60300000000");
    for (int i = image.length(); i < size; i++)
        image.append(static_cast<char>((i * 7) & 0xFF));
    return image.left(size);
}

void TestSilabsBootloader::gblDetection()
{
    QVERIFY(GeckoBootloader::isGblFile(buildImage(64)));
    QVERIFY(!GeckoBootloader::isGblFile(QByteArray::fromHex("eb17a603")));
    QVERIFY(!GeckoBootloader::isGblFile(QByteArray(64, 'x')));
}

void TestSilabsBootloader::xmodemCrc()
{
    // CRC-16/XMODEM check value
    QCOMPARE(GeckoBootloader::xmodemCrc("123456789"), static_cast<quint16>(0x31C3));
    QCOMPARE(GeckoBootloader::xmodemCrc(QByteArray()), static_cast<quint16>(0x0000));
}

void TestSilabsBootloader::xmodemPacket()
{
    QByteArray packet = GeckoBootloader::buildXmodemPacket(1, "abc");
    QCOMPARE(packet.length(), 133);
    QCOMPARE(static_cast<quint8>(packet.at(0)), static_cast<quint8>(0x01));
    QCOMPARE(static_cast<quint8>(packet.at(1)), static_cast<quint8>(0x01));
    QCOMPARE(static_cast<quint8>(packet.at(2)), static_cast<quint8>(0xFE));
    QCOMPARE(packet.mid(3, 3), QByteArray("abc"));
    // Padded with SUB
    QCOMPARE(packet.mid(6, 125), QByteArray(125, 0x1A));
    quint16 crc = GeckoBootloader::xmodemCrc(packet.mid(3, 128));
    QCOMPARE(static_cast<quint8>(packet.at(131)), static_cast<quint8>(crc >> 8));
    QCOMPARE(static_cast<quint8>(packet.at(132)), static_cast<quint8>(crc & 0xFF));

    // Block numbers wrap around
    QCOMPARE(static_cast<quint8>(GeckoBootloader::buildXmodemPacket(0, "x").at(2)), static_cast<quint8>(0xFF));
}

void TestSilabsBootloader::upload_data()
{
    QTest::addColumn<int>("size");
    QTest::addColumn<int>("nakBlocks");
    QTest::newRow("one block") << 100 << 0;
    QTest::newRow("exact blocks") << 512 << 0;
    QTest::newRow("block number wrap") << 300 * 128 + 17 << 0;
    QTest::newRow("retransmissions") << 1000 << 3;
}

void TestSilabsBootloader::upload()
{
    QFETCH(int, size);
    QFETCH(int, nakBlocks);

    SimulatedNcp ncp;
    SimulatedBootloader bootloader(&ncp);
    bootloader.nakBlocks = nakBlocks;
    bootloader.activate();
    QString port = ncp.openPty();
    QVERIFY(!port.isEmpty());

    QByteArray image = buildImage(size);
    GeckoBootloader flasher;
    QSignalSpy finishedSpy(&flasher, &GeckoBootloader::finished);
    QSignalSpy progressSpy(&flasher, &GeckoBootloader::progressChanged);
    QVERIFY(flasher.flash(port, 115200, image));
    QVERIFY(!flasher.flash(port, 115200, image)); // already running
    QVERIFY(finishedSpy.wait(60000));
    QCOMPARE(finishedSpy.first().at(0).toBool(), true);

    int blocks = (size + 127) / 128;
    QCOMPARE(bootloader.blocksReceived, blocks);
    QCOMPARE(bootloader.naksSent, nakBlocks);
    QCOMPARE(bootloader.receivedImage.left(size), image);
    QCOMPARE(bootloader.receivedImage.mid(size), QByteArray(blocks * 128 - size, 0x1A));
    QVERIFY(bootloader.applicationStarted);
    QCOMPARE(progressSpy.last().at(0).toInt(), 100);
    QVERIFY(!flasher.isRunning());
}

void TestSilabsBootloader::uploadAborted()
{
    SimulatedNcp ncp;
    SimulatedBootloader bootloader(&ncp);
    bootloader.corruptUpload = true;
    bootloader.activate();
    QString port = ncp.openPty();

    GeckoBootloader flasher;
    QSignalSpy finishedSpy(&flasher, &GeckoBootloader::finished);
    QVERIFY(flasher.flash(port, 115200, buildImage(300)));
    QVERIFY(finishedSpy.wait(20000));
    QCOMPARE(finishedSpy.first().at(0).toBool(), false);
    QVERIFY(finishedSpy.first().at(1).toString().contains("aborted"));
    QVERIFY(!bootloader.applicationStarted);
}

void TestSilabsBootloader::noBootloader()
{
    // Nothing answers on the line
    SimulatedNcp ncp;
    ncp.rawReceiver = [](const QByteArray &){};
    QString port = ncp.openPty();

    GeckoBootloader flasher;
    QSignalSpy finishedSpy(&flasher, &GeckoBootloader::finished);
    QVERIFY(flasher.flash(port, 115200, buildImage(300)));
    QVERIFY(finishedSpy.wait(20000));
    QCOMPARE(finishedSpy.first().at(0).toBool(), false);
}

void TestSilabsBootloader::rejectInvalidImage()
{
    SimulatedNcp ncp;
    QString port = ncp.openPty();
    GeckoBootloader flasher;
    QVERIFY(!flasher.flash(port, 115200, QByteArray(300, 'x')));
    QVERIFY(!flasher.flash("/dev/does-not-exist", 115200, buildImage(300)));
    QVERIFY(!flasher.isRunning());
}

int runTestSilabsBootloader(int argc, char **argv)
{
    TestSilabsBootloader test;
    return QTest::qExec(&test, argc, argv);
}

#include "testsilabsbootloader.moc"
