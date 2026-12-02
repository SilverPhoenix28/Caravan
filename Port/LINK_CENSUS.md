# Link census (GCC, all client objects + port_compat)

380 unresolved symbols, 0 multiply defined.

## Win32 / CRT shims (Port/compat) (213)

- `AddFontResourceExA`
- `AdjustWindowRect`
- `BCryptCloseAlgorithmProvider`
- `BCryptDecrypt`
- `BCryptDestroyKey`
- `BCryptGenerateSymmetricKey`
- `BCryptGetProperty`
- `BCryptOpenAlgorithmProvider`
- `BCryptSetProperty`
- `CharNextExA`
- `CharPrevExA`
- `ClientCos(float)`
- `ClientSin(float)`
- `ClientToScreen`
- `ClipCursor`
- `CloseClipboard`
- `CloseHandle`
- `CoInitialize`
- `CoUninitialize`
- `CopyFileA`
- `CreateCompatibleDC`
- `CreateDIBSection`
- `CreateDirectoryA`
- `CreateFileA`
- `CreateFileMappingA`
- `CreateFileMappingW`
- `CreateFileW`
- `CreateFontA`
- `CreateFontIndirectA`
- `CreateMutexA`
- `CreatePolygonRgn`
- `CreateProcessA`
- `CreateSemaphoreA`
- `CreateSolidBrush`
- `CreateThread`
- `CreateWindowExA`
- `CryptAcquireContextA`
- `CryptAcquireContextW`
- `CryptCreateHash`
- `CryptDecrypt`
- `CryptDeriveKey`
- `CryptDestroyHash`
- `CryptDestroyKey`
- `CryptHashData`
- `CryptImportKey`
- `CryptReleaseContext`
- `CryptVerifySignatureW`
- `DefWindowProcA`
- `DeleteCriticalSection`
- `DeleteDC`
- `DeleteFileA`
- `DeleteObject`
- `DestroyWindow`
- `Direct3DCreate9Ex`
- `DispatchMessageA`
- `EmptyClipboard`
- `EnterCriticalSection`
- `EnumFontFamiliesExA`
- `EnumerateDisplayModesDX7(unsigned int)`
- `ExitProcess`
- `FillRgn`
- `FindClose`
- `FindFirstFileA`
- `FindNextFileA`
- `FindWindowA`
- `FreeLibrary`
- `Gdiplus::FontFamily::GetFamilyName(wchar_t*, unsigned short) const`
- `Gdiplus::GdiplusShutdown(unsigned long)`
- `Gdiplus::GdiplusStartup(unsigned long*, Gdiplus::GdiplusStartupInput const*, void*)`
- `Gdiplus::PrivateFontCollection::AddFontFile(wchar_t const*)`
- `Gdiplus::PrivateFontCollection::GetFamilies(int, Gdiplus::FontFamily*, int*) const`
- `GetActiveWindow`
- `GetAdaptersInfo`
- `GetAsyncKeyState`
- `GetCharABCWidthsW`
- `GetClientRect`
- `GetClipboardData`
- `GetCurrentDirectoryA`
- `GetCurrentObject`
- `GetCurrentProcess`
- `GetCurrentThread`
- `GetCurrentThreadId`
- `GetCursorPos`
- `GetDC`
- `GetExitCodeThread`
- `GetFileSize`
- `GetFileSizeEx`
- `GetKeyState`
- `GetKeyboardLayout`
- `GetLastError`
- `GetLocalTime`
- `GetModuleFileNameA`
- `GetProcAddress`
- `GetProcessHeap`
- `GetStockObject`
- `GetSystemInfo`
- `GetSystemMetrics`
- `GetSystemTime`
- `GetTextExtentPoint32W`
- `GetTickCount`
- `GetTimeZoneInformation`
- `GetUserDefaultLangID`
- `GetVersionExA`
- `GetWindowRect`
- `GlobalAlloc`
- `GlobalLock`
- `GlobalMemoryStatus`
- `GlobalUnWire`
- `HeapCompact`
- `ImmGetCandidateListW`
- `ImmGetCompositionStringA`
- `ImmGetCompositionStringW`
- `ImmGetContext`
- `ImmGetConversionStatus`
- `ImmGetVirtualKey`
- `ImmNotifyIME`
- `ImmReleaseContext`
- `ImmSetConversionStatus`
- `InitializeCriticalSection`
- `IsDBCSLeadByte`
- `IsDebuggerPresent`
- `IsIconic`
- `IsLegacyWindows()`
- `LeaveCriticalSection`
- `LoadCursorA`
- `LoadIconA`
- `LoadLibraryA`
- `MapViewOfFile`
- `MessageBoxA`
- `MoveWindow`
- `MulDiv`
- `MultiByteToWideChar`
- `OpenClipboard`
- `OpenProcess`
- `OutputDebugStringA`
- `PathFindExtensionA`
- `PeekMessageA`
- `PostThreadMessageA`
- `PtInRect`
- `QueryPerformanceFrequency`
- `RaiseException`
- `ReadFile`
- `RegCloseKey`
- `RegCreateKeyExA`
- `RegOpenKeyExA`
- `RegQueryValueExA`
- `RegSetValueExA`
- `RegisterClassA`
- `ReleaseCapture`
- `ReleaseMutex`
- `ReleaseSemaphore`
- `RemoveDirectoryA`
- `RemoveFontResourceExA`
- `RemoveProtectionTools()`
- `ResumeThread`
- `SHFileOperationA`
- `ScreenToClient`
- `SelectObject`
- `SendMessageA`
- `SetBkColor`
- `SetBkMode`
- `SetCapture`
- `SetClipboardData`
- `SetCursor`
- `SetFileAttributesA`
- `SetFilePointer`
- `SetFilePointerEx`
- `SetFocus`
- `SetPriorityClass`
- `SetRect`
- `SetTextColor`
- `SetThreadPriority`
- `ShellExecuteA`
- `ShowCursor`
- `ShowWindow`
- `Sleep`
- `StrStrIW`
- `SysAllocStringLen`
- `SysFreeString`
- `TextOutW`
- `TranslateMessage`
- `UnmapViewOfFile`
- `UpdateWindow`
- `ValidateRect`
- `VirtualAlloc`
- `VirtualFree`
- `VirtualProtect`
- `VirtualQuery`
- `WSACleanup`
- `WSAGetLastError`
- `WSAStartup`
- `WaitForMultipleObjects`
- `WaitForSingleObject`
- `WideCharToMultiByte`
- `WriteFile`
- `_beginthreadex`
- `_mbsbtype`
- `_setmbcp(int)`
- `_spawnl(int, char const*, char const*, ...)`
- `_splitpath(char const*, char*, char*, char*, char*)`
- `_splitpath_s(char const*, char*, unsigned long, char*, unsigned long, char*, unsigned long, char*, unsigned long)`
- `_wfopen(wchar_t const*, wchar_t const*)`
- `closesocket`
- `ioctlsocket`
- `lstrcmpiA`
- `lstrcpynA`
- `lstrlenA`
- `rodecomp_port_mbsstr`
- `timeBeginPeriod`
- `timeEndPeriod`
- `timeGetDevCaps`
- `timeGetTime`
- `timeSetEvent`

