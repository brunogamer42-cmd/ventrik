$dllDeXP = @(
    'kernel32.dll', 'user32.dll', 'gdi32.dll', 'advapi32.dll', 'shell32.dll',
    'ole32.dll', 'oleaut32.dll', 'comctl32.dll', 'comdlg32.dll', 'shlwapi.dll',
    'ws2_32.dll', 'wsock32.dll', 'mswsock.dll', 'iphlpapi.dll', 'winmm.dll',
    'dsound.dll', 'd3d9.dll', 'imm32.dll', 'version.dll', 'crypt32.dll',
    'secur32.dll', 'rpcrt4.dll', 'setupapi.dll', 'winspool.drv', 'msimg32.dll',
    'uxtheme.dll', 'userenv.dll', 'psapi.dll', 'netapi32.dll', 'winhttp.dll',
    'wininet.dll', 'usp10.dll'
)

$dllDeCargaNormal = @(
    'kernel32.dll', 'user32.dll', 'gdi32.dll', 'advapi32.dll', 'shell32.dll',
    'ole32.dll', 'oleaut32.dll', 'rpcrt4.dll', 'comdlg32.dll', 'version.dll',
    'wldap32.dll', 'imagehlp.dll', 'lz32.dll', 'urlmon.dll', 'wininet.dll', 'ntdll.dll'
)

$soloDesdeVista = @(
    'GetTickCount64', 'InitializeSRWLock', 'AcquireSRWLockExclusive',
    'AcquireSRWLockShared', 'ReleaseSRWLockExclusive', 'ReleaseSRWLockShared',
    'TryAcquireSRWLockExclusive', 'TryAcquireSRWLockShared',
    'InitializeConditionVariable', 'SleepConditionVariableCS',
    'SleepConditionVariableSRW', 'WakeConditionVariable',
    'WakeAllConditionVariable', 'InitOnceExecuteOnce', 'InitOnceBeginInitialize',
    'InitOnceComplete', 'FlsAlloc', 'FlsFree', 'FlsGetValue', 'FlsSetValue',
    'InitializeCriticalSectionEx', 'CreateEventExW', 'CreateMutexExW',
    'CreateSemaphoreExW', 'CreateWaitableTimerExW', 'GetSystemTimePreciseAsFileTime',
    'LCMapStringEx', 'CompareStringEx', 'GetLocaleInfoEx', 'GetUserDefaultLocaleName',
    'LocaleNameToLCID', 'LCIDToLocaleName', 'GetCurrentProcessorNumber',
    'GetFileInformationByHandleEx', 'SetFileInformationByHandle',
    'GetFinalPathNameByHandleW', 'CreateSymbolicLinkW', 'QueryFullProcessImageNameW',
    'CancelIoEx', 'GetErrorMode', 'GetProductInfo', 'GetDynamicTimeZoneInformation',
    'InitializeProcThreadAttributeList', 'UpdateProcThreadAttribute',
    'CreateThreadpoolWork', 'SubmitThreadpoolWork', 'CreateThreadpoolTimer',
    'SetThreadpoolTimer', 'RaiseFailFastException', 'GetEnabledXStateFeatures',
    'SetDefaultDllDirectories', 'AddDllDirectory', 'SetThreadStackGuarantee',
    'GetLogicalProcessorInformationEx', 'GetActiveProcessorCount',
    'QueryUnbiasedInterruptTime', 'K32GetProcessMemoryInfo', 'K32EnumProcessModules',
    'SetThreadDescription', 'GetThreadDescription', 'WaitOnAddress',
    'WakeByAddressSingle', 'CreateFile2', 'GetOverlappedResultEx',
    'BCryptGenRandom', 'WSAPoll', 'inet_pton', 'inet_ntop', 'if_nametoindex',
    'InetPtonA', 'InetPtonW', 'InetNtopA', 'InetNtopW'
)
