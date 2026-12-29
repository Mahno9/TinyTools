# TinyTools improvement plan

Date: 2026-12-29. Based on a review of commit `a0aff1e`.
Follows `docs/IMPROVEMENT_PLAN.md` (2026-07-07), which is marked as implemented.

## Decision

Keep the C++/Qt Widgets app and Qt WebEngine. Do not rewrite the app in another framework.

Decided 2026-12-29: the app supports Windows and Linux, and WebView2 runs only on Windows, so Step 3
is dropped. Security fixes for the bundled Chromium therefore depend on updating Qt regularly
(`build.bat`, `.github/workflows/build.yml` and `Dockerfile` pin the version). Step 4 can start.

## Step 1: Bugs and core behaviour

- [x] **1.1 "Open last used" is forgotten on restart.**
  `ResourceManager::setLastUsedResourceId` (`src/models/ResourceManager.cpp:200`) only changes memory.
  `saveToConfig()` runs only after a zoom change or a settings save.
  - Fix: persist the ID when the tab changes, or at the latest on hide and quit.
  - Done when: switch tab, quit, start again, and the same tab opens. Add a unit test for the round trip.

- [x] **1.2 F-keys, arrows, Insert, Home etc. do not work as hotkeys.**
  `src/core/HotkeyManager.cpp:74` casts a `Qt::Key` directly to a Windows virtual-key code. The values
  match only for A-Z, 0-9 and a few others. Tested with F8, Left and backquote: `RegisterHotKey`
  reports success but the real key is not bound, so the user sees no error.
  - Fix: add a `Qt::Key` to VK mapping and reject unmapped keys with a visible error.
  - Done when: a unit test covers the mapping (letters, digits, F1-F12, arrows, navigation keys,
    an unknown key), and a real F-key hotkey toggles the window.

- [x] **1.3 Clipboard text is lost while the page is loading.**
  `WebViewContainer::runOpenScript` (`src/ui/WebViewContainer.cpp:119`) logs a warning and returns.
  This is likely on the first hotkey press or when a new tab is created. Found by reading the code;
  the current log contains no occurrences.
  - Fix: keep the latest pending text and mode, and run them after a successful load, following the
    init script. Drop them if the load fails or the resource changes.
  - Done when: pressing the hotkey during a cold load inserts the text once.

- [x] **1.4 Nothing prevents a second copy from running.**
  Two processes would share one browser profile and one `settings.json`.
  - Fix: take a `QLockFile` in the data directory in `src/main.cpp`; the second copy exits.
    Optional: signal the first copy to show its window.
  - Done when: a second launch leaves one app running, and a launch after a crash still works.
  - Done with a named Windows event instead of `QLockFile`: it is both the lock and the "show window"
    signal, and Windows frees it after a crash.

- [x] **1.5 Apply followed by Cancel gives an inconsistent state.**
  `MainWindow::onSettingsRequested` (`src/ui/MainWindow.cpp:463`) restores the opacity captured before
  Apply, although the new value was saved. "Always on top" is not applied either.
  - Fix: call `applySettings()` after the dialog closes in both cases. It reads the saved config, so
    it also reverts an unsaved opacity preview.
  - Done when: Apply then Cancel keeps the applied values, and Cancel alone reverts the preview.

- [x] **1.6 Window size is capped at 1920x1080 when saved.**
  `src/models/AppConfig.cpp:250` and `:260`.
  - Fix: keep the minimum, remove the fixed maximum, and fit the window to the available screen area
    on restore. The current check (`src/ui/MainWindow.cpp:362`) looks only at the top-left corner.
  - Done when: a larger window keeps its size, and a window saved on a disconnected monitor is visible.

- [x] **1.7 Hotkey hides a visible window even when it is not focused.**
  `Application::onHotkeyPressed` (`src/app/Application.cpp:119`). Copying new text and pressing the
  hotkey hides the window instead of inserting the text.
  - Fix: hide only if the window is active. Otherwise bring it forward and run the open script.
  - Done when: copying text in another app and pressing the hotkey once inserts it into the visible window.

- [x] **1.8 Remove the unused clipboard listener.**
  `ClipboardManager` (`src/core/ClipboardManager.cpp:14`) reads and keeps every copied text, possibly
  including passwords. Only a test uses its `clipboardChanged` signal.
  - Fix: delete the listener, the signal, `m_lastText` and the related test. Read the clipboard only
    when the hotkey is pressed.

## Step 2: Browser behaviour, theme and memory

- [x] **2.1 Links and pop-ups.** `target=_blank` links and pop-up logins have no handler. Handle
  `newWindowRequested` and open external http/https links in the default browser. Pop-up logins need
  a window that shares the app profile, because a login in the default browser does not carry over.
- [x] **2.2 Downloads.** Handle download requests with a save dialog, or pass the URL to the default
  browser where no login is needed.
- [x] **2.3 Context menu.** It is disabled (`src/ui/WebViewContainer.cpp:242`). Restore at least Cut,
  Copy, Paste, Back and Reload.