## Miles API on miniaudio (phase 7) (47)

- `AIL_3D_room_type`
- `AIL_3D_sample_status`
- `AIL_3D_speaker_type`
- `AIL_WAV_info`
- `AIL_allocate_3D_sample_handle`
- `AIL_allocate_sample_handle`
- `AIL_close_3D_listener`
- `AIL_close_3D_provider`
- `AIL_close_digital_driver`
- `AIL_close_stream`
- `AIL_decompress_ADPCM`
- `AIL_decompress_ASI`
- `AIL_end_3D_sample`
- `AIL_end_sample`
- `AIL_enumerate_3D_providers`
- `AIL_file_type`
- `AIL_init_sample`
- `AIL_mem_free_lock`
- `AIL_open_3D_listener`
- `AIL_open_3D_provider`
- `AIL_open_digital_driver`
- `AIL_open_stream`
- `AIL_pause_stream`
- `AIL_release_3D_sample_handle`
- `AIL_release_sample_handle`
- `AIL_sample_status`
- `AIL_set_3D_orientation`
- `AIL_set_3D_position`
- `AIL_set_3D_room_type`
- `AIL_set_3D_sample_distances`
- `AIL_set_3D_sample_effects_level`
- `AIL_set_3D_sample_file`
- `AIL_set_3D_sample_volume`
- `AIL_set_3D_speaker_type`
- `AIL_set_preference`
- `AIL_set_redist_directory`
- `AIL_set_sample_file`
- `AIL_set_sample_volume`
- `AIL_set_stream_loop_count`
- `AIL_set_stream_volume`
- `AIL_shutdown`
- `AIL_start_3D_sample`
- `AIL_start_sample`
- `AIL_start_stream`
- `AIL_startup`
- `AIL_stream_status`
- `AIL_stream_volume`

