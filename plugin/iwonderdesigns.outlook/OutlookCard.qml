import QtQuick
import QtQuick.Layouts
import qs.Commons
import qs.Commons as Commons
import qs.Ui as Ui

Item {
  id: root
  required property var snapshot
  required property string phase
  signal requested(string action)
  implicitHeight: column.implicitHeight
  readonly property color ink: Commons.Color.popups.text
  readonly property color accent: Commons.Color.accent
  readonly property int pad: Style.space(8)
  readonly property bool ready: snapshot !== null
  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }
  onReadyChanged: scroll.contentY = 0

  component Label: Text {
    textFormat: Text.PlainText
    font.family: Style.font.family
    font.pixelSize: Style.font.body
    color: root.ink
    elide: Text.ElideRight
    maximumLineCount: 1
    verticalAlignment: Text.AlignVCenter
  }
  component Action: Ui.Button {
    foreground: root.ink
    fontSize: Style.font.bodySmall
  }
  component Heading: RowLayout {
    required property string title
    required property string action
    required property bool alerts
    required property bool changed
    required property string glyph
    width: parent.width
    spacing: Style.space(4)
    Action {
      text: parent.title
      iconText: parent.glyph
      foreground: root.accent
      onClicked: root.requested(parent.action)
    }
    Item { Layout.fillWidth: true }
    Label {
      visible: parent.alerts || parent.changed
      text: strings.t(parent.changed ? "changed" : "alerts")
      opacity: 0.65
      font.pixelSize: Style.font.caption
      Layout.rightMargin: root.pad
    }
  }
  component Entry: Rectangle {
    id: cell
    required property var modelData
    required property bool meeting
    width: parent.width
    height: lines.implicitHeight + Style.space(14)
    color: mouse.pressed ? Style.pressedFillFor(root.ink, root.accent)
                         : mouse.containsMouse ? Style.hoverFillFor(root.ink, root.accent) : "transparent"
    radius: Style.cornerRadius
    RowLayout {
      id: lines
      anchors.verticalCenter: parent.verticalCenter
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.margins: root.pad
      spacing: Style.space(10)
      Label {
        visible: cell.meeting
        text: cell.meeting ? new Date(cell.modelData.time).toLocaleTimeString(
          Qt.locale(Commons.I18n.formatLocale), Locale.ShortFormat) : ""
        color: root.accent
        font.bold: true
      }
      Column {
        Layout.fillWidth: true
        spacing: Style.space(2)
        Label {
          width: parent.width
          text: cell.modelData.title
          font.bold: !cell.meeting
        }
        Label {
          visible: text.length > 0
          width: parent.width
          text: cell.modelData.detail
          opacity: 0.78
          font.pixelSize: Style.font.bodySmall
        }
      }
      Label {
        opacity: mouse.containsMouse ? 1 : 0.45
        color: mouse.containsMouse ? root.accent : root.ink
        text: Commons.I18n.rightToLeft ? "‹" : "›"
      }
    }
    MouseArea {
      id: mouse
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      onClicked: root.requested(cell.modelData.action)
    }
  }
  component Hint: Label {
    width: parent.width
    leftPadding: root.pad
    topPadding: Style.space(4)
    bottomPadding: Style.space(8)
    opacity: 0.7
    wrapMode: Text.WordWrap
    maximumLineCount: 3
  }

  Flickable {
    id: scroll
    anchors.fill: parent
    contentWidth: width
    contentHeight: column.implicitHeight
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    Column {
      id: column
      width: scroll.width
      spacing: Style.space(4)
      RowLayout {
        width: parent.width
        spacing: Style.space(3)
        Action {
          text: "Outlook"
          tooltipText: strings.t("open")
          iconText: "󰇮"
          fontSize: Style.font.title
          onClicked: root.requested("open")
        }
        Item { Layout.fillWidth: true }
        Action {
          visible: root.ready
          iconText: "󰑐"
          tooltipText: strings.t("refresh")
          onClicked: root.requested("refresh")
        }
        Action {
          visible: root.ready
          text: strings.t("compose")
          iconText: "󰏫"
          bordered: true
          onClicked: root.requested("compose")
        }
      }
      Ui.PanelSeparator { foreground: root.ink }
      Hint {
        visible: !root.ready
        text: root.ready ? "" : strings.t(root.phase)
      }
      Row {
        visible: !root.ready && root.phase !== "loading"
        spacing: root.pad
        Action { text: strings.t("open"); bordered: true; onClicked: root.requested("open") }
        Action { text: strings.t("retry"); onClicked: root.requested("retry") }
      }
      Column {
        visible: root.ready
        width: parent.width
        Heading {
          title: strings.t("next")
          glyph: "󰃭"
          action: "calendar"
          alerts: root.ready && !root.snapshot.calendarRead
          changed: root.ready && root.snapshot.calendarChanged
        }
        Repeater {
          model: root.ready ? root.snapshot.events : []
          Entry { meeting: true }
        }
        Hint {
          visible: root.ready && !root.snapshot.events.length
          text: strings.t("emptyCalendar")
        }
      }
      Ui.PanelSeparator { visible: root.ready; foreground: root.ink }
      Column {
        visible: root.ready
        width: parent.width
        Heading {
          title: strings.t("recent")
          glyph: "󰇮"
          action: "inbox"
          alerts: root.ready && !root.snapshot.inboxRead
          changed: root.ready && root.snapshot.inboxChanged
        }
        Repeater {
          model: root.ready ? root.snapshot.mail : []
          Entry { meeting: false }
        }
        Hint {
          visible: root.ready && !root.snapshot.mail.length
          text: strings.t("emptyMail")
        }
      }
      Ui.PanelSeparator { visible: root.ready; foreground: root.ink }
      RowLayout {
        visible: root.ready
        width: parent.width
        Action { text: strings.t("hide"); onClicked: root.requested("hide") }
        Action {
          readonly property string mode: root.ready ? root.snapshot.graph : "off"
          visible: mode !== "off"
          text: strings.t(mode === "pending" ? "cancel" : mode === "connected" ? "disconnect" : "connect")
          onClicked: root.requested(mode === "available" ? "connect" : "disconnect")
        }
        Item { Layout.fillWidth: true }
        Action { text: strings.t("quit"); onClicked: root.requested("quit") }
      }
    }
  }
}
