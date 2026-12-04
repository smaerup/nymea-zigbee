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

#ifndef SILABS_H
#define SILABS_H

#include <QObject>

// Protocol definitions for Silicon Labs EmberZNet NCPs (EFR32 series), spoken
// over EZSP (EmberZNet Serial Protocol) on top of ASH (Asynchronous Serial Host).
//
// References: Silicon Labs UG100 (EZSP Reference Guide), UG101 (UART-EZSP /
// ASH Protocol Reference) and AN1310.

// The minimum EZSP protocol version we are able to talk to. Version 8 introduced
// the extended frame format with 16 bit frame IDs, all EFR32MG2x firmwares are
// far newer than that.
#define SILABS_EZSP_MIN_PROTOCOL_VERSION 8
// The newest EZSP protocol version this implementation has been written against.
#define SILABS_EZSP_MAX_PROTOCOL_VERSION 18

class Silabs
{
    Q_GADGET

public:
    // ASH reset / error codes as reported in RSTACK and ERROR frames
    enum NcpResetCode {
        NcpResetCodeUnknownReason = 0x00,
        NcpResetCodeExternal = 0x01,
        NcpResetCodePowerOn = 0x02,
        NcpResetCodeWatchdog = 0x03,
        NcpResetCodeAssert = 0x06,
        NcpResetCodeBootloader = 0x09,
        NcpResetCodeSoftware = 0x0B,
        NcpResetCodeExceededMaximumAckTimeoutCount = 0x51,
        NcpResetCodeUnknownEm3xxError = 0x80
    };
    Q_ENUM(NcpResetCode)

    enum EzspFrameId {
        // Configuration frames
        EzspFrameIdVersion = 0x0000,
        EzspFrameIdGetConfigurationValue = 0x0052,
        EzspFrameIdSetConfigurationValue = 0x0053,
        EzspFrameIdReadAttribute = 0x0108,
        EzspFrameIdWriteAttribute = 0x0109,
        EzspFrameIdAddEndpoint = 0x0002,
        EzspFrameIdSetPolicy = 0x0055,
        EzspFrameIdGetPolicy = 0x0056,
        EzspFrameIdSendPanIdUpdate = 0x0057,
        EzspFrameIdGetValue = 0x00AA,
        EzspFrameIdGetExtendedValue = 0x0003,
        EzspFrameIdSetValue = 0x00AB,
        EzspFrameIdSetPassiveAckConfig = 0x0105,

        // Utilities frames
        EzspFrameIdNop = 0x0005,
        EzspFrameIdEcho = 0x0081,
        EzspFrameIdInvalidCommand = 0x0058,
        EzspFrameIdCallback = 0x0006,
        EzspFrameIdNoCallbacks = 0x0007,
        EzspFrameIdSetToken = 0x0009,
        EzspFrameIdGetToken = 0x000A,
        EzspFrameIdGetMfgToken = 0x000B,
        EzspFrameIdSetMfgToken = 0x000C,
        EzspFrameIdStackTokenChangedHandler = 0x000D,
        EzspFrameIdGetRandomNumber = 0x0049,
        EzspFrameIdSetTimer = 0x000E,
        EzspFrameIdGetTimer = 0x004E,
        EzspFrameIdTimerHandler = 0x000F,
        EzspFrameIdDebugWrite = 0x0012,
        EzspFrameIdReadAndClearCounters = 0x0065,
        EzspFrameIdReadCounters = 0x00F1,
        EzspFrameIdCounterRolloverHandler = 0x00F2,
        EzspFrameIdDelayTest = 0x009D,
        EzspFrameIdGetLibraryStatus = 0x0001,
        EzspFrameIdGetXncpInfo = 0x0013,
        EzspFrameIdCustomFrame = 0x0047,
        EzspFrameIdCustomFrameHandler = 0x0054,
        EzspFrameIdGetEui64 = 0x0026,
        EzspFrameIdGetNodeId = 0x0027,
        EzspFrameIdGetPhyInterfaceCount = 0x00FC,
        EzspFrameIdGetTrueRandomEntropySource = 0x004F,
        EzspFrameIdGetTokenCount = 0x0100,
        EzspFrameIdGetTokenInfo = 0x0101,
        EzspFrameIdGetTokenData = 0x0102,
        EzspFrameIdSetTokenData = 0x0103,
        EzspFrameIdResetNode = 0x0104,
        EzspFrameIdTokenFactoryReset = 0x0077,

