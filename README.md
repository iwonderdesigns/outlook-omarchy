# Outlook Omarchy

An unofficial Microsoft 365 web client for Linux using Qt 6 Widgets and Qt WebEngine.
It uses a separate persistent browser profile and the desktop session bus.
Outlook provides the mail and calendar UI. This prototype targets work and school accounts.

![Omarchy popup with sample meetings and mail](docs/outlook-popup.png)

## Install on Omarchy

Quit any running copy of Outlook Omarchy. On x86_64, open **Releases**
on this project's GitHub page and copy the install block from the latest
release into a terminal. It downloads the bundled app and widget, checks
the SHA-256 checksum, and runs the installer as your desktop user.
The same steps work for updates.

For a manual install, download `outlook-omarchy-x86_64.run` and `SHA256SUMS`
from the same release. In the download directory, run

```sh
sha256sum --check SHA256SUMS && bash outlook-omarchy-x86_64.run
```

To build from source instead, run `./install.sh` from the repository root.

Both installers use `omarchy pkg add` for missing Qt WebEngine and SVG
packages. The source installer also checks for CMake, GCC and Make.
Omarchy may ask for a password to install missing packages.

The installer puts the client, launcher and icon under `~/.local`, installs
the widget in `~/.config/omarchy/plugins/iwonderdesigns.outlook`, reloads
plugins and adds the envelope to the tray drawer. Launch **Outlook Omarchy**
and sign in. Rerun the installer to update the files. It preserves your
browser profile, existing widget position and default mail handler.

Use `--no-activate` to install files outside a running shell session. To
activate the widget later, run these commands from your Omarchy desktop.

```sh
omarchy-shell shell reloadPlugins
omarchy bar put iwonderdesigns.outlook --section tray
```

## System package

The Omarchy package is being proposed for inclusion. Until it appears in
your channel, use the GitHub release above. Avoid mixing the standalone
and system installs because `~/.local/bin/outlook-omarchy` can take
precedence over `/usr/bin/outlook-omarchy`.

The system build uses `-DOMARCHY_PACKAGE=ON`. Launch the client from your
Omarchy session to set up the tray widget for your account. The client
refreshes an unchanged widget on the first launch after a widget update.
It leaves local customizations, removed widgets and bar placement alone.
A failed shell connection is retried on the next client start.

Removing the system package leaves your profile and per-user files in
place. To remove the widget, run `omarchy plugin remove iwonderdesigns.outlook`.
To restore it after removal, delete the file
`${XDG_STATE_HOME:-$HOME/.local/state}/outlook-omarchy/widget` and
restart the packaged client.

## Build and test

`bin/setup-omarchy` remains an alias for `./install.sh`. With the build
dependencies installed, run `bin/package-omarchy` to create
`build/outlook-omarchy-$(uname -m).run` for compatible Omarchy systems.
Run `bin/test` for the app tests and `tests/installer.sh` for installation
and upgrade checks in a temporary home directory.

## Publish a release

Set the project version in `CMakeLists.txt` to the desired major.minor.patch
version. The plugin manifest tracks its own version independently.
Commit all project files, including both workflows and the executable scripts,
and push the branch to the GitHub remote named `origin`. Then run

```sh
bin/release --dry-run
bin/release
```

The dry run checks the working tree, the remote branch tip and tag availability.
The second command creates and pushes an annotated tag such as `v0.1.0`.
If the push fails after tagging, check the local tag and retry the push with
`git push origin refs/tags/v0.1.0` using the appropriate version.

The Release workflow checks that the tag matches the project version and
runs the same Arch build and tests as pull requests. Plain Arch CI checks
the widget manifest and required files. Omarchy runs its full validator at
installation. Only the publishing job requests write access. It publishes
the tested installer, checksum, install instructions and generated change
notes. For public repositories, the latest installer always lives at
`https://github.com/OWNER/REPO/releases/latest/download/outlook-omarchy-x86_64.run`.
For private repositories, download the assets while signed in and use
the manual install steps.

Run `tests/release.sh` to exercise the tagging process against a temporary
local Git remote. It leaves the project's tags unchanged.

## Commands

```sh
outlook-omarchy inbox
outlook-omarchy calendar
outlook-omarchy compose --to someone@example.com --subject 'Project update' --body 'Hello'
outlook-omarchy 'mailto:someone@example.com?subject=Hello%20there'
```

Running without arguments brings the main window forward. Inbox and calendar navigate that window.
Compose opens a separate window and never sends automatically. Supported fields are
to, cc, bcc, subject and body. Other mailto headers are ignored. Outlook determines which
fields it honors. Command arguments and compose URLs can appear in shell and browser history.

The desktop entry advertises mailto support. To opt in after testing, run
`xdg-mime default outlook-omarchy.desktop x-scheme-handler/mailto`.
Record the previous handler first with `xdg-mime query default x-scheme-handler/mailto`.

## Omarchy tray

Left-click the envelope to open the themed popup. Click Outlook to focus
the window, or right-click the envelope to open it directly. The **Next hour**
and **Recent mail** headings open the calendar and inbox. Select a row to
switch to the conversation or event if Outlook has it on the page. Otherwise
linked items open in a separate window. For notification-only rows, the app
looks for a unique sender and subject or event title and start time. If there
is no unique match, it forwards the original notification click while the
alert is active. Expired alerts without a match only bring Outlook forward.
**Hide window** keeps the session and notifications running. **Quit Outlook**
exits the app and leaves the bar widget available to launch it again.

To keep the envelope outside the drawer, use
`omarchy bar move iwonderdesigns.outlook --section right`.
To toggle the popup from a key binding, use
`omarchy-shell shell toggle iwonderdesigns.outlook`.

While the card is open, the widget receives labels, times, and opaque action
IDs through a user-only socket at `$XDG_RUNTIME_DIR/outlook-omarchy.sock`.
The plugin keeps no on-disk mail cache. It uses the active Omarchy popup
palette, font, spacing, rounding and motion settings.

The tray uses the existing Outlook sign-in. It reads up to five conversations
from the top of the main Inbox and opens one muted, offscreen Outlook calendar
day view in the same Qt profile. No additional app registration is required.
The calendar shows timed events starting in the next hour, including the next
day when the hour crosses midnight. Outlook may replace the requested day with
your saved calendar view. With a saved work week, weekend events are missed.
The extra page uses memory while Outlook
is running. These reads do not access cookies or copy access tokens.

The tray checks the pages every two minutes and after incoming notifications.
Use the refresh icon to read them again. “Alerts only” means that section
has no rendered rows and shows only notifications from this session.
“Outlook's layout changed” means rows are on the page but the reader cannot
understand them. The terminal also logs this, without message contents.

The reader depends on Outlook’s English labels, local calendar time zone and
rendered layout. Keep the main window on the top of the Inbox to refresh
recent mail. The selected tab and sort order affect which mail appears.
Hidden rows, all-day events and unrecognized layouts can be missed. Treat
an empty list as inconclusive. Notifications received during the session
supplement these lists. Node.js is only needed for the snapshot fixture tests.

### Optional full inbox and calendar view

For an optional API-backed alternative, set `OUTLOOK_GRAPH_CLIENT_ID` at launch
to reveal **Connect Graph**. Use that command to load the latest five inbox messages and
timed events starting in the next hour from the default calendar. The menu
excludes canceled, declined and all-day events. Graph rows open their Outlook
web links when available. The app refreshes every three minutes, on new
notifications, or when you select Refresh.

1. Use a Microsoft Entra public client registration approved for your organization.
   It must allow device code sign-in and delegated Microsoft Graph permissions
   [Mail.ReadBasic](https://learn.microsoft.com/en-us/graph/api/user-list-messages)
   and [Calendars.ReadBasic](https://learn.microsoft.com/en-us/graph/api/user-list-calendarview).
   The app requests offline_access for in-memory token renewal. No secret is needed.
2. Supply the application (client) ID as OUTLOOK_GRAPH_CLIENT_ID. For a single-tenant app, also set OUTLOOK_GRAPH_TENANT
   to the directory GUID at launch. The default authority is organizations.
3. Follow the [Microsoft device sign-in](https://learn.microsoft.com/en-us/entra/identity-platform/v2-oauth2-device-code)
   prompt using the same account as the web client. The two sessions are independent.
   Verify the application and permissions before consenting.

Select **Disconnect** or quit to drop the tray tokens. Disconnect before
switching accounts in Outlook. If your organization blocks device sign-in or
you don't have an approved registration, the notification-based menu still works.

## Desktop smoke test

1. Sign in, including MFA. Quit and reopen to check session persistence.
2. With the inbox open, try the commands above. Check the recipients and message text.
3. With the inbox open, press Ctrl+Alt+N and allow notifications if prompted.
   This can also restore permission after a previous denial. Look for a test banner
   in Omarchy. Check notification history if Do Not Disturb or fullscreen is active.
4. In Outlook settings, select Browser for both new email and calendar event reminders.
   Minimize it, receive a message and click the banner. Check that Outlook opens the right mail.
5. With a calendar reminder due, minimize the window. Confirm the reminder
   appears and click it to check that Outlook opens the matching event.
6. Open a normal external link and confirm it launches in your browser.

Keep the inbox running for notifications. Closing the last window quits the app.
There is no offline sync, attachment CLI or download manager yet.
The app denies web permission requests other than Outlook notifications.
Organization sign-in policies may prevent embedded browsers from accessing Outlook.

## Security key sign-in

Qt WebEngine sends WebAuthn prompts to a native dialog in both main and popup windows.
For an existing hardware key, insert it and follow the prompts. The PIN field is for
the key only. Key setup and PIN changes are outside this client's scope.

The embedded profile does not inherit Chrome extensions. If you normally use an
extension-managed passkey, cancel the prompt and select another sign-in method
if your organization offers one. Closing all client windows before testing a new
build ensures the old process does not receive the request over D-Bus.

## Desktop notifications

Web Push is enabled by default. Qt WebEngine uses Google Firebase Cloud Messaging
for delivery. Close all windows and start with `outlook-omarchy --no-web-push`
to disable Web Push for that run. This does not revoke existing server-side
subscriptions or block local browser notifications. The original `--web-push`
flag is still accepted. Commands sent to a running instance use its current setting.

Outlook supplies the title and body of each mail or calendar notification.
These details can appear in Omarchy’s notification history. Clicking a banner
raises Outlook and forwards the click to the original browser notification.
Outlook decides which message or event opens.

Press Ctrl+Alt+N in Outlook to test desktop delivery and check Web Push.
“Push subscribed” means a service worker on the current origin has a local
subscription. It cannot confirm Microsoft registered the endpoint or will
deliver new mail. For “Push no subscription”, try switching the notification
style from Browser to Alert and back, saving each change.

The terminal reports the notification source, desktop acceptance and click
forwarding. These diagnostics omit message contents and subscription keys.

## Calendar reminders

Choose Browser under Outlook’s Calendar → Event reminders settings.
The app recognizes Outlook reminders by their subject tag and time-prefixed
body. It shows the start time and any location supplied by Outlook. When a
matching browser notification exposes exact dates, the banner can also show
the date, end time and minutes remaining. It does not query the calendar API.

Click the banner to open the event or choose Snooze 5m, 10m or 15m to repeat
the desktop alert. Hover over the notification if the actions are hidden.
Snoozes are local, do not update Outlook or other devices, and are lost if the
app quits. Outlook withdrawing a notification also cancels its local repeat.

Press Ctrl+Alt+R in Outlook to try a sample reminder without creating an event.
It uses a sample location and a start time 15 minutes ahead. Clicking the
sample brings Outlook forward without opening an event.
