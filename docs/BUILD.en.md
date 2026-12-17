# Build and test

[한국어](BUILD.md) | **English**

Run commands from the repository root on Windows x64. Python 3 and the Windows .NET Framework 4.x C# compiler are required for the GUI.

```powershell
python work/build_gui030.py
python work/test029.py
python work/test030.py
```

The result is `work/WinHomeDesk.exe`. It embeds `Translations.xml` and the included custom IME hook. It still needs the native engine directory from a release or a native build. `test029.py` creates the lifecycle test helper used by `test030.py`; run them in the order shown. Tests do not register a real startup task or start a real RDP server.

For the native engine and GUI, use `work/Build.ps1` with LLVM-MinGW UCRT x64, CMake, Ninja and the dependencies listed in `work/BUILD-INFO.txt`. See the Korean build guide for the command. Do not distribute Windows system or RDCMan DLLs.

`Translations.xml` stores exact Korean source strings and their English equivalents. User content is not passed through the translation catalog. Translation coverage, live switching, persisted preferences, unchanged credentials/protocol options and Korean/English UI snapshots are checked by `test030.py`.

Historical scripts may require old build directories. The historical 0.3.0 localization release retained the previous native engine; 0.3.3 requires a native rebuild. Task Scheduler COM validation can be skipped when the environment denies access.


## 0.3.3 native engine and regressions

Rebuild both the GUI and native engine/DLLs for 0.3.3; do not mix 0.3.0 or Mac engine binaries.

```powershell
python work/test031.py --engine <complete-engine-directory/WinHomeDesk-engine.exe> --compiler <LLVM-MinGW-clang.exe>
python work/test032.py --compiler <LLVM-MinGW-clang.exe>
python work/test033.py --compiler <LLVM-MinGW-clang.exe>
```

Test032 uses temporary loopback ports 23730–23731 to test child-process lifecycle. It does not inject user input. Test033 sends display-change messages only to its hidden test window and does not reconfigure real displays. See the [Windows guide](WINDOWS_MULTIMONITOR.en.md) for validation limits.

Package with `python work/package033.py --base <0.3.0-Windows-x64.zip> --output <empty-directory>`. Python `pefile` is required. The base ZIP supplies licenses and runtimes; current builds replace the engine EXE and FreeRDP/WinPR DLLs.


## 0.3.4 clipboard regression

Build the native engine and GUI first. The clipboard bridge uses C++17 and statically linked LLVM C++ runtime code. Keep `CHANNEL_CLIPRDR_SERVER` enabled.

```powershell
python work/test034.py --compiler C:/toolchain/bin/x86_64-w64-mingw32-clang++.exe --runtime C:/staged-package/engine
python work/test032.py --compiler C:/toolchain/bin/x86_64-w64-mingw32-clang.exe
python work/package034.py --base C:/packages/WinHomeDesk-0.3.0-Windows-x64.zip --output C:/packages/release034
```

The OS clipboard test requires an isolated window station. If creation is denied, the test reports SKIP and still tests protocol callbacks, IDataObject/IStream, file snapshots, cancellation, the inactive listener lifecycle and GUI settings. It never falls back to changing the user's clipboard. See the CLIPBOARD guide for remaining two-PC validation.


## 0.3.5 inbound regression / 수신 회귀 시험

```powershell
python work/test035.py --compiler C:/toolchain/bin/x86_64-w64-mingw32-clang++.exe --runtime C:/staged-package/engine
python work/package035.py --base C:/packages/WinHomeDesk-0.3.0-Windows-x64.zip --output C:/packages/release035
```

`test035.py` tests cached format rendering, Explorer's format-only query, timeout isolation, late-reply draining and incoming publication guards. It also calls the real cliprdr DLL through an in-memory WTS transport to verify wire headers and fragmented responses. It does not touch the user's clipboard or initiate a network connection. 실제 두 PC 전송 재검증과는 별도입니다.

File size-query regression (no OS clipboard changes):

```powershell
python work/test036.py --compiler <clang++.exe> --runtime <packaged-engine-directory>
```

Clipboard file locking and COM wait regression (no OS clipboard changes):

```powershell
python work/test037.py --compiler <clang++.exe> --runtime <packaged-engine-directory>
```

## 0.4.7 clipboard engine rebuild

Rebuild the native engine with `work/Build.ps1`, then run `python work/test047.py --compiler <clang++.exe> --runtime <staged-engine-folder>`.
The regression suite does not change the user's clipboard. Use `python work/package043.py --base <verified-base.zip> --native-build work/build --output <empty-output-folder>` to include the rebuilt engine and all FreeRDP/WinPR DLLs. The reviewed manual gate still applies.

## 0.4.8 image clipboard regression

Rebuild the native engine and GUI. Run `python work/test048.py --compiler <clang++.exe> --runtime <packaged-engine-directory>`.
The suite validates DIB/DIBV5/PNG bytes, remote PNG IDs, malformed/oversized inputs, publication retries, duplicate suppression and text/file compatibility. OS clipboard tests require an isolated window station; if unavailable, they report SKIP and never write the interactive clipboard. Package with `work/package043.py --native-build work/build` and the reviewed manual gate.

## 0.4.9 browser image readiness

Run `python work/test049.py --compiler <clang++.exe> --runtime <packaged-engine-directory>` after rebuilding. Added tests verify bounded image materialization retries, newer clipboard ownership cancellation, persistent bytes, and exclusion of file-streaming objects. Real browser/editor verification is separate.

## 0.4.10 image normalization

The shadow clipboard bridge links the Windows system `windowscodecs` library. Run `python work/test050.py --compiler <clang++.exe> --runtime <packaged-engine-directory>`. Tests use actual WIC codecs with mocked clipboard ownership; they never write the user clipboard. Actual Naver Blog direct pasting remains a field check.

## 0.4.11 native image publication

Run `python work/test051.py --compiler <clang++.exe> --runtime <packaged-engine-directory>`. Actual WIC codecs are exercised; clipboard publication boundaries are mocked to avoid user clipboard changes. Tests include partial SetClipboardData failure, locked sequence recheck, mixed text/image, transient contention and newer-copy cancellation. Record server Chrome recopy success separately from direct server-paste verification.

## 0.4.12 rich local clipboard echo protection

Run `python work/test052.py --compiler <clang++.exe> --runtime <packaged-engine-directory>`. Added tests retain private application-format handles across three peer echoes with real WIC normalization, and verify that genuinely new text/images still publish. This is not an actual Excel UI test.

## 0.4.13 Excel clipboard

`python work/test053.py --compiler <clang++.exe> --runtime <engine>`

Runs deferred request, cell value and owner checks with prior clipboard regressions. The OS clipboard test is skipped if isolation is unavailable.

## 0.4.14-preview

Run these two checks in sequence using a built surface-probe and the packaged engine. Add --built to overlay the local native build in a temporary copy. The --gfx check briefly displays a small rectangle to test H.264 updates. Each test uses 127.0.0.1:13390 and does not install the service.

    python work/test054.py --engine outputs/release0414/WinHomeDesk-0.4.14-preview/engine
    python work/test054.py --engine outputs/release0414/WinHomeDesk-0.4.14-preview/engine --gfx