        // Networking frames
        EzspFrameIdSetManufacturerCode = 0x0015,
        EzspFrameIdSetPowerDescriptor = 0x0016,
        EzspFrameIdNetworkInit = 0x0017,
        EzspFrameIdNetworkState = 0x0018,
        EzspFrameIdStackStatusHandler = 0x0019,
        EzspFrameIdStartScan = 0x001A,
        EzspFrameIdEnergyScanResultHandler = 0x0048,
        EzspFrameIdNetworkFoundHandler = 0x001B,
        EzspFrameIdScanCompleteHandler = 0x001C,
        EzspFrameIdUnusedPanIdFoundHandler = 0x00D2,
        EzspFrameIdFindUnusedPanId = 0x00D3,
        EzspFrameIdStopScan = 0x001D,
        EzspFrameIdFormNetwork = 0x001E,
        EzspFrameIdJoinNetwork = 0x001F,
        EzspFrameIdJoinNetworkDirectly = 0x003B,
        EzspFrameIdLeaveNetwork = 0x0020,
        EzspFrameIdFindAndRejoinNetwork = 0x0021,
        EzspFrameIdPermitJoining = 0x0022,
        EzspFrameIdChildJoinHandler = 0x0023,
        EzspFrameIdEnergyScanRequest = 0x009C,
        EzspFrameIdGetNetworkParameters = 0x0028,
        EzspFrameIdGetRadioParameters = 0x00FD,
        EzspFrameIdGetParentChildParameters = 0x0029,
        EzspFrameIdGetChildData = 0x004A,
        EzspFrameIdSetChildData = 0x00AC,
        EzspFrameIdChildId = 0x0106,
        EzspFrameIdGetSourceRouteTableTotalSize = 0x00C3,
        EzspFrameIdGetSourceRouteTableFilledSize = 0x00C2,
        EzspFrameIdGetSourceRouteTableEntry = 0x00C1,
        EzspFrameIdGetNeighbor = 0x0079,
        EzspFrameIdGetNeighborFrameCounter = 0x003E,
        EzspFrameIdSetNeighborFrameCounter = 0x00AD,
        EzspFrameIdNeighborCount = 0x007A,
        EzspFrameIdGetRouteTableEntry = 0x007B,
        EzspFrameIdSetRadioPower = 0x0099,
        EzspFrameIdSetRadioChannel = 0x009A,
        EzspFrameIdSetRadioIeee802154CcaMode = 0x0095,
        EzspFrameIdSetConcentrator = 0x0010,
        EzspFrameIdSetBrokenRouteErrorCode = 0x0011,
        EzspFrameIdMultiPhyStart = 0x00F8,
        EzspFrameIdMultiPhyStop = 0x00F9,
        EzspFrameIdMultiPhySetRadioPower = 0x00FA,
        EzspFrameIdSendLinkPowerDeltaRequest = 0x00F7,
        EzspFrameIdMultiPhySetRadioChannel = 0x00FB,
        EzspFrameIdGetDutyCycleState = 0x0035,
        EzspFrameIdSetDutyCycleLimitsInStack = 0x0040,
        EzspFrameIdGetDutyCycleLimits = 0x004B,
        EzspFrameIdGetCurrentDutyCycle = 0x004C,
        EzspFrameIdDutyCycleHandler = 0x004D,
        EzspFrameIdGetFirstBeacon = 0x003D,
        EzspFrameIdGetNextBeacon = 0x0004,
        EzspFrameIdGetNumStoredBeacons = 0x0008,
        EzspFrameIdClearStoredBeacons = 0x003C,
        EzspFrameIdSetLogicalAndRadioChannel = 0x00B9,

        // Binding frames
        EzspFrameIdClearBindingTable = 0x002A,
        EzspFrameIdSetBinding = 0x002B,
        EzspFrameIdGetBinding = 0x002C,
        EzspFrameIdDeleteBinding = 0x002D,
        EzspFrameIdBindingIsActive = 0x002E,
        EzspFrameIdGetBindingRemoteNodeId = 0x002F,
        EzspFrameIdSetBindingRemoteNodeId = 0x0030,
        EzspFrameIdRemoteSetBindingHandler = 0x0031,
        EzspFrameIdRemoteDeleteBindingHandler = 0x0032,

        // Messaging frames
        EzspFrameIdMaximumPayloadLength = 0x0033,
        EzspFrameIdSendUnicast = 0x0034,
        EzspFrameIdSendBroadcast = 0x0036,
        EzspFrameIdProxyBroadcast = 0x0037,
        EzspFrameIdSendMulticast = 0x0038,
        EzspFrameIdSendMulticastWithAlias = 0x003A,
        EzspFrameIdSendReply = 0x0039,
        EzspFrameIdMessageSentHandler = 0x003F,
        EzspFrameIdSendManyToOneRouteRequest = 0x0041,
        EzspFrameIdPollForData = 0x0042,
        EzspFrameIdPollCompleteHandler = 0x0043,
        EzspFrameIdPollHandler = 0x0044,
        EzspFrameIdIncomingSenderEui64Handler = 0x0062,
        EzspFrameIdIncomingMessageHandler = 0x0045,
        EzspFrameIdSetSourceRouteDiscoveryMode = 0x005A,
        EzspFrameIdIncomingManyToOneRouteRequestHandler = 0x007D,
        EzspFrameIdIncomingRouteErrorHandler = 0x0080,
        EzspFrameIdIncomingNetworkStatusHandler = 0x00C4,
        EzspFrameIdIncomingRouteRecordHandler = 0x0059,
        EzspFrameIdSetSourceRoute = 0x00AE,
        EzspFrameIdUnicastCurrentNetworkKey = 0x0050,
        EzspFrameIdAddressTableEntryIsActive = 0x005B,
        EzspFrameIdSetAddressTableRemoteEui64 = 0x005C,
        EzspFrameIdSetAddressTableRemoteNodeId = 0x005D,
        EzspFrameIdGetAddressTableRemoteEui64 = 0x005E,
        EzspFrameIdGetAddressTableRemoteNodeId = 0x005F,
        EzspFrameIdSetExtendedTimeout = 0x007E,
        EzspFrameIdGetExtendedTimeout = 0x007F,
        EzspFrameIdReplaceAddressTableEntry = 0x0082,
        EzspFrameIdLookupNodeIdByEui64 = 0x0060,
        EzspFrameIdLookupEui64ByNodeId = 0x0061,
        EzspFrameIdGetMulticastTableEntry = 0x0063,
        EzspFrameIdSetMulticastTableEntry = 0x0064,
        EzspFrameIdIdConflictHandler = 0x007C,
        EzspFrameIdWriteNodeData = 0x00FE,
        EzspFrameIdSendRawMessage = 0x0096,
        EzspFrameIdSendRawMessageExtended = 0x0051,
        EzspFrameIdMacPassthroughMessageHandler = 0x0097,
        EzspFrameIdMacFilterMatchMessageHandler = 0x0046,
        EzspFrameIdRawTransmitCompleteHandler = 0x0098,
        EzspFrameIdSetMacPollFailureWaitTime = 0x00F4,

