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

#include <QCoreApplication>

int runTestSilabs(int argc, char **argv);
int runTestSilabsController(int argc, char **argv);
int runTestSilabsNetwork(int argc, char **argv);
int runTestSilabsBootloader(int argc, char **argv);

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    int result = 0;
    result |= runTestSilabs(argc, argv);
    result |= runTestSilabsController(argc, argv);
    result |= runTestSilabsBootloader(argc, argv);
    result |= runTestSilabsNetwork(argc, argv);
    return result;
}
