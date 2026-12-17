# WinHomeDesk 0.4.14-preview

## Connect from another PC while a session is active

By default the server refuses a second connection. To allow a new authenticated connection to take over, change the setting on the **host PC**.

1. Exit the old app from the system tray. Extract the entire updated ZIP and run WinHomeDesk.exe.
2. In Settings, select **Replace the current connection after authentication (restart server)**, save and restart the regular server.
3. From a different PC, connect in RDCMan using the same address and port. After successful app authentication, the previous client disconnects and the new client sees the same Windows desktop. An incorrect password leaves the original connection active.

Anyone with valid app credentials can take over without confirmation from the current user. Windows stays signed in. File transfers may stop. Other monitor ports and the optional service are independent. If two clients repeatedly replace each other, stop automatic reconnection on the previous client.

Check the startup log for SESSION replace=on and look for SESSION replacement complete after a switch. A third attempt can be refused during a switch. Wait and retry.

## Optional service connection replacement

The service has its own setting, off by default. Open the sign-in, lock and UAC service settings in the updated app. Verify the service address, port and app password, consent to screen control, select **Replace active session after authentication** and choose **Install · save**. Finish ongoing transfers first because this restarts the service.

A newly authenticated client on the same service port automatically disconnects the previous one without confirmation. File transfers may stop. Share credentials only with trusted users. Service installation and replacement on the lock and UAC screens still require device testing.

## 0.4.13 Excel paste on the monitoring PC

Same-PC Excel pastes could still turn into pictures while RDCMan was connected after 0.4.12. The exact cause on individual PCs remains unconfirmed.

- When a client advertises Unicode text and a spreadsheet format such as BIFF or XML Spreadsheet, the server requests values on the first data read, caches them and avoids requesting bitmap previews. A clipboard reader may trigger this before paste. Server-side copies with recognized spreadsheet markers also send values only.
- File-free client offers with both Unicode and DIB or DIBV5 use text even without private spreadsheet names. This can affect other mixed copies. For a picture, copy only the image using Snipping Tool. Image-only and file transfers keep their previous paths.
- The engine suppresses its own clipboard notifications and empty announcements. Tab-separated values preserve rows and columns. Transfer the workbook file to carry Excel formulas and formatting across PCs.
- Exit each regular server from its tray, extract the entire 0.4.13 ZIP into a new folder, start the new build and reconnect all affected sessions. Copy a fresh 2×2 range containing a formula on the monitoring PC. Check Ctrl+V and the formulas and values options under Ctrl+Alt+V in the same Excel session. Check rows and tabs in remote Notepad.
- If needed, disable Clipboard under RDCMan Properties → Local Resources for one connection and reconnect to compare. This pauses both directions for that connection. Restore the setting and reconnect afterwards. Check CLIPBOARD logs for Unicode on demand and Unicode text rendered on demand. Keep copied content and credentials private.
- 64 regression checks passed. Three simulated peers made zero immediate requests and one peer made one request for repeated reads. One isolated OS clipboard check was unavailable. Live RDCMan and Excel testing is pending. Service mode continues to disable clipboard sharing.

## 0.4.12 preserve the local Excel clipboard while connected

The user reported that same-PC Excel pasting became an image or failed while RDCMan was connected, and recovered after disconnecting. Safe-mode behavior alone does not establish an Excel add-in as the cause.