        // Security frames
        EzspFrameIdSetInitialSecurityState = 0x0068,
        EzspFrameIdGetCurrentSecurityState = 0x0069,
        EzspFrameIdGetKey = 0x006A, // Removed in EZSP 13, replaced by exportKey
        EzspFrameIdExportKey = 0x0114,
        EzspFrameIdImportKey = 0x0115,
        EzspFrameIdSwitchNetworkKeyHandler = 0x006E,
        EzspFrameIdGetKeyTableEntry = 0x0071, // Removed in EZSP 13
        EzspFrameIdSetKeyTableEntry = 0x0072, // Removed in EZSP 13
        EzspFrameIdFindKeyTableEntry = 0x0075,
        EzspFrameIdAddOrUpdateKeyTableEntry = 0x0066, // Removed in EZSP 13
        EzspFrameIdSendTrustCenterLinkKey = 0x0067,
        EzspFrameIdEraseKeyTableEntry = 0x0076,
        EzspFrameIdClearKeyTable = 0x00B1,
        EzspFrameIdRequestLinkKey = 0x0014,
        EzspFrameIdUpdateTcLinkKey = 0x006C,
        EzspFrameIdZigbeeKeyEstablishmentHandler = 0x009B,
        EzspFrameIdAddTransientLinkKey = 0x00AF, // Removed in EZSP 13, replaced by importTransientKey
        EzspFrameIdClearTransientLinkKeys = 0x006B,
        EzspFrameIdGetTransientLinkKey = 0x00CE,
        EzspFrameIdGetTransientKeyTableEntry = 0x006D,
        EzspFrameIdImportTransientKey = 0x0111,
        EzspFrameIdExportTransientKeyByIndex = 0x0112,
        EzspFrameIdExportTransientKeyByEui = 0x0113,
        EzspFrameIdImportLinkKey = 0x010E,
        EzspFrameIdExportLinkKeyByIndex = 0x010F,
        EzspFrameIdExportLinkKeyByEui = 0x010D,
        EzspFrameIdCheckKeyContext = 0x0110,
        EzspFrameIdGetApsKeyInfo = 0x010C,
        EzspFrameIdGetNetworkKeyInfo = 0x0116,

        // Trust center frames
        EzspFrameIdTrustCenterJoinHandler = 0x0024,
        EzspFrameIdBroadcastNextNetworkKey = 0x0073,
        EzspFrameIdBroadcastNetworkKeySwitch = 0x0074,
        EzspFrameIdBecomeTrustCenter = 0x0077, // Removed in EZSP 13 (ID reused by tokenFactoryReset)
        EzspFrameIdAesMmoHash = 0x006F,
        EzspFrameIdRemoveDevice = 0x00A8,
        EzspFrameIdUnicastNwkKeyUpdate = 0x00A9,

        // Bootloader frames
        EzspFrameIdLaunchStandaloneBootloader = 0x008F,
        EzspFrameIdSendBootloadMessage = 0x0090,
        EzspFrameIdGetStandaloneBootloaderVersionPlatMicroPhy = 0x0091,
        EzspFrameIdIncomingBootloadMessageHandler = 0x0092,
        EzspFrameIdBootloadTransmitCompleteHandler = 0x0093,
        EzspFrameIdAesEncrypt = 0x0094,

        // Green power frames
        EzspFrameIdGpProxyTableProcessGpPairing = 0x00C9,
        EzspFrameIdDGpSend = 0x00C6,
        EzspFrameIdDGpSentHandler = 0x00C7,
        EzspFrameIdGpepIncomingMessageHandler = 0x00C5,
        EzspFrameIdGpProxyTableGetEntry = 0x00C8,
        EzspFrameIdGpProxyTableLookup = 0x00C0,
        EzspFrameIdGpSinkTableGetEntry = 0x00DD,
        EzspFrameIdGpSinkTableLookup = 0x00DE,
        EzspFrameIdGpSinkTableSetEntry = 0x00DF,
        EzspFrameIdGpSinkTableRemoveEntry = 0x00E0,
        EzspFrameIdGpSinkTableFindOrAllocateEntry = 0x00E1,
        EzspFrameIdGpSinkTableClearAll = 0x00E2,
        EzspFrameIdGpSinkTableInit = 0x0070,
        EzspFrameIdGpSinkCommission = 0x010A,
        EzspFrameIdGpTranslationTableClear = 0x010B,
        EzspFrameIdGpSinkTableGetNumberOfActiveEntries = 0x0118
    };
    Q_ENUM(EzspFrameId)

