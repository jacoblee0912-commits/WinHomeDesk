# WinHomeDesk 0.4.14-preview — Optional service

## Optional service connection replacement

The service has its own setting, off by default. Open the sign-in, lock and UAC service settings in the updated app. Verify the service address, port and app password, consent to screen control, select **Replace active session after authentication** and choose **Install · save**. Finish ongoing transfers first because this restarts the service.

A newly authenticated client on the same service port automatically disconnects the previous one without confirmation. File transfers may stop. Share credentials only with trusted users. Service installation and replacement on the lock and UAC screens still require device testing.

Windows x64 service preview for sign-in, lock and UAC desktops. **Keeping the same RDP connection across desktop transitions is a requirement. The implementation is built, but real SYSTEM desktop transition tests remain pending.** This is separate from the published portable 0.3.7 release.

## Install and connect

1. Extract the complete service ZIP to a local folder, retaining the `engine` folder.
2. Run `WinHomeDesk.exe`. Open **Settings → Sign-in, lock and UAC service settings…**, then approve administrator elevation.
3. Review the imported address and port. A standalone settings launch without a draft defaults to `0.0.0.0:3391`. Clients must use the server's actual IP, not 0.0.0.0.
4. Review the imported application password and change it if necessary; at least 16 characters are required.
5. Select the remote-control consent checkbox and **Install & save**. The Windows service starts automatically at boot and continues after closing setup.
6. In RDCMan, set server address to this PC's IP, Connection Settings port to the selected service port, and Logon Credentials user to `surface`, with the application password and an empty domain. Verify the new server certificate.
7. When the Windows sign-in screen appears, complete normal Windows authentication. The application password does not replace Windows credentials.

The portable server defaults to port 3390. Do not assign both servers the same port. Changing service settings requires entering the application password again.

## Persistent connection design

The LocalSystem service launches a worker in the active console session. The engine retains its RDP listener and clients while capture and input threads follow the Default/Winlogon desktop. Capture releases its DXGI/GDI resources and hidden display watcher before rebinding, then recreates them. It does not restart the engine merely because the desktop changes. Until a new frame is available, the last frame remains and new input is discarded rather than queued. The negotiated canvas stays fixed; the current primary display is scaled into it.

## Preview scope

- One primary monitor; 20/30/45 target FPS; maximum long edge 1280/1440/1920/2560 or original (0); H.264 AVC420 and fallback graphics paths.
- Audio, clipboard and separate monitor connections are disabled in service mode. Portable mode retains its existing features.
- Real lock/unlock, UAC, pre-sign-in and RDCMan 2.93/3.22 tests are **pending** for this mode.
- A console session ID change, process failure, reboot or network loss can require reconnection. Continuity across logoff or switching Windows users is not guaranteed.
- Remote Ctrl+Alt+Del / Secure Attention Sequence is not implemented. Sign-in policies requiring SAS are outside this preview.
- UAC, automatic logon and Windows authentication policies are not modified.

## Storage, network and removal

Executables are installed under `%ProgramFiles%\WinHomeDeskService`; DPAPI-protected app authentication settings, certificates and logs under `%ProgramData%\WinHomeDeskService`. These directories allow only Administrators and SYSTEM. Passwords/hashes are excluded from process command lines.

The automatic firewall rule allows only the engine executable, selected TCP port and LocalSubnet on domain/private profiles. Public networks and other VPN subnets are not automatically allowed.

Run `WinHomeDesk.exe`, open **Settings → Sign-in, lock and UAC service settings…**, and choose **Remove service** to stop/delete the service and firewall rule. Installed files and protected settings are retained. Read `service.log` and `engine.log` as administrator; do not add passwords to diagnostic reports.

## Validation

2026-11-04: C# and native builds, desktop authorization policies, non-SYSTEM environment spoof rejection, thread-local desktop handle isolation, credential settings, existing-path ACL validation, setup UI rendering and display-watch regression tests passed. No SCM installation, SYSTEM launch, actual lock/UAC or boot tests were performed.

After saving work, with physical access available: connect from another PC, lock the server, sign back in, open a UAC prompt and accept/cancel it. Each desktop transition must preserve the same connection and restore capture/input. Test a reboot and a fresh pre-sign-in connection last; reboot itself necessarily ends the previous connection. Compare `SERVICE_DESKTOP capture=transition` / `capture=ready` in `engine.log` with `engine started` in `service.log`. A restarted engine or client reconnect during an ordinary desktop transition fails the continuity requirement.

References: [CreateProcessAsUser](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessasuserw), [SetThreadDesktop](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setthreaddesktop), [DXGI DuplicateOutput](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgioutput1-duplicateoutput).

## 0.4.1 integration validation (2026-11-05)

Main control count, types, positions, sizes and anchors match 0.3.7. Tests cover the original port 3390, FPS choices, RDCMan launcher, login startup dispatch and Korean/English settings. Service configuration is an explicit additional action; the service host is now another mode of the same WinHomeDesk.exe. The existing preferences path is retained. Actual service installation and secure desktop transition tests remain pending.