- Since 0.4.10, duplicate detection compared normalized images. Added PNG/DIB formats and changed bytes could make a returned original copy look new. Republishing could discard unsupported Excel-specific formats.
- Retain received original image bytes and compare both original and normalized representations. Suppress an identical text/image echo without replacing the local application's clipboard owner or rich cell/formula/format data.
- Genuinely different images or text still publish. Keep the 0.4.11 browser-compatible native image publication path. This does not add full remote transport of Excel's private formats.
- Apply the **entire 0.4.12 ZIP** to relevant Windows servers and reconnect all existing RDCMan sessions. Copy the cells again, test same-PC Ctrl+V and inspect cell/formula/value choices with Ctrl+Alt+V. Also retest Naver image pasting.
- As an isolation test, disable Clipboard redirection for the affected connection and reconnect; remote copy/paste is then unavailable for that connection. Removing Excel add-ins or changing global Windows clipboard settings is unnecessary for this test.
- 57 regression checks passed. Actual WIC codecs with mocked clipboard boundaries verify that three peers each echoing ten times preserve private application formats, while new images/text still publish. Actual Excel UI and user-environment resolution remain field checks. Isolated OS clipboard testing was SKIP.

## 0.4.11 native image clipboard publication

The server Chrome diagnostic received and decoded a PNG without HTML, and the user confirmed successful Naver Blog pasting after copying that image again in server Chrome. Earlier HTML differences were measured on the client PC and do not establish the server failure's cause. Successful normalization in 0.4.10 was insufficient, so this update changes the Windows publication path. This path difference is not a confirmed root cause.

- For incoming images without files, prepare PNG/DIB memory and use `OpenClipboard`, `EmptyClipboard` and `SetClipboardData` to publish concrete Windows-owned data. This replaces the `OleFlushClipboard` finalization path. PNG normalization remains enabled.
- File-containing objects never enter this path. Text-only and streamed files retain their existing behavior. Text accompanying an image is published together.
- Recheck the clipboard sequence under the OS lock. Retry partial publication failures with a bounded count and cancel if a newer user copy supersedes the pending image. Windows owns successfully transferred allocations.
- Exit the server from the tray, apply the **entire 0.4.11 ZIP**, reconnect and copy the image again. After `image clipboard native-published (Windows-owned PNG/DIB ready)`, paste directly into the server's Naver Blog editor.
- If it fails, run the diagnostic HTML in **server Chrome inside the RDCMan remote screen**. Save its diagnostic TXT separately from the WinHomeDesk server log.
- 52 regression checks passed: real WIC conversions, native publication boundary retries/partial failures/new-copy protection, and existing text/file/COM/wire tests. Clipboard APIs use mocked boundaries; isolated OS clipboard testing was SKIP. Server Chrome recopy success is user-confirmed; **direct 0.4.11 pasting still needs field verification**. Service mode is unchanged.

## 0.4.10 automatic image normalization

The user confirmed that the server Chrome diagnostic page displayed the received image and that copying it again from that page allowed pasting into Naver Blog. Materialization alone in 0.4.9 did not solve the issue. Incoming image pixels are now decoded with Windows Imaging Component (WIC) and re-encoded as PNG. This is not Chrome's implementation; direct pasting with the new server still needs field verification.

- Automatically applies to incoming images without files in normal server mode. No new option or helper-page recopy should be needed for this path.
- Fresh PNG and DIBV5 retain alpha; legacy DIB composites onto white. PNG is enumerated first. Source metadata is not copied; original color profiles and high bit depths are not preserved unchanged.
- A supported DIB is tried if PNG is absent or cannot decode. Failed normalization or excessive output retains original formats. Existing 64 MiB per-format and 128 MiB aggregate limits remain, with a decoded pixel memory limit.
- File-containing offers are never normalized or flushed. Existing text/file streaming and newer-copy protection remain.
- Quit from the tray, extract the **entire 0.4.10 ZIP**, reconnect RDCMan and copy the image again. Look for `image normalized PNG+DIB` and `image clipboard materialized`, then paste into the editor body. If it fails, compare the diagnostic page's recopy path and save the latest log.
- 47 regression checks passed, including actual WIC decode/encode, pixels/alpha/legacy background, corrupt-input fallback, failure preservation, retries and duplicate suppression. The isolated Windows clipboard test was SKIP due to environment restrictions. The helper-page workaround is user-confirmed; **direct 0.4.10 pasting is not yet field-verified**. Service mode is unchanged.

## 0.4.9 browser image paste compatibility

