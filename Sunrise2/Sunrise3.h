#pragma once

#ifndef SUNRISE3_H
#define SUNRISE3_H
#include "stdafx.h"

extern BOOL bIsDevkit;
extern BOOL bDisableXNotify;
extern BOOL bAllowRetailPlayers;
extern BOOL bClearCacheOnLaunch;
extern BOOL bLogEventsToStdout;
extern BOOL bEnableDevkitSockpatch;
extern BOOL bAutoUpdate;
extern BOOL bIniLoaded;
extern char BlamnetDomain[256];
extern char DefaultBlamnetDomain[21];

VOID SpoofTitleVersion(PLDR_DATA_TABLE_ENTRY moduleTable);
VOID SetupHaloPatches();
VOID RegisterHaloServer();
BOOL IsHalo(DWORD titleId);

#ifdef SUNRISE_AUTO_UPDATE
// Starts the background update check (update/console.cpp).
VOID StartAutoUpdate();
// Reboots into an update the check installed, if there is one. Called when a
// Halo title launches, the only time the updater may reboot the console.
VOID RebootIfUpdateInstalled();
#endif

#endif