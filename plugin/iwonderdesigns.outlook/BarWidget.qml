import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui as Ui
import "Snapshot.js" as Snapshot

Ui.BarWidget {
  id: root
  moduleName: "iwonderdesigns.outlook"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight
  property bool popupOpen: false
  readonly property bool opened: popupOpen
  property var snapshot: null
  property string phase: "loading"

  function open() { popupOpen = true }
  function close() { popupOpen = false }
  function attach() {
    phase = "loading"
    channel.connected = true
    deadline.restart()
  }
  onPopupOpenChanged: {
    if (popupOpen) attach()
    else {
      deadline.stop()
      channel.connected = false
      snapshot = null
    }
  }

  function invoke(action) {
    if (action === "retry") {
      channel.connected = false
      attach()
      return
    }
    if (channel.connected) {
      channel.write(action + "\n")
      channel.flush()
    } else if (action === "open") {
      Quickshell.execDetached(["outlook-omarchy"])
    }
    if (action !== "refresh") close()
  }

  Timer {
    id: deadline
    interval: 1200
    onTriggered: if (root.phase === "loading") root.phase = channel.connected ? "unavailable" : "launch"
  }

  Socket {
    id: channel
    path: Quickshell.env("XDG_RUNTIME_DIR") + "/outlook-omarchy.sock"
    onConnectionStateChanged: {
      if (!connected && root.popupOpen) {
        root.snapshot = null
        root.phase = "launch"
      }
    }
    parser: SplitParser {
      onRead: function(line) {
        if (!root.popupOpen) return
        deadline.stop()
        root.snapshot = Snapshot.parse(line)
        root.phase = root.snapshot ? "ready" : "unavailable"
      }
    }
  }

  Ui.WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: "󰇮"
    tooltipText: "Outlook"
    centerFigures: false
    foreground: root.popupOpen ? Commons.Color.accent : (bar ? bar.barForeground : Commons.Color.foreground)
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.LeftButton) root.popupOpen = !root.popupOpen
      else if (mouseButton === Qt.RightButton) root.invoke("open")
    }
  }

  Ui.PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(390))
    contentHeight: popup.fittedContentHeight(card.implicitHeight, Style.space(590))
    OutlookCard {
      id: card
      anchors.fill: parent
      snapshot: root.snapshot
      phase: root.phase
      onRequested: action => root.invoke(action)
    }
  }
}