An RDCMan 2.93 → server Chrome / Naver Blog report showed successful image reception and clipboard publication in 0.4.8, but no pasted image. The log alone does not identify the editor's exact failure.

- Image offers without files are materialized with `OleFlushClipboard`, so applications can read Windows-owned clipboard data without later calls into the remote data object.
- Transient failures retry cached data with a bounded count. A newer clipboard owner cancels the old job. File-containing offers retain streaming and are never flushed.
- `image-render` logs format, medium and query result; `image clipboard materialized (Windows-owned data ready)` confirms successful materialization. Image contents are never logged.
- Exit the server from its tray menu, apply the entire 0.4.9 ZIP, reconnect RDCMan and copy the web image again. After the readiness log, paste into the editor body. If it still fails, compare pasting the same image into Paint on the server and inspect the relevant logs.
- Tests cover retries, newer-copy protection, exclusion of virtual files and image/text/file regressions. Isolated Windows clipboard creation was denied, so OS publication was SKIP. Actual Naver Blog success still needs user confirmation.

## 0.4.8 image copy and paste

The existing clipboard option now includes bidirectional images in normal server mode.

1. Exit the old server from its tray menu, then extract the entire 0.4.8 ZIP into a new folder. Do not replace only the GUI EXE.
2. Enable **Copy/paste text, images and files** and RDCMan **Local Resources → Clipboard**, then reconnect.
3. Copy a small screenshot from Snipping Tool or copy an image in an editor. Paste into Paint or an image-capable application on the other PC with Ctrl+V. Test both directions.

- Supported payloads: packed DIB, DIBV5 and PNG negotiated by name. The source app must offer a supported format. PNG and DIBV5 alpha bytes are preserved; display and transparency depend on the receiving app. No automatic PNG-to-bitmap conversion is added.
- Pasting image pixels into Explorer does not create an image file. Copy the existing file, or paste into an editor and save. In a browser, choose Copy image, not Copy image address.
- Limits: 64 MiB per image format and 128 MiB across image formats. PNG header dimensions and DIB row/pixel lengths and masks are checked. Compressed DIB and embedded/linked-profile DIB are unsupported. Crop large captures or transfer them as files.
- Received data stays cached across retries and new offers; identical images are not republished. A newer local copy cancels older publication attempts.
- Validation: byte preservation, PNG format-ID translation, alpha DIBV5, images above 16 MiB, malformed/oversized rejection, publication retries and echo suppression, plus existing text/file/COM and real cliprdr DLL packet tests. Actual OS clipboard publication was SKIP because an isolated window station was unavailable. Two-PC app interoperability and simultaneous RDCMan connections still require validation.
- For troubleshooting, try a small screenshot and record client version, source/destination apps, direction and CLIPBOARD logs. Image contents are not logged. Service mode still has no clipboard support.

## Bundled manual

Open **Manual.html** at the package root for the Korean web manual, including installation, external access, troubleshooting and AI implementation prompts. Keep the `Manual` folder intact. `Manual/AI_AGENT_GUIDE.md` is the guide for AI agents. Future updates must update relevant documentation and include the full offline manual in the package.


## 0.4.5 RDG settings preservation

Merge copies original file, group and server settings and checks server settings and inherited settings before saving. It does not replace resolution, color depth, full screen, Smart sizing, gateway or resource redirection with generated defaults.

Loading and saving an RDG also retains the source XML and group hierarchy, changing only fields edited in the table. Changing a username or domain clears that row's old password. Encrypted credentials may need to be entered again on another PC. RDCMan application defaults not stored in the source file still depend on the client PC.

Previously changed settings cannot be reconstructed. Merge again from originals containing the desired settings, using a new output name.


## Load multiple RDG files and save

