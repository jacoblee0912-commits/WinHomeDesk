# WinHomeDesk 0.4.13-preview — Copy and paste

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

## 0.4.7 text clipboard stability with multiple connections

- Keep received text snapshots readable across new offers, and retain advertised data for in-flight peer requests.
- Suppress identical text-only publication to reduce synchronization echoes.
- Retry transient clipboard publication failures using cached data; cancel older retries when a newer local copy is detected.
- Drain untagged late format replies before retrying the latest offer. If the peer never replies, reconnecting may still be necessary.
- Update each server with the entire ZIP and reconnect all existing sessions. Replacing only the GUI EXE does not update the engine.
- Validation covers simulated peers, duplicate offers, contention, newer local copies, late replies, file/COM regressions and real cliprdr DLL packet handling. Multi-PC RDCMan validation remains necessary. Service-mode clipboard limitations are unchanged.


**User validation, 2026-11-03:** after updating to 0.3.7, the user confirmed working text and file paste with RDCMan 2.93. This does not establish compatibility across all clients and environments.

This experimental Windows build adds the RDP clipboard channel to the existing H.264/multi-monitor server.

## 0.3.7 file response waits and selection locking

The user's 0.3.6 log from RDCMan 2.93 shows a valid descriptor and size (5,726 bytes), followed by a 15-second timeout on the first content request. The 0.3.6 missing-size fix did not address that case. These changes improve receiving interoperability; the user subsequently confirmed success (see the validation note above).

- When negotiated, lock the remote file selection before requesting descriptors, attach the same clipDataId to size/range requests, and unlock when the data object and all streams are released. Peers without locking retain the untagged path.
- Use CoWaitForMultipleHandles to service COM calls while the Windows STA waits for a file response, retaining the timeout and disconnect cancellation.
- Log late or mismatched file response identifiers without filenames or payloads.
- Tests cover real cross-apartment COM calls, lock lifetime, legacy negotiation, actual DLL wire serialization/parsing and previous text/file regressions. They do not replace a two-PC Explorer paste test.

Disconnect, update the entire server package, reconnect and copy the file again on the client. If it still fails, save the server log immediately after the attempt.

## 0.3.6 incoming file compatibility

The user confirmed text reception in 0.3.5, but Explorer still reports a file read error. Code review found that descriptors without a file-size field were rejected. Retesting is needed to establish whether this caused the reported error.

- Query the 64-bit size using RDP FILECONTENTS_SIZE when FD_FILESIZE is absent, then stream file contents.
- Honor the attribute-valid flag and support empty directory streams.
- Distinguish size failures, peer rejection, timeouts and missing content in logs without filenames or content.
- Automated checks cover absent/known sizes, empty files/directories, byte-for-byte multi-chunk reads, offsets above 4 GiB, malformed responses and real DLL wire serialization/parsing.

Actual two-PC file pasting is not yet verified. If it still fails, copy a small ordinary `.txt` file again and use **Save log** immediately after the failed paste. The `file-request`, `file-response-rejected` and `file-read-failed` records distinguish the failing stage.

## 0.3.5 inbound fixes

A 0.3.4 receive timeout could disable later text pastes for the entire connection. The original timeout's cause cannot be determined from the old log alone.

- Do not send the existing server clipboard at initialization, overwriting the client's first offer.
- Fetch and validate Unicode text and file descriptors before publishing the OLE object; paste callbacks return these cached formats immediately. File contents still stream on demand.
- Suppress outgoing notifications during inbound publication and preserve newer local copies made while data was being received.
- File-chunk timeouts no longer disable text. Untagged format replies are quarantined until a late reply is drained. Reconnect if a peer never replies.
- Accept Explorer's FileContents availability query with `lindex=-1`; validate actual read indexes separately.
- Log request formats, send results, byte counts and publication results without text, file contents or filenames.

After updating, reconnect and **copy again on the client PC**. Tests cover actual DLL wire serialization/fragmented responses and the regression scenarios above. Actual two-PC retesting is still required.

## Update and use

1. Quit the previous WinHomeDesk from its tray menu (**Exit**, including the server).
2. Extract the **entire** new Windows x64 ZIP. Do not replace only the EXE. If automatic startup is configured, replace the existing installation or save startup settings again from the new location.
3. Open the new `WinHomeDesk.exe`. **Allow text/file copy and paste** in Settings is enabled by default. Restart the server after changing it.
4. Start the server and generate new RDP/RDG connection files.
5. Reconnect from your client PC. Use `Ctrl+C` in a text editor or File Explorer, then `Ctrl+V` on the other PC. Both directions use the same steps.

Older connection files may disable the clipboard. Set `redirectclipboard:i:1` in an RDP file, or enable **Properties → Local Resources → Clipboard** in RDCMan and reconnect. Check the parent group if settings are inherited. Newly exported RDG files enable the clipboard at each server node. Full drive redirection is not required.

**Separate monitor connections:** keep the first monitor (base port) connected. It owns clipboard synchronization for the shared Windows desktop. Disconnecting it disables clipboard exchange even if other monitor windows remain connected.

## Scope

- Plain Unicode text, including Korean, English, newlines and emoji.
- Ordinary files, multiple files, folders and empty files copied from File Explorer.
- File contents stream on demand during paste, without loading the whole file into RAM or prefetching it to a temporary receiving directory.
- **Copy only.** Pasting does not automatically delete the source, even if the original operation was Cut.
- HTML/RTF formatting, virtual source files such as Outlook attachments, junctions, symlinks and online-only cloud files are outside this version's supported scope. Download cloud files locally first.
- Limits: approximately 16MiB text, 4,096 file entries, directory depth 32 and relative filenames up to 259 characters. Conflicting top-level names or inaccessible files reject the entire file offer.
- Changing the clipboard or disconnecting during transfer can abort paste. Keep source files until completion. Each peer response has a 15-second timeout. A failed file chunk does not disable other requests. A late untagged format reply is drained before another format request is allowed; reconnect if it never arrives.
- Copied source files are held with read-only handles, which can temporarily prevent modification/deletion. Copy something else or disconnect to release them.

## Verification

Automated coverage: Unicode request/response, IDataObject/IStream consumption, Unicode filenames, nested folders, empty files, multi-chunk reads over 1MiB, EOF, synthetic 64-bit offsets, file-list locking, invalid path and stale-generation rejection, cancellation of an in-flight paste on disconnect, and hidden clipboard listener startup/shutdown. Existing settings, localization, separate-monitor lifecycle and cursor regression tests were also run. The actual RDCMan 3.22 settings parser accepted Clipboard enabled in generated RDG files.

Creating a separate Windows window station was denied in the development environment, so OS clipboard mutation tests were skipped. The user's current clipboard was neither read nor overwritten. **End-to-end clipboard transfer between two actual PCs using RDCMan 2.93/3.22 or mstsc is not yet verified.** Actual files larger than 4GiB are also unverified.

If paste fails, reconnect and try one line of text and a small file, then save the server log. Diagnostic entries include `CLIPBOARD ready`, `local`, `remote`, `client-disabled` and `request-timeout`. New clipboard diagnostics do not record text, file contents or filenames.

Existing monitor instructions: [MULTIMONITOR.en.md](MULTIMONITOR.en.md) in the package, or [WINDOWS_MULTIMONITOR.en.md](WINDOWS_MULTIMONITOR.en.md) in source.

Protocol references: [Microsoft RDP Clipboard Lock](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-rdpeclip/150bac72-bc7f-42e5-9e8e-cb5a0ddc7dbc), [Windows Shell Clipboard Formats](https://learn.microsoft.com/en-us/windows/win32/shell/clipboard).