    // Status codes of the EZSP layer itself
    enum EzspStatus {
        EzspStatusSuccess = 0x00,
        EzspStatusAshInProgress = 0x20,
        EzspStatusHostFatalError = 0x21,
        EzspStatusAshNcpFatalError = 0x22,
        EzspStatusDataFrameTooLong = 0x23,
        EzspStatusDataFrameTooShort = 0x24,
        EzspStatusNoTxSpace = 0x25,
        EzspStatusNoRxSpace = 0x26,
        EzspStatusNoRxData = 0x27,
        EzspStatusNotConnected = 0x28,
        EzspStatusErrorVersionNotSet = 0x30,
        EzspStatusErrorInvalidFrameId = 0x31,
        EzspStatusErrorWrongDirection = 0x32,
        EzspStatusErrorTruncated = 0x33,
        EzspStatusErrorOverflow = 0x34,
        EzspStatusErrorOutOfMemory = 0x35,
        EzspStatusErrorInvalidValue = 0x36,
        EzspStatusErrorInvalidId = 0x37,
        EzspStatusErrorInvalidCall = 0x38,
        EzspStatusErrorNoResponse = 0x39,
        EzspStatusErrorCommandTooLong = 0x40,
        EzspStatusErrorQueueFull = 0x41,
        EzspStatusErrorCommandFiltered = 0x42,
        EzspStatusErrorSecurityKeyAlreadySet = 0x43,
        EzspStatusErrorSecurityTypeInvalid = 0x44,
        EzspStatusErrorSecurityParametersInvalid = 0x45,
        EzspStatusErrorSecurityParametersAlreadySet = 0x46,
        EzspStatusErrorSecurityKeyNotSet = 0x47,
        EzspStatusErrorSecurityParametersNotSet = 0x48,
        EzspStatusErrorUnsupportedControl = 0x49,
        EzspStatusErrorUnsecureFrame = 0x4A,
        EzspStatusAshErrorVersion = 0x50,
        EzspStatusAshErrorTimeouts = 0x51,
        EzspStatusAshErrorResetFail = 0x52,
        EzspStatusAshErrorNcpReset = 0x53,
        EzspStatusErrorSerialInit = 0x54,
        EzspStatusAshErrorNcpType = 0x55,
        EzspStatusAshErrorResetMethod = 0x56,
        EzspStatusAshErrorXonXoff = 0x57,
        EzspStatusAshStarted = 0x70,
        EzspStatusAshConnected = 0x71,
        EzspStatusAshDisconnected = 0x72,
        EzspStatusAshAckTimeout = 0x73,
        EzspStatusAshCancelled = 0x74,
        EzspStatusAshOutOfSequence = 0x75,
        EzspStatusAshBadCrc = 0x76,
        EzspStatusAshCommError = 0x77,
        EzspStatusAshBadAckNum = 0x78,
        EzspStatusAshTooShort = 0x79,
        EzspStatusAshTooLong = 0x7A,
        EzspStatusAshBadControl = 0x7B,
        EzspStatusAshBadLength = 0x7C,
        EzspStatusNoError = 0xFF
    };
    Q_ENUM(EzspStatus)

    // EmberStatus, used by EZSP < 14. From EZSP 14 on most frames return a 32 bit sl_status_t.
    enum EmberStatus {
        EmberStatusSuccess = 0x00,
        EmberStatusErrFatal = 0x01,
        EmberStatusBadArgument = 0x02,
        EmberStatusNotFound = 0x03,
        EmberStatusEepromMfgStackVersionMismatch = 0x04,
        EmberStatusEepromMfgVersionMismatch = 0x06,
        EmberStatusEepromStackVersionMismatch = 0x07,
        EmberStatusNoBuffers = 0x18,
        EmberStatusSerialInvalidBaudRate = 0x20,
        EmberStatusSerialInvalidPort = 0x21,
        EmberStatusSerialTxOverflow = 0x22,
        EmberStatusSerialRxOverflow = 0x23,
        EmberStatusSerialRxFrameError = 0x24,
        EmberStatusSerialRxParityError = 0x25,
        EmberStatusSerialRxEmpty = 0x26,
        EmberStatusSerialRxOverrunError = 0x27,
        EmberStatusMacNoData = 0x31,
        EmberStatusMacJoinedNetwork = 0x32,
        EmberStatusMacBadScanDuration = 0x33,
        EmberStatusMacIncorrectScanType = 0x34,
        EmberStatusMacInvalidChannelMask = 0x35,
        EmberStatusMacCommandTransmitFailure = 0x36,
        EmberStatusMacTransmitQueueFull = 0x39,
        EmberStatusMacUnknownHeaderType = 0x3A,
        EmberStatusMacAckHeaderType = 0x3B,
        EmberStatusMacScanning = 0x3D,
        EmberStatusMacNoAckReceived = 0x40,
        EmberStatusMacIndirectTimeout = 0x42,
        EmberStatusDeliveryFailed = 0x66,
        EmberStatusBindingIndexOutOfRange = 0x69,
        EmberStatusAddressTableIndexOutOfRange = 0x6A,
        EmberStatusInvalidBindingIndex = 0x6C,
        EmberStatusInvalidCall = 0x70,
        EmberStatusCostNotKnown = 0x71,
        EmberStatusMaxMessageLimitReached = 0x72,
        EmberStatusMessageTooLong = 0x74,
        EmberStatusBindingIsActive = 0x75,
        EmberStatusAddressTableEntryIsActive = 0x76,
        EmberStatusTransmissionSuspended = 0x77,
        EmberStatusSecurityStateNotSet = 0xA8,
        EmberStatusKeyTableInvalidAddress = 0xB3,
        EmberStatusSecurityConfigurationInvalid = 0xB7,
        EmberStatusTooSoonForSwitchKey = 0xB8,
        EmberStatusSignatureVerifyFailure = 0xB9,
        EmberStatusKeyNotAuthorized = 0xBB,
        EmberStatusSecurityDataInvalid = 0xBD,
        EmberStatusIdDiscoveryFailed = 0xC8,
        EmberStatusNoApsAck = 0xC9,
        EmberStatusApsMessageCanceled = 0xCA,
        EmberStatusSendUnicastRouteDiscoveryUnderway = 0xCD,
        EmberStatusSendUnicastFailure = 0xCE,
        EmberStatusSendUnicastNoRoute = 0xCF,
        EmberStatusNetworkUp = 0x90,
        EmberStatusNetworkDown = 0x91,
        EmberStatusJoinFailed = 0x94,
        EmberStatusMoveFailed = 0x96,
        EmberStatusCannotJoinAsRouter = 0x98,
        EmberStatusNodeIdChanged = 0x99,
        EmberStatusPanIdChanged = 0x9A,
        EmberStatusChannelChanged = 0x9B,
        EmberStatusNetworkOpened = 0x9C,
        EmberStatusNetworkClosed = 0x9D,
        EmberStatusNoBeacons = 0xAB,
        EmberStatusReceivedKeyInTheClear = 0xAC,
        EmberStatusNoNetworkKeyReceived = 0xAD,
        EmberStatusNoLinkKeyReceived = 0xAE,
        EmberStatusPreconfiguredKeyRequired = 0xAF,
        EmberStatusNotJoined = 0x93,
        EmberStatusInvalidSecurityLevel = 0x95,
        EmberStatusNetworkBusy = 0xA1,
        EmberStatusInvalidEndpoint = 0xA3,
        EmberStatusBindingHasChanged = 0xA4,
        EmberStatusInsufficientRandomData = 0xA5,
        EmberStatusApsEncryptionError = 0xA6,
        EmberStatusSourceRouteFailure = 0xA9,
        EmberStatusManyToOneRouteFailure = 0xAA,
        EmberStatusStackAndHardwareMismatch = 0xB0,
        EmberStatusIndexOutOfRange = 0xB1,
        EmberStatusTableFull = 0xB4,
        EmberStatusTableEntryErased = 0xB6,
        EmberStatusLibraryNotPresent = 0xB5,
        EmberStatusOperationInProgress = 0xBA
    };
    Q_ENUM(EmberStatus)