1. In **RDCMan group manager → Load RDG**, use Ctrl/Shift to select multiple files.
2. Their devices are appended to the current table. Use **Load RDG** again to add more files. A file is loaded only once until this window is closed.
3. Remove unwanted rows or edit names, groups, addresses and ports. Remove the initial local-PC rows if you do not want to include them.
4. Choose **Save RDG** to save all remaining rows to one file. Use a new name to keep the originals.

The separate Merge RDG files button has been removed. When saving multiple sources, each original list becomes a top-level group. Display settings, inheritance and encrypted credential profiles are retained; duplicate profile names are disambiguated. Incompatible encryption settings or unreadable files cancel the whole import batch, leaving the current table intact.

The original WinHomeDesk UI and features are retained. Service mode is now an optional additional feature in the same executable.

## Regular use

Extract the entire ZIP to a new folder and run **WinHomeDesk.exe**. Address/password, Start server, RDCMan, quality/FPS, audio, monitors and clipboard remain in their original UI. Start server launches the regular server (default port 3390). The existing preferences location is unchanged.

Keep the `engine` folder with the executable. Exit the previous tray application before starting the new version. If login startup points to an old folder, save the startup settings again in the new version to register its new path.

## Optional service

Open **Settings → Sign-in, lock and UAC service settings…**. You no longer need a separate service application. This explicit action requests elevation. Merely opening regular settings or saving them does not install a service.

If a separate-monitor session already uses port 3391, select another free service port. The additional service uses a separate connection: default port **3391**, user **surface**, and an application password of at least 16 characters set during installation. It currently supports the primary monitor, with audio and clipboard disabled. Those features remain available in the regular server. Stopping/exiting the regular server does not stop this service; remove it through the additional settings window.

If the previous 0.4.0 service preview was installed, this updates the same service and interrupts its active connection during installation. Enter its intended address, port and app password in the service settings. Regular-mode preferences remain separate.

**Persistent desktop switching is implemented, but real sign-in, lock and UAC continuity remains unverified.** See [SERVICE.en.md](SERVICE.en.md) for scope and test steps.

## 0.4.2 automatic prefill

Additional service settings import the current main-window address, exact port, password, FPS and quality, including unsaved edits. Values are also transferred to the elevated settings process without passwords in command lines or temporary files. Balanced maps to 1920, speed to 1440, and original to 0. The 16-character service password minimum and explicit sharing consent remain. Stop the regular server or choose another service port if it already occupies the imported endpoint. Real elevation and service installation remain unverified; normal cross-process transfer, receiver PID validation, port conflicts and UI prefill tests passed.

## 0.4.3 service launch fix

Service logs showed console workers repeatedly starting about every 0.5 seconds. STARTUPINFO desktop strings passed to CreateProcessAsUserW now marshal as Unicode. Background workers disable startup cursor feedback. Failure retries use 2/4/8/16/30-second backoff and log exit codes. The normal UI, prefill and authentication settings are unchanged.

The **Remove service** button in Settings confirms, stops and unregisters the service, and removes its firewall rule. Regular mode, saved settings and installed files are retained.

The parent service now passes its resolved install/data directories to SYSTEM session workers, avoiding shell-folder resolution differences without a loaded user profile. On 2026-11-05 the fix was applied to the installed service: service, worker and engine PIDs remained stable for four five-second snapshots. Lock/UAC connection continuity still needs separate verification.

## 0.4.7 text clipboard stability with multiple connections

- Keep received text snapshots readable across new offers, and retain advertised data for in-flight peer requests.
- Suppress identical text-only publication to reduce synchronization echoes.
- Retry transient clipboard publication failures using cached data; cancel older retries when a newer local copy is detected.
- Drain untagged late format replies before retrying the latest offer. If the peer never replies, reconnecting may still be necessary.
- Update each server with the entire ZIP and reconnect all existing sessions. Replacing only the GUI EXE does not update the engine.
- Validation covers simulated peers, duplicate offers, contention, newer local copies, late replies, file/COM regressions and real cliprdr DLL packet handling. Multi-PC RDCMan validation remains necessary. Service-mode clipboard limitations are unchanged.