## Granny2 (stub) (46)

- `GrannyBuildWorldPose`
- `GrannyControlModelsNext`
- `GrannyCopyMeshIndices`
- `GrannyCopyMeshVertices`
- `GrannyCopyTextureImage`
- `GrannyDeformVertices`
- `GrannyFreeCompletedModelControls`
- `GrannyFreeControl`
- `GrannyFreeFile`
- `GrannyFreeFileSection`
- `GrannyFreeLocalPose`
- `GrannyFreeMeshBinding`
- `GrannyFreeMeshDeformer`
- `GrannyFreeModelInstance`
- `GrannyFreeWorldPose`
- `GrannyGetControlDurationLeft`
- `GrannyGetFileInfo`
- `GrannyGetMaterialTextureByType`
- `GrannyGetMeshBindingToBoneIndices`
- `GrannyGetMeshBytesPerIndex`
- `GrannyGetMeshIndexCount`
- `GrannyGetMeshIndices`
- `GrannyGetMeshTriangleGroups`
- `GrannyGetMeshVertexCount`
- `GrannyGetMeshVertexType`
- `GrannyGetMeshVertices`
- `GrannyGetSecondsElapsed`
- `GrannyGetSourceSkeleton`
- `GrannyGetSystemSeconds`
- `GrannyGetWorldPoseComposite4x4`
- `GrannyInstantiateModel`
- `GrannyMeshIsRigid`
- `GrannyNewLocalPose`
- `GrannyNewMeshBinding`
- `GrannyNewMeshDeformer`
- `GrannyNewWorldPose`
- `GrannyPNT332VertexType`
- `GrannyPlayControlledAnimation`
- `GrannyRGBA8888PixelFormat`
- `GrannyReadEntireFileFromMemory`
- `GrannySampleModelAnimations`
- `GrannySetControlActive`
- `GrannySetControlLoopCount`
- `GrannySetModelClock`
- `GrannyTextureHasAlpha`
- `GrannyVersionsMatch_`

## Security stubs (18)

- `CNProtectGameGuardMgr::Create()`
- `CNProtectGameGuardMgr::Destroy()`
- `CNProtectGameGuardMgr::ErrorMessage[abi:cxx11]()`
- `CNProtectGameGuardMgr::HasError()`
- `CNProtectGameGuardMgr::IncrementCounter()`
- `CNProtectGameGuardMgr::ProcessAuth(int, int)`
- `CNProtectGameGuardMgr::Send(char const*)`
- `CNProtectGameGuardMgr::SetError(char const*, int, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >)`
- `CNProtectGameGuardMgr::SetHwnd(HWND__*)`
- `CNProtectGameGuardMgr::Stop()`
- `CNProtectGameGuardMgr::Tick()`
- `CThemidaMgr::Check()`
- `CThemidaMgr::Create()`
- `CThemidaMgr::Destroy()`
- `CThemidaMgr::StopThread()`
- `g_nProtectGameGuardMgr`
- `s_themidaKeyA`
- `s_themidaThreadHandle`