    // sl_status_t, the status type used by EZSP >= 14 (Simplicity SDK / EmberZNet 8).
    // Only the codes relevant for the Zigbee stack are listed here.
    enum SlStatus {
        SlStatusOk = 0x0000,
        SlStatusFail = 0x0001,
        SlStatusInvalidState = 0x0002,
        SlStatusNotReady = 0x0003,
        SlStatusBusy = 0x0004,
        SlStatusInProgress = 0x0005,
        SlStatusAbort = 0x0006,
        SlStatusTimeout = 0x0007,
        SlStatusPermission = 0x0008,
        SlStatusNotSupported = 0x000F,
        SlStatusNotInitialized = 0x0011,
        SlStatusNetworkUp = 0x0015,
        SlStatusNetworkDown = 0x0016,
        SlStatusNotJoined = 0x0017,
        SlStatusNoBeacons = 0x0018,
        SlStatusAllocationFailed = 0x0019,
        SlStatusNoMoreResource = 0x001A,
        SlStatusEmpty = 0x001B,
        SlStatusFull = 0x001C,
        SlStatusInvalidParameter = 0x0021,
        SlStatusInvalidConfiguration = 0x0023,
        SlStatusInvalidIndex = 0x0027,
        SlStatusInvalidKey = 0x0029,
        SlStatusNotFound = 0x002D,
        SlStatusAlreadyExists = 0x002E,
        SlStatusMessageTooLong = 0x0038,
        SlStatusMacNoAckReceived = 0x0040,
        SlStatusZigbeePacketHandoffDropped = 0x0C01,
        SlStatusZigbeeDeliveryFailed = 0x0C02,
        SlStatusZigbeeMaxMessageLimitReached = 0x0C03,
        SlStatusZigbeeBindingIsActive = 0x0C04,
        SlStatusZigbeeAddressTableEntryIsActive = 0x0C05,
        SlStatusZigbeeMoveFailed = 0x0C06,
        SlStatusZigbeeNodeIdChanged = 0x0C07,
        SlStatusZigbeeInvalidSecurityLevel = 0x0C08,
        SlStatusZigbeeIeeeAddressDiscoveryInProgress = 0x0C09,
        SlStatusZigbeeApsEncryptionError = 0x0C0A,
        SlStatusZigbeeSecurityStateNotSet = 0x0C0B,
        SlStatusZigbeeTooSoonForSwitchKey = 0x0C0C,
        SlStatusZigbeeSignatureVerifyFailure = 0x0C0D,
        SlStatusZigbeeKeyNotAuthorized = 0x0C0E,
        SlStatusZigbeeBindingHasChanged = 0x0C0F,
        SlStatusZigbeeTrustCenterSwapEuiHasChanged = 0x0C10,
        SlStatusZigbeeTrustCenterSwapEuiHasNotChanged = 0x0C11,
        SlStatusZigbeeInsufficientRandomData = 0x0C12,
        SlStatusZigbeeSourceRouteFailure = 0x0C13,
        SlStatusZigbeeManyToOneRouteFailure = 0x0C14,
        SlStatusZigbeeStackAndHardwareMismatch = 0x0C15,
        SlStatusZigbeePanIdChanged = 0x0C16,
        SlStatusZigbeeChannelChanged = 0x0C17,
        SlStatusZigbeeNetworkOpened = 0x0C18,
        SlStatusZigbeeNetworkClosed = 0x0C19,
        SlStatusZigbeeReceivedKeyInTheClear = 0x0C1A,
        SlStatusZigbeeNoNetworkKeyReceived = 0x0C1B,
        SlStatusZigbeeNoLinkKeyReceived = 0x0C1C,
        SlStatusZigbeePreconfiguredKeyRequired = 0x0C1D,
        SlStatusZigbeeEzspError = 0x0C1E
    };
    Q_ENUM(SlStatus)

