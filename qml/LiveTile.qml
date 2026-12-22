import QtQuick
import Kafel.Core

// Zawartość żywego kafelka: dwie „strony”, które co kilka sekund przesuwają się w górę.
Item {
    id: live
    property string kind          // clock | calendar | system
    property string size
    property bool running: true
    property int page: 0
    readonly property date now: minuteClock.now
    readonly property bool compact: size === "small"

    clip: true

    MinuteClock { id: minuteClock; active: live.running }
    Timer {
        // losowe opóźnienie, żeby kafelki nie zmieniały się jednocześnie
        interval: 5000 + Math.random() * 4000
        running: live.running && !live.compact
        repeat: true
        onTriggered: live.page = 1 - live.page
    }

    readonly property var days: ["niedziela", "poniedziałek", "wtorek", "środa", "czwartek", "piątek", "sobota"]
    readonly property var months: ["stycznia", "lutego", "marca", "kwietnia", "maja", "czerwca", "lipca",
                                   "sierpnia", "września", "października", "listopada", "grudnia"]
    readonly property var monthsNom: ["styczeń", "luty", "marzec", "kwiecień", "maj", "czerwiec", "lipiec",
                                      "sierpień", "wrzesień", "październik", "listopad", "grudzień"]

    property string memText: SysInfo.memoryText()
    property real memUsage: SysInfo.memoryUsage()
    property string uptime: SysInfo.uptimeText()
    property real cpu: SysInfo.cpuLoad()
    Timer {
        interval: 4000; running: live.running && live.kind === "system"; repeat: true; triggeredOnStart: true
        onTriggered: {
            live.memText = SysInfo.memoryText()
            live.memUsage = SysInfo.memoryUsage()
            live.uptime = SysInfo.uptimeText()
            live.cpu = SysInfo.cpuLoad()
        }
    }

    Column {
        id: pages
        width: parent.width
        y: -live.page * live.height
        Behavior on y { NumberAnimation { duration: 600; easing.type: Easing.OutCubic } }

        // --- strona 1 ---
        Item {
            width: live.width
            height: live.height

            // Zegar
            Column {
                visible: live.kind === "clock"
                anchors.centerIn: parent
                spacing: 2
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Qt.formatTime(live.now, SystemConfig.timeFormat)
                    color: "white"; font.family: KTheme.font; font.weight: Font.Light
                    font.pixelSize: SystemConfig.clock.hours24 ? (live.compact ? 18 : live.size === "medium" ? 36 : 52)
                                                              : (live.compact ? 13 : live.size === "medium" ? 28 : 46)
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: !live.compact
                    text: live.days[live.now.getDay()] + ", " + live.now.getDate() + " " + live.months[live.now.getMonth()]
                    color: "white"; font.family: KTheme.font; font.pixelSize: 13
                }
            }

            // Kalendarz
            Item {
                visible: live.kind === "calendar"
                anchors.fill: parent
                Text {
                    x: live.compact ? (parent.width - width) / 2 : 12
                    y: live.compact ? (parent.height - height) / 2 : 6
                    text: live.now.getDate()
                    color: "white"; font.family: KTheme.font; font.weight: Font.Light
                    font.pixelSize: live.compact ? 30 : 64
                }
                Text {
                    visible: !live.compact
                    x: 14
                    y: live.size === "medium" ? 78 : 84
                    text: live.days[live.now.getDay()]
                    color: "white"; font.family: KTheme.font; font.pixelSize: 13
                }
            }

            // System
            Column {
                visible: live.kind === "system"
                x: 12; y: 10
                width: parent.width - 24
                spacing: 4
                Text {
                    text: live.compact ? Math.round(live.memUsage * 100) + "%" : SysInfo.hostName
                    color: "white"; font.family: KTheme.font; font.weight: Font.Light
                    font.pixelSize: live.compact ? 18 : 24
                    width: parent.width; elide: Text.ElideRight
                }
                Text {
                    visible: !live.compact
                    text: "Pamięć: " + live.memText
                    color: "white"; font.family: KTheme.font; font.pixelSize: 12
                }
                Rectangle {
                    visible: !live.compact
                    width: parent.width; height: 4
                    color: Qt.rgba(1, 1, 1, 0.25)
                    Rectangle { width: parent.width * live.memUsage; height: parent.height; color: "white" }
                }
            }
        }

        // --- strona 2 ---
        Item {
            width: live.width
            height: live.height
            Column {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 24
                spacing: 4
                Text {
                    text: live.kind === "clock" ? "Dzień " + live.dayOfYear() + " z " + live.daysInYear()
                        : live.kind === "calendar" ? live.monthsNom[live.now.getMonth()] + " " + live.now.getFullYear()
                        : "Czas pracy: " + live.uptime
                    color: "white"; font.family: KTheme.font; font.pixelSize: 16
                    width: parent.width; wrapMode: Text.WordWrap
                }
                Text {
                    text: live.kind === "clock" ? "Tydzień " + live.weekNumber()
                        : live.kind === "calendar" ? "Brak wydarzeń na dziś"
                        : "Obciążenie CPU: " + Math.round(live.cpu * 100) + "%"
                    color: Qt.rgba(1, 1, 1, 0.8); font.family: KTheme.font; font.pixelSize: 12
                    width: parent.width; wrapMode: Text.WordWrap
                }
            }
        }
    }

    function dayOfYear() {
        var start = new Date(now.getFullYear(), 0, 0)
        return Math.floor((now - start) / 86400000)
    }
    function daysInYear() {
        var y = now.getFullYear()
        return (y % 4 === 0 && y % 100 !== 0) || y % 400 === 0 ? 366 : 365
    }
    function weekNumber() {
        var d = new Date(Date.UTC(now.getFullYear(), now.getMonth(), now.getDate()))
        var day = d.getUTCDay() || 7
        d.setUTCDate(d.getUTCDate() + 4 - day)
        var yearStart = new Date(Date.UTC(d.getUTCFullYear(), 0, 1))
        return Math.ceil(((d - yearStart) / 86400000 + 1) / 7)
    }
}
