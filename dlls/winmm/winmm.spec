# ordinal exports
2 stdcall @(ptr long long) winmmbase.PlaySoundA
3 stub @
4 stub @

@ stdcall CloseDriver(long long long) winmmbase.CloseDriver
@ stdcall DefDriverProc(long long long long long) winmmbase.DefDriverProc
@ stdcall DriverCallback(long long long long long long long) winmmbase.DriverCallback
@ stdcall DrvClose(long long long) winmmbase.CloseDriver
@ stdcall DrvDefDriverProc(long long long long long) winmmbase.DefDriverProc
@ stdcall DrvGetModuleHandle(long) winmmbase.GetDriverModuleHandle
@ stdcall DrvOpen(wstr wstr long) winmmbase.OpenDriver
@ stdcall DrvOpenA(str str long) winmmbase.OpenDriverA
@ stdcall DrvSendMessage(long long long long) winmmbase.SendDriverMessage
@ stdcall GetDriverFlags(long) winmmbase.GetDriverFlags
@ stdcall GetDriverModuleHandle(long) winmmbase.GetDriverModuleHandle
@ stdcall NotifyCallbackData(long long long long) winmmbase.NotifyCallbackData
@ stdcall OpenDriver(wstr wstr long) winmmbase.OpenDriver
@ stdcall OpenDriverA(str str long) winmmbase.OpenDriverA
@ stdcall PlaySound(ptr long long) winmmbase.PlaySoundA
@ stdcall PlaySoundA(ptr long long) winmmbase.PlaySoundA
@ stdcall PlaySoundW(ptr long long) winmmbase.PlaySoundW
@ stdcall SendDriverMessage(long long long long) winmmbase.SendDriverMessage
@ stdcall WOW32DriverCallback(long long long long long long long) winmmbase.WOW32DriverCallback
@ stdcall WOW32ResolveMultiMediaHandle(long long long long long) winmmbase.WOW32ResolveMultiMediaHandle
@ stdcall WOWAppExit(long) winmmbase.WOWAppExit
@ stdcall aux32Message(long long long long long) winmmbase.aux32Message
@ stdcall auxGetDevCapsA(long ptr long) winmmbase.auxGetDevCapsA
@ stdcall auxGetDevCapsW(long ptr long) winmmbase.auxGetDevCapsW
@ stdcall auxGetNumDevs() winmmbase.auxGetNumDevs
@ stdcall auxGetVolume(long ptr) winmmbase.auxGetVolume
@ stdcall auxOutMessage(long long long long) winmmbase.auxOutMessage
@ stdcall auxSetVolume(long long) winmmbase.auxSetVolume
@ stdcall joy32Message(long long long long long) winmmbase.joy32Message
@ stdcall joyConfigChanged(long) winmmbase.joyConfigChanged
@ stdcall joyGetDevCapsA(long ptr long) winmmbase.joyGetDevCapsA
@ stdcall joyGetDevCapsW(long ptr long) winmmbase.joyGetDevCapsW
@ stdcall joyGetNumDevs() winmmbase.joyGetNumDevs
@ stdcall joyGetPos(long ptr) winmmbase.joyGetPos
@ stdcall joyGetPosEx(long ptr) winmmbase.joyGetPosEx
@ stdcall joyGetThreshold(long ptr) winmmbase.joyGetThreshold
@ stdcall joyReleaseCapture(long) winmmbase.joyReleaseCapture
@ stdcall joySetCapture(long long long long) winmmbase.joySetCapture
@ stdcall joySetThreshold(long long) winmmbase.joySetThreshold
@ stdcall mci32Message(long long long long long) winmmbase.mci32Message
@ stdcall mciDriverNotify(long long long) winmmbase.mciDriverNotify
@ stdcall mciDriverYield(long) winmmbase.mciDriverYield
@ stdcall mciExecute(str) winmmbase.mciExecute
@ stdcall mciFreeCommandResource(long) winmmbase.mciFreeCommandResource
@ stdcall mciGetCreatorTask(long) winmmbase.mciGetCreatorTask
@ stdcall mciGetDeviceIDA(str) winmmbase.mciGetDeviceIDA
@ stdcall mciGetDeviceIDFromElementIDA(long str) winmmbase.mciGetDeviceIDFromElementIDA
@ stdcall mciGetDeviceIDFromElementIDW(long wstr) winmmbase.mciGetDeviceIDFromElementIDW
@ stdcall mciGetDeviceIDW(wstr) winmmbase.mciGetDeviceIDW
@ stdcall mciGetDriverData(long) winmmbase.mciGetDriverData
@ stdcall mciGetErrorStringA(long ptr long) winmmbase.mciGetErrorStringA
@ stdcall mciGetErrorStringW(long ptr long) winmmbase.mciGetErrorStringW
@ stdcall mciGetYieldProc(long ptr) winmmbase.mciGetYieldProc
@ stdcall mciLoadCommandResource(long wstr long) winmmbase.mciLoadCommandResource
@ stdcall mciSendCommandA(long long long long) winmmbase.mciSendCommandA
@ stdcall mciSendCommandW(long long long long) winmmbase.mciSendCommandW
@ stdcall mciSendStringA(str ptr long long) winmmbase.mciSendStringA
@ stdcall mciSendStringW(wstr ptr long long) winmmbase.mciSendStringW
@ stdcall mciSetDriverData(long long) winmmbase.mciSetDriverData
@ stdcall mciSetYieldProc(long ptr long) winmmbase.mciSetYieldProc
@ stdcall mid32Message(long long long long long) winmmbase.mid32Message
@ stdcall midiConnect(long long ptr) winmmbase.midiConnect
@ stdcall midiDisconnect(long long ptr) winmmbase.midiDisconnect
@ stdcall midiInAddBuffer(long ptr long) winmmbase.midiInAddBuffer
@ stdcall midiInClose(long) winmmbase.midiInClose
@ stdcall midiInGetDevCapsA(long ptr long) winmmbase.midiInGetDevCapsA
@ stdcall midiInGetDevCapsW(long ptr long) winmmbase.midiInGetDevCapsW
@ stdcall midiInGetErrorTextA(long ptr long) winmmbase.midiOutGetErrorTextA
@ stdcall midiInGetErrorTextW(long ptr long) winmmbase.midiOutGetErrorTextW
@ stdcall midiInGetID(long ptr) winmmbase.midiInGetID
@ stdcall midiInGetNumDevs() winmmbase.midiInGetNumDevs
@ stdcall midiInMessage(long long long long) winmmbase.midiInMessage
@ stdcall midiInOpen(ptr long long long long) winmmbase.midiInOpen
@ stdcall midiInPrepareHeader(long ptr long) winmmbase.midiInPrepareHeader
@ stdcall midiInReset(long) winmmbase.midiInReset
@ stdcall midiInStart(long) winmmbase.midiInStart
@ stdcall midiInStop(long) winmmbase.midiInStop
@ stdcall midiInUnprepareHeader(long ptr long) winmmbase.midiInUnprepareHeader
@ stdcall midiOutCacheDrumPatches(long long ptr long) winmmbase.midiOutCacheDrumPatches
@ stdcall midiOutCachePatches(long long ptr long) winmmbase.midiOutCachePatches
@ stdcall midiOutClose(long) winmmbase.midiOutClose
@ stdcall midiOutGetDevCapsA(long ptr long) winmmbase.midiOutGetDevCapsA
@ stdcall midiOutGetDevCapsW(long ptr long) winmmbase.midiOutGetDevCapsW
@ stdcall midiOutGetErrorTextA(long ptr long) winmmbase.midiOutGetErrorTextA
@ stdcall midiOutGetErrorTextW(long ptr long) winmmbase.midiOutGetErrorTextW
@ stdcall midiOutGetID(long ptr) winmmbase.midiOutGetID
@ stdcall midiOutGetNumDevs() winmmbase.midiOutGetNumDevs
@ stdcall midiOutGetVolume(long ptr) winmmbase.midiOutGetVolume
@ stdcall midiOutLongMsg(long ptr long) winmmbase.midiOutLongMsg
@ stdcall midiOutMessage(long long long long) winmmbase.midiOutMessage
@ stdcall midiOutOpen(ptr long long long long) winmmbase.midiOutOpen
@ stdcall midiOutPrepareHeader(long ptr long) winmmbase.midiOutPrepareHeader
@ stdcall midiOutReset(long) winmmbase.midiOutReset
@ stdcall midiOutSetVolume(long long) winmmbase.midiOutSetVolume
@ stdcall midiOutShortMsg(long long) winmmbase.midiOutShortMsg
@ stdcall midiOutUnprepareHeader(long ptr long) winmmbase.midiOutUnprepareHeader
@ stdcall midiStreamClose(long) winmmbase.midiStreamClose
@ stdcall midiStreamOpen(ptr ptr long long long long) winmmbase.midiStreamOpen
@ stdcall midiStreamOut(long ptr long) winmmbase.midiStreamOut
@ stdcall midiStreamPause(long) winmmbase.midiStreamPause
@ stdcall midiStreamPosition(long ptr long) winmmbase.midiStreamPosition
@ stdcall midiStreamProperty(long ptr long) winmmbase.midiStreamProperty
@ stdcall midiStreamRestart(long) winmmbase.midiStreamRestart
@ stdcall midiStreamStop(long) winmmbase.midiStreamStop
@ stdcall mixerClose(long) winmmbase.mixerClose
@ stdcall mixerGetControlDetailsA(long ptr long) winmmbase.mixerGetControlDetailsA
@ stdcall mixerGetControlDetailsW(long ptr long) winmmbase.mixerGetControlDetailsW
@ stdcall mixerGetDevCapsA(long ptr long) winmmbase.mixerGetDevCapsA
@ stdcall mixerGetDevCapsW(long ptr long) winmmbase.mixerGetDevCapsW
@ stdcall mixerGetID(long ptr long) winmmbase.mixerGetID
@ stdcall mixerGetLineControlsA(long ptr long) winmmbase.mixerGetLineControlsA
@ stdcall mixerGetLineControlsW(long ptr long) winmmbase.mixerGetLineControlsW
@ stdcall mixerGetLineInfoA(long ptr long) winmmbase.mixerGetLineInfoA
@ stdcall mixerGetLineInfoW(long ptr long) winmmbase.mixerGetLineInfoW
@ stdcall mixerGetNumDevs() winmmbase.mixerGetNumDevs
@ stdcall mixerMessage(long long long long) winmmbase.mixerMessage
@ stdcall mixerOpen(ptr long long long long) winmmbase.mixerOpen
@ stdcall mixerSetControlDetails(long ptr long) winmmbase.mixerSetControlDetails
@ stdcall mmDrvInstall(ptr ptr ptr long) winmmbase.mmDrvInstall
@ stdcall mmGetCurrentTask() winmmbase.mmGetCurrentTask
@ stdcall mmTaskBlock(long) winmmbase.mmTaskBlock
@ stdcall mmTaskCreate(ptr ptr long) winmmbase.mmTaskCreate
@ stdcall mmTaskSignal(long) winmmbase.mmTaskSignal
@ stdcall mmTaskYield() winmmbase.mmTaskYield
@ stdcall mmioAdvance(long ptr long) winmmbase.mmioAdvance
@ stdcall mmioAscend(long ptr long) winmmbase.mmioAscend
@ stdcall mmioClose(long long) winmmbase.mmioClose
@ stdcall mmioCreateChunk(long ptr long) winmmbase.mmioCreateChunk
@ stdcall mmioDescend(long ptr ptr long) winmmbase.mmioDescend
@ stdcall mmioFlush(long long) winmmbase.mmioFlush
@ stdcall mmioGetInfo(long ptr long) winmmbase.mmioGetInfo
@ stub mmioInstallIOProc16
@ stdcall mmioInstallIOProcA(long ptr long) winmmbase.mmioInstallIOProcA
@ stdcall mmioInstallIOProcW(long ptr long) winmmbase.mmioInstallIOProcW
@ stdcall mmioOpenA(str ptr long) winmmbase.mmioOpenA
@ stdcall mmioOpenW(wstr ptr long) winmmbase.mmioOpenW
@ stdcall mmioRead(long ptr long) winmmbase.mmioRead
@ stdcall mmioRenameA(str str ptr long) winmmbase.mmioRenameA
@ stdcall mmioRenameW(wstr wstr ptr long) winmmbase.mmioRenameW
@ stdcall mmioSeek(long long long) winmmbase.mmioSeek
@ stdcall mmioSendMessage(long long long long) winmmbase.mmioSendMessage
@ stdcall mmioSetBuffer(long ptr long long) winmmbase.mmioSetBuffer
@ stdcall mmioSetInfo(long ptr long) winmmbase.mmioSetInfo
@ stdcall mmioStringToFOURCCA(str long) winmmbase.mmioStringToFOURCCA
@ stdcall mmioStringToFOURCCW(wstr long) winmmbase.mmioStringToFOURCCW
@ stdcall mmioWrite(long ptr long) winmmbase.mmioWrite
@ stdcall mmsystemGetVersion() winmmbase.mmsystemGetVersion
@ stdcall mod32Message(long long long long long) winmmbase.mod32Message
@ stdcall mxd32Message(long long long long long) winmmbase.mxd32Message
@ stdcall sndPlaySoundA(ptr long) winmmbase.sndPlaySoundA
@ stdcall sndPlaySoundW(ptr long) winmmbase.sndPlaySoundW
@ stdcall tid32Message(long long long long long) winmmbase.tid32Message
@ stdcall timeBeginPeriod(long) winmmbase.timeBeginPeriod
@ stdcall timeEndPeriod(long) winmmbase.timeEndPeriod
@ stdcall timeGetDevCaps(ptr long) winmmbase.timeGetDevCaps
@ stdcall timeGetSystemTime(ptr long) winmmbase.timeGetSystemTime
@ stdcall timeGetTime() winmmbase.timeGetTime
@ stdcall timeKillEvent(long) winmmbase.timeKillEvent
@ stdcall timeSetEvent(long long ptr long long) winmmbase.timeSetEvent
@ stdcall waveInAddBuffer(long ptr long) winmmbase.waveInAddBuffer
@ stdcall waveInClose(long) winmmbase.waveInClose
@ stdcall waveInGetDevCapsA(long ptr long) winmmbase.waveInGetDevCapsA
@ stdcall waveInGetDevCapsW(long ptr long) winmmbase.waveInGetDevCapsW
@ stdcall waveInGetErrorTextA(long ptr long) winmmbase.waveOutGetErrorTextA
@ stdcall waveInGetErrorTextW(long ptr long) winmmbase.waveOutGetErrorTextW
@ stdcall waveInGetID(long ptr) winmmbase.waveInGetID
@ stdcall waveInGetNumDevs() winmmbase.waveInGetNumDevs
@ stdcall waveInGetPosition(long ptr long) winmmbase.waveInGetPosition
@ stdcall waveInMessage(long long long long) winmmbase.waveInMessage
@ stdcall waveInOpen(ptr long ptr long long long) winmmbase.waveInOpen
@ stdcall waveInPrepareHeader(long ptr long) winmmbase.waveInPrepareHeader
@ stdcall waveInReset(long) winmmbase.waveInReset
@ stdcall waveInStart(long) winmmbase.waveInStart
@ stdcall waveInStop(long) winmmbase.waveInStop
@ stdcall waveInUnprepareHeader(long ptr long) winmmbase.waveInUnprepareHeader
@ stdcall waveOutBreakLoop(long) winmmbase.waveOutBreakLoop
@ stdcall waveOutClose(long) winmmbase.waveOutClose
@ stdcall waveOutGetDevCapsA(long ptr long) winmmbase.waveOutGetDevCapsA
@ stdcall waveOutGetDevCapsW(long ptr long) winmmbase.waveOutGetDevCapsW
@ stdcall waveOutGetErrorTextA(long ptr long) winmmbase.waveOutGetErrorTextA
@ stdcall waveOutGetErrorTextW(long ptr long) winmmbase.waveOutGetErrorTextW
@ stdcall waveOutGetID(long ptr) winmmbase.waveOutGetID
@ stdcall waveOutGetNumDevs() winmmbase.waveOutGetNumDevs
@ stdcall waveOutGetPitch(long ptr) winmmbase.waveOutGetPitch
@ stdcall waveOutGetPlaybackRate(long ptr) winmmbase.waveOutGetPlaybackRate
@ stdcall waveOutGetPosition(long ptr long) winmmbase.waveOutGetPosition
@ stdcall waveOutGetVolume(long ptr) winmmbase.waveOutGetVolume
@ stdcall waveOutMessage(long long long long) winmmbase.waveOutMessage
@ stdcall waveOutOpen(ptr long ptr long long long) winmmbase.waveOutOpen
@ stdcall waveOutPause(long) winmmbase.waveOutPause
@ stdcall waveOutPrepareHeader(long ptr long) winmmbase.waveOutPrepareHeader
@ stdcall waveOutReset(long) winmmbase.waveOutReset
@ stdcall waveOutRestart(long) winmmbase.waveOutRestart
@ stdcall waveOutSetPitch(long long) winmmbase.waveOutSetPitch
@ stdcall waveOutSetPlaybackRate(long long) winmmbase.waveOutSetPlaybackRate
@ stdcall waveOutSetVolume(long long) winmmbase.waveOutSetVolume
@ stdcall waveOutUnprepareHeader(long ptr long) winmmbase.waveOutUnprepareHeader
@ stdcall waveOutWrite(long ptr long) winmmbase.waveOutWrite
@ stdcall wid32Message(long long long long long) winmmbase.wid32Message
@ stdcall wod32Message(long long long long long) winmmbase.wod32Message
# MigrateAllDrivers
# MigrateSoundEvents
# WinmmLogoff
# WinmmLogon
# winmmDbgOut
# winmmSetDebugLevel