    enum EzspConfigId {
        EzspConfigIdPacketBufferCount = 0x01,
        EzspConfigIdNeighborTableSize = 0x02,
        EzspConfigIdApsUnicastMessageCount = 0x03,
        EzspConfigIdBindingTableSize = 0x04,
        EzspConfigIdAddressTableSize = 0x05,
        EzspConfigIdMulticastTableSize = 0x06,
        EzspConfigIdRouteTableSize = 0x07,
        EzspConfigIdDiscoveryTableSize = 0x08,
        EzspConfigIdStackProfile = 0x0C,
        EzspConfigIdSecurityLevel = 0x0D,
        EzspConfigIdMaxHops = 0x10,
        EzspConfigIdMaxEndDeviceChildren = 0x11,
        EzspConfigIdIndirectTransmissionTimeout = 0x12,
        EzspConfigIdEndDevicePollTimeout = 0x13,
        EzspConfigIdTxPowerMode = 0x17,
        EzspConfigIdDisableRelay = 0x18,
        EzspConfigIdTrustCenterAddressCacheSize = 0x19,
        EzspConfigIdSourceRouteTableSize = 0x1A,
        EzspConfigIdFragmentWindowSize = 0x1C,
        EzspConfigIdFragmentDelayMs = 0x1D,
        EzspConfigIdKeyTableSize = 0x1E,
        EzspConfigIdApsAckTimeout = 0x1F,
        EzspConfigIdBeaconJitterDuration = 0x20,
        EzspConfigIdPanIdConflictReportThreshold = 0x22,
        EzspConfigIdRequestKeyTimeout = 0x24,
        EzspConfigIdCertificateTableSize = 0x29,
        EzspConfigIdApplicationZdoFlags = 0x2A,
        EzspConfigIdBroadcastTableSize = 0x2B,
        EzspConfigIdMacFilterTableSize = 0x2C,
        EzspConfigIdSupportedNetworks = 0x2D,
        EzspConfigIdSendMulticastsToSleepyAddress = 0x2E,
        EzspConfigIdZllGroupAddresses = 0x2F,
        EzspConfigIdZllRssiThreshold = 0x30,
        EzspConfigIdMtorrFlowControl = 0x33,
        EzspConfigIdRetryQueueSize = 0x34,
        EzspConfigIdNewBroadcastEntryThreshold = 0x35,
        EzspConfigIdTransientKeyTimeoutS = 0x36,
        EzspConfigIdBroadcastMinAcksNeeded = 0x37,
        EzspConfigIdTcRejoinsUsingWellKnownKeyTimeoutS = 0x38,
        EzspConfigIdCtuneValue = 0x39,
        EzspConfigIdAssumeTcConcentratorType = 0x40,
        EzspConfigIdGpProxyTableSize = 0x41,
        EzspConfigIdGpSinkTableSize = 0x42
    };
    Q_ENUM(EzspConfigId)

    enum EzspValueId {
        EzspValueIdTokenStackNodeData = 0x00,
        EzspValueIdMacPassthroughFlags = 0x01,
        EzspValueIdEmbernetPassthroughSourceAddress = 0x02,
        EzspValueIdFreeBuffers = 0x03,
        EzspValueIdUartSynchCallbacks = 0x04,
        EzspValueIdMaximumIncomingTransferSize = 0x05,
        EzspValueIdMaximumOutgoingTransferSize = 0x06,
        EzspValueIdStackTokenWriting = 0x07,
        EzspValueIdStackIsPerformingRejoin = 0x08,
        EzspValueIdMacFilterList = 0x09,
        EzspValueIdExtendedSecurityBitmask = 0x0A,
        EzspValueIdNodeShortId = 0x0B,
        EzspValueIdDescriptorCapability = 0x0C,
        EzspValueIdStackDeviceRequestSequenceNumber = 0x0D,
        EzspValueIdRadioHoldOff = 0x0E,
        EzspValueIdEndpointFlags = 0x0F,
        EzspValueIdMfgSecurityConfig = 0x10,
        EzspValueIdVersionInfo = 0x11,
        EzspValueIdNextHostRejoinReason = 0x12,
        EzspValueIdLastRejoinReason = 0x13,
        EzspValueIdNextZigbeeSequenceNumber = 0x14,
        EzspValueIdCcaThreshold = 0x15,
        EzspValueIdSetCounterThreshold = 0x17,
        EzspValueIdResetCounterThresholds = 0x18,
        EzspValueIdClearCounters = 0x19,
        EzspValueIdNwkFrameCounter = 0x23,
        EzspValueIdApsFrameCounter = 0x24,
        EzspValueIdRetryDeviceType = 0x25,
        EzspValueIdEnableR21Behavior = 0x29,
        EzspValueIdAntennaMode = 0x30,
        EzspValueIdEnablePta = 0x31,
        EzspValueIdPtaOptions = 0x32,
        EzspValueIdMfglibOptions = 0x33,
        EzspValueIdUseNegotiatedPowerByLpd = 0x34,
        EzspValueIdAntennaRxMode = 0x38,
        EzspValueIdNwkKeyTimeout = 0x39,
        EzspValueIdForceTxAfterFailedCcaAttempts = 0x3A,
        EzspValueIdTransientKeyTimeoutS = 0x3B,
        EzspValueIdCoulombCounterUsage = 0x3C,
        EzspValueIdMaxBeaconsToStore = 0x3D,
        EzspValueIdEndDeviceTimeoutOptionsMask = 0x3E,
        EzspValueIdEndDeviceKeepAliveSupportMode = 0x3F,
        EzspValueIdActiveRadioConfig = 0x41,
        EzspValueIdTransientDeviceTimeout = 0x43,
        EzspValueIdKeyStorageVersion = 0x44,
        EzspValueIdDelayedJoinActivation = 0x45,
        EzspValueIdMaxNwkRetries = 0x46,
        EzspValueIdRejoinMode = 0x47,
        EzspValueIdJoinUseInstallCodeEnable = 0x48
    };
    Q_ENUM(EzspValueId)