- [x] **2.4 Dark theme.** The script (`src/ui/WebViewContainer.cpp:247`) overrides `matchMedia` but not
  CSS media queries. Tested on Qt 6.10.3: `QStyleHints::setColorScheme()` sets both for newly created
  pages, but did not update a page that was already open.
  - Fix: set the color scheme before creating views, recreate or reload open views on change (first
    check whether a reload is enough), and remove the script.
  - Then remove hand-written light/dark stylesheets where native styling is good enough.
  - Add a "Follow system" option.
- [x] **2.5 Suspend hidden tabs.** Use `QWebEnginePage::setLifecycleState`: freeze hidden tabs, and
  consider discarding them after a long idle time. Discarding reloads the page and loses unsaved input.
  - Baseline with 3 resources configured, shortly after start: about 720 MB private memory over 4
    processes. Record before and after figures.
  - Done: tabs freeze after 5 minutes hidden. Measured with the 3 configured sites, all hidden: active
    777 MB, frozen 776 MB, hidden CPU about 0% either way. Discarding instead: 710 to 626 MB. Not
    enabled, because it reloads the page and loses unsaved input.

## Step 3: WebView2 prototype (dropped, kept for reference)

Build a small Qt Widgets window hosting WebView2, separate from the main app.

### Why

- **Security:** the Evergreen WebView2 Runtime updates itself. The bundled Chromium is patched only by
  rebuilding with a newer Qt, and the app holds logged-in sessions.
- **Size:** the build is 321 MB, of which `Qt6WebEngineCore.dll` is 193 MB.
- **Memory is not a reason yet:** WebView2 is also Chromium and has not been measured here.

### What to check

- Window opacity from 20% to 100%, and the frameless window with resizing.
- Logins on the sites actually used, including Google sign-in. Google restricts embedded browsers.
- Open and init scripts, and passing the clipboard text to them.
- Alt+1..9, F5 and Ctrl+wheel zoom. The current Qt event filters will not see WebView2 input.
- Light and dark theme, including changing it on an open page.
- Focus after a global hotkey, and correct scaling on different monitors.
- Memory with the same tabs, both visible and hidden (`TrySuspend`).
- Behaviour when the WebView2 Runtime is missing.

### Decision rule

Switch if transparency, the logins that work today, scripts and shortcuts all work, and memory is not
noticeably worse. Otherwise stay on Qt WebEngine and update Qt regularly.

Switching mostly replaces `WebViewContainer` (about 340 lines) plus keyboard and zoom handling.
Users will have to log in to their sites again.

### Alternatives considered

| Option | Why not |
|---|---|
| C#/WPF + WebView2 | Good for a new project, but means rewriting working code here |
| Tauri | Several web views in one window still needs its `unstable` feature |
| Electron | Still bundles Chromium, so the size and update problems remain |

Platform note: Qt 6.12 is the last Qt version that supports Windows 10.

## Step 4: Interface

- [ ] **4.1 Settings.** Replace the collapsible panels and 60px script boxes with a resource list and an
  editor pane. Add tab reordering and a "Test script" button.
- [ ] **4.2 First run.** Offer templates (Yandex Translate, DeepL, ChatGPT) with tested scripts instead
  of an empty window.
- [ ] **4.3 Tabs and header.** Add site icons, a loading indicator and a pin button.
- [ ] **4.4 Tray.** Make "Always on Top" a checkable item that shows its state and is saved.

## Cleanup (any time)

- [x] **Dockerfile:** (updated to 6.10.3, image build not tested) installs Qt 6.3.0, but `build.bat` expects 6.10.3, so the Docker build cannot find
  Qt. Update it, or delete the Docker files if nobody uses them.
- [x] **AGENTS.md:** still lists Qt 6.3.0, Visual Studio 2019 and the deleted `test_webview`.
- [ ] **README.md:** (text fixed, screenshots still to add) claims 30-50 MB RAM (line 13) and lists a Network manager that no longer exists
  (line 110). Screenshots are missing.
- [x] **Tray signals:** Show, Hide and Exit each act twice, once directly and once through a signal
  (`src/tray/TrayIcon.cpp`). Keep one path.
- [x] **Unused code:** `getResourceByIndex`, `HotkeyManager::setEnabled`,
  `isAutoStartEnabledInRegistry` and `trimText` have no callers in the app. Remove them together with
  any tests that cover only them.

## Verification

For every step: build with `build.bat`, run `ctest --output-on-failure` in `build`, then check the
behaviour in the running app. Close TinyTools before building, because a running copy locks the exe.
Baseline: 7 of 7 test suites pass on the existing build.

## Sources

- [Qt WebView](https://doc.qt.io/qt-6/qtwebview-index.html)
- [Qt supported platforms](https://doc.qt.io/qt-6/supported-platforms.html)
- [Tauri webview API](https://tauri.app/reference/javascript/api/namespacewebview/)
- [WebView2 distribution](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution)
- [WebView2 TrySuspendAsync](https://learn.microsoft.com/en-us/dotnet/api/microsoft.web.webview2.core.corewebview2.trysuspendasync?view=webview2-dotnet-1.0.2210.55)
- [Google's embedded webview policy](https://developers.googleblog.com/en/upcoming-security-changes-to-googles-oauth-20-authorization-endpoint-in-embedded-webviews/)