## Bink (stub / FFmpeg) (12)

- `BinkClose`
- `BinkCopyToBuffer`
- `BinkDoFrame`
- `BinkGetError`
- `BinkNextFrame`
- `BinkOpen`
- `BinkOpenDirectSound`
- `BinkPause`
- `BinkSetSoundSystem`
- `BinkSetVolume`
- `BinkShouldSkip`
- `BinkWait`

## Defined in excluded DX7/DX9 units (port definitions, phase 3) (9)

- `CRenderer::ClearFrame()`
- `CRenderer::DrawBackBufferText(int, int, char const*, unsigned int)`
- `ClearDirectDrawModes()`
- `SquareRoot(float)`
- `g_configuredBitsPerPixel`
- `g_configuredFullscreen`
- `g_configuredScreenHeight`
- `g_configuredScreenWidth`
- `g_multitexture`

## Stove SDK (stub) (7)

- `CStoveMgr::CStoveMgr()`
- `CStoveMgr::FetchAllProducts()`
- `CStoveMgr::FetchStoveTermsAgreement()`
- `CStoveMgr::GetAccessToken()`
- `CStoveMgr::RunCallback()`
- `CStoveMgr::StartPurchase(std::vector<ITEM_INFO, std::allocator<ITEM_INFO> > const&)`
- `g_stoveMgr`

## Embedded browser (stub) (7)

- `CWebBrowser::MatchesWindow(HWND__*) const`
- `CWebBrowser::Navigate(std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >)`
- `CWebBrowser::Poll()`
- `CWebBrowser::ShowAuxiliary(unsigned char)`
- `CWebBrowser::~CWebBrowser()`
- `UIWindowMgr::EnsureSpecialBrowser(int, int)`
- `UIWindowMgr::FindBrowser(HWND__*)`

## Excluded render units (RenderAdapter.cpp, DX7) (6)

- `CRenderSystemDX7::CRenderSystemDX7()`
- `EnumerateRenderAdapters(int)`
- `RenderAdapter::Matches(RenderAdapter const&) const`
- `RenderSystemHolder::CreateSurface(unsigned int, unsigned int)`
- `RenderSystemHolder::RenderSystemHolder()`
- `SelectedRenderAdapter()`

## Instantiations the MSVC linkage preludes / ODR provide (port linkage TU, phase 3) (5)

- `CTokenizer::operator[][abi:cxx11](int)`
- `CUIListBoxEx<AdventureGuide::CUIItemInfo, AdventureGuide::CItemData>::OnCreate(int, int)`
- `CUIListBoxEx<AdventureGuide::CUIMonsterInfo, AdventureGuide::CMonsterData>::OnCreate(int, int)`
- `CUIListBoxEx<AdventureGuide::CUIQuestInfo, AdventureGuide::CQuestInfo>::OnCreate(int, int)`
- `CUIListBoxEx<AdventureGuide::CUITabInfo, Guide_Intro::Contents>::OnCreate(int, int)`

## ijl15 / D3DX (port implementations) (3)

- `ijlFree`
- `ijlInit`
- `ijlRead`

## Vulkan backend (phase 4) (2)

- `CRenderSystemVK::CRenderSystemVK()`
- `CRendererVK::Submit(LightmappedPrimitive*, int)`

## Crash handler (port) (2)

- `CleanupUnhandledExceptionHandler()`
- `InitUnhandledExceptionHandler(int (*)())`

## Port entry point / platform library (phase 3) (2)

- `main`
- `port::Log(port::LogLevel, char const*, ...)`

## other (1)

- `wsprintfA`