    enum EzspExtendedValueId {
        EzspExtendedValueIdEndpointFlags = 0x00,
        EzspExtendedValueIdLastLeaveReason = 0x01,
        EzspExtendedValueIdGetSourceRouteOverhead = 0x02
    };
    Q_ENUM(EzspExtendedValueId)

    enum EzspPolicyId {
        EzspPolicyIdTrustCenter = 0x00,
        EzspPolicyIdBindingModification = 0x01,
        EzspPolicyIdUnicastReplies = 0x02,
        EzspPolicyIdPollHandler = 0x03,
        EzspPolicyIdMessageContentsInCallback = 0x04,
        EzspPolicyIdTcKeyRequest = 0x05,
        EzspPolicyIdAppKeyRequest = 0x06,
        EzspPolicyIdPacketValidateLibrary = 0x07,
        EzspPolicyIdZll = 0x08,
        EzspPolicyIdTcRejoinsUsingWellKnownKey = 0x09
    };
    Q_ENUM(EzspPolicyId)

    // Decision bitmask used for the trust center policy
    enum EzspDecisionBitmaskFlag {
        EzspDecisionBitmaskDefaultConfiguration = 0x00,
        EzspDecisionBitmaskAllowJoins = 0x01,
        EzspDecisionBitmaskAllowUnsecuredRejoins = 0x02,
        EzspDecisionBitmaskSendKeyInClear = 0x04,
        EzspDecisionBitmaskIgnoreUnsecuredRejoins = 0x08,
        EzspDecisionBitmaskJoinsUseInstallCodeKey = 0x10,
        EzspDecisionBitmaskDeferJoins = 0x20
    };
    Q_ENUM(EzspDecisionBitmaskFlag)
    Q_DECLARE_FLAGS(EzspDecisionBitmask, EzspDecisionBitmaskFlag)

    enum EzspDecisionId {
        EzspDecisionIdAllowJoins = 0x00,
        EzspDecisionIdAllowPreconfiguredKeyJoins = 0x01,
        EzspDecisionIdAllowRejoinsOnly = 0x02,
        EzspDecisionIdDisallowAllJoinsAndRejoins = 0x03,
        EzspDecisionIdAllowJoinsRejoinsHaveLinkKey = 0x04,
        EzspDecisionIdIgnoreTrustCenterRejoins = 0x05,
        EzspDecisionIdBdbJoinUsesInstallCodeKey = 0x06,
        EzspDecisionIdDeferJoinsRejoinsHaveLinkKey = 0x07,
        EzspDecisionIdDisallowBindingModification = 0x10,
        EzspDecisionIdAllowBindingModification = 0x11,
        EzspDecisionIdCheckBindingModificationsAreValidEndpointClusters = 0x12,
        EzspDecisionIdHostWillNotSupplyReply = 0x20,
        EzspDecisionIdHostWillSupplyReply = 0x21,
        EzspDecisionIdPollHandlerIgnore = 0x30,
        EzspDecisionIdPollHandlerCallback = 0x31,
        EzspDecisionIdMessageTagOnlyInCallback = 0x40,
        EzspDecisionIdMessageTagAndContentsInCallback = 0x41,
        EzspDecisionIdDenyTcKeyRequests = 0x50,
        EzspDecisionIdAllowTcKeyRequestsAndSendCurrentKey = 0x51,
        EzspDecisionIdAllowTcKeyRequestAndGenerateNewKey = 0x52,
        EzspDecisionIdDenyAppKeyRequests = 0x60,
        EzspDecisionIdAllowAppKeyRequests = 0x61,
        EzspDecisionIdPacketValidateLibraryChecksEnabled = 0x62,
        EzspDecisionIdPacketValidateLibraryChecksDisabled = 0x63
    };
    Q_ENUM(EzspDecisionId)

    enum EmberNodeType {
        EmberNodeTypeUnknownDevice = 0x00,
        EmberNodeTypeCoordinator = 0x01,
        EmberNodeTypeRouter = 0x02,
        EmberNodeTypeEndDevice = 0x03,
        EmberNodeTypeSleepyEndDevice = 0x04
    };
    Q_ENUM(EmberNodeType)

    enum EmberNetworkStatus {
        EmberNetworkStatusNoNetwork = 0x00,
        EmberNetworkStatusJoiningNetwork = 0x01,
        EmberNetworkStatusJoinedNetwork = 0x02,
        EmberNetworkStatusJoinedNetworkNoParent = 0x03,
        EmberNetworkStatusLeavingNetwork = 0x04
    };
    Q_ENUM(EmberNetworkStatus)

    enum EmberIncomingMessageType {
        EmberIncomingMessageTypeUnicast = 0x00,
        EmberIncomingMessageTypeUnicastReply = 0x01,
        EmberIncomingMessageTypeMulticast = 0x02,
        EmberIncomingMessageTypeMulticastLoopback = 0x03,
        EmberIncomingMessageTypeBroadcast = 0x04,
        EmberIncomingMessageTypeBroadcastLoopback = 0x05,
        EmberIncomingMessageTypeManyToOneRouteRequest = 0x06
    };
    Q_ENUM(EmberIncomingMessageType)

    enum EmberOutgoingMessageType {
        EmberOutgoingMessageTypeDirect = 0x00,
        EmberOutgoingMessageTypeViaAddressTable = 0x01,
        EmberOutgoingMessageTypeViaBinding = 0x02,
        EmberOutgoingMessageTypeMulticast = 0x03,
        EmberOutgoingMessageTypeMulticastWithAlias = 0x04,
        EmberOutgoingMessageTypeBroadcastWithAlias = 0x05,
        EmberOutgoingMessageTypeBroadcast = 0x06
    };
    Q_ENUM(EmberOutgoingMessageType)

    enum EmberApsOption {
        EmberApsOptionNone = 0x0000,
        EmberApsOptionEncryptWithTransientKey = 0x0001,
        EmberApsOptionUseAliasSequenceNumber = 0x0002,
        EmberApsOptionDsaSign = 0x0010,
        EmberApsOptionEncryption = 0x0020,
        EmberApsOptionRetry = 0x0040,
        EmberApsOptionEnableRouteDiscovery = 0x0100,
        EmberApsOptionForceRouteDiscovery = 0x0200,
        EmberApsOptionSourceEui64 = 0x0400,
        EmberApsOptionDestinationEui64 = 0x0800,
        EmberApsOptionEnableAddressDiscovery = 0x1000,
        EmberApsOptionPollResponse = 0x2000,
        EmberApsOptionZdoResponseRequired = 0x4000,
        EmberApsOptionFragment = 0x8000
    };
    Q_ENUM(EmberApsOption)
    Q_DECLARE_FLAGS(EmberApsOptions, EmberApsOption)

    enum EmberJoinDecision {
        EmberJoinDecisionUsePreconfiguredKey = 0x00,
        EmberJoinDecisionSendKeyInTheClear = 0x01,
        EmberJoinDecisionDenyJoin = 0x02,
        EmberJoinDecisionNoAction = 0x03,
        EmberJoinDecisionAllowRejoinsOnly = 0x04
    };
    Q_ENUM(EmberJoinDecision)

    enum EmberDeviceUpdate {
        EmberDeviceUpdateStandardSecuritySecuredRejoin = 0x00,
        EmberDeviceUpdateStandardSecurityUnsecuredJoin = 0x01,
        EmberDeviceUpdateDeviceLeft = 0x02,
        EmberDeviceUpdateStandardSecurityUnsecuredRejoin = 0x03
    };
    Q_ENUM(EmberDeviceUpdate)

    enum EmberInitialSecurityBitmaskFlag {
        EmberInitialSecurityStandardSecurityMode = 0x0000,
        EmberInitialSecurityDistributedTrustCenterMode = 0x0002,
        EmberInitialSecurityTrustCenterGlobalLinkKey = 0x0004,
        EmberInitialSecurityPreconfiguredNetworkKeyMode = 0x0008,
        EmberInitialSecurityHaveTrustCenterEui64 = 0x0040,
        EmberInitialSecurityTrustCenterUsesHashedLinkKey = 0x0084,
        EmberInitialSecurityHavePreconfiguredKey = 0x0100,
        EmberInitialSecurityHaveNetworkKey = 0x0200,
        EmberInitialSecurityGetLinkKeyWhenJoining = 0x0400,
        EmberInitialSecurityRequireEncryptedKey = 0x0800,
        EmberInitialSecurityNoFrameCounterReset = 0x1000,
        EmberInitialSecurityGetPreconfiguredKeyFromInstallCode = 0x2000
    };
    Q_ENUM(EmberInitialSecurityBitmaskFlag)
    Q_DECLARE_FLAGS(EmberInitialSecurityBitmask, EmberInitialSecurityBitmaskFlag)

    // EZSP frame control bits (low byte)
    enum EzspFrameControlFlag {
        EzspFrameControlResponse = 0x80,
        EzspFrameControlNetworkIndexMask = 0x60,
        EzspFrameControlCallbackTypeMask = 0x18,
        EzspFrameControlCallbackTypeSync = 0x08,
        EzspFrameControlCallbackTypeAsync = 0x10,
        EzspFrameControlCallbackPending = 0x04,
        EzspFrameControlTruncated = 0x02,
        EzspFrameControlOverflow = 0x01
    };
    Q_ENUM(EzspFrameControlFlag)

    // Stack types as returned by the version command
    enum EzspStackType {
        EzspStackTypeMesh = 0x02
    };
    Q_ENUM(EzspStackType)

    static QString ezspVersionString(quint16 stackVersion);
};

Q_DECLARE_OPERATORS_FOR_FLAGS(Silabs::EzspDecisionBitmask)
Q_DECLARE_OPERATORS_FOR_FLAGS(Silabs::EmberApsOptions)
Q_DECLARE_OPERATORS_FOR_FLAGS(Silabs::EmberInitialSecurityBitmask)

#endif // SILABS_H
