import QtQuick
import Kafel.Core
import Kafel.Ui

// Stan okien i powłoki dla testów (scripts/test-*.sh, plik z KAFEL_WM_STATE).
Item {
    id: wm
    property var shell
    property var authDialog
    property var batteryWatch
    property var clientCursor
    property var clipboardPanel
    property var consentDialog
    property var diskPrompt
    property var locationDialog
    property var mouseTracker
    property var osk
    property var pairingDialog
    property var popupGrab
    property var powerMenu
    property var recordPanel
    property var runDialog
    property var screenPicker
    property var sessionEnd
    property var shortcutAsk
    property var startScreen
    property var taskbar
    property var trayFlyout
    property var notes
    property var lockScreen
    property var taskManager
    property var oskControl
    property var inputPopups
    property var idleControl

    readonly property var lensState: ({ level: shell.magnifier.level, x: shell.lensOrigin.x, y: shell.lensOrigin.y, held: KeyAssist.held, pointerMode: KeyAssist.pointerMode })
    function wmState() {
        // x, y – w oknie ekranu; gx, gy – globalnie (wszystkie ekrany)
        function rect(it) { var p = it.mapToItem(null, 0, 0), g = it.mapToGlobal(0, 0)
                            return { x: Math.round(p.x), y: Math.round(p.y), w: Math.round(it.width), h: Math.round(it.height), gx: Math.round(g.x), gy: Math.round(g.y) } }
        var ws = shell.windows.map(w => ({ title: w.title, mode: w.mode, zone: w.zone, frame: rect(w), cw: Math.round(w.contentWidth),
                                     ch: Math.round(w.contentHeight), normal: { x: w.normalGeometry.x, y: w.normalGeometry.y,
                                     w: w.normalGeometry.width, h: w.normalGeometry.height }, minimized: w.minimized,
                                     workspace: w.workspace, active: w === shell.activeWindow, visible: w.visible, resting: w.resting, z: w.z,
                                     parent: w.parentChrome ? w.parentChrome.title : "", modal: w.modal, content: w.contentType, tearing: !!shell.hints && !!w.xdgSurface && shell.hints.tearingOf(w.xdgSurface.surface), resizable: w.isResizable,
                                     decorated: w.decorated, attention: w.attention, icon: w.icon, bells: w.bellCount, alive: !!w.toplevel, screen: w.host ? w.host.screenName : "", dragging: w.drag !== null, mapped: w.mapped, min: w.toplevel ? [w.toplevel.minSize.width, w.toplevel.minSize.height] : [], max: w.toplevel ? [w.toplevel.maxSize.width, w.toplevel.maxSize.height] : [] }))
        var pops = shell.popupItems.filter(p => p && p.visible).map(p => rect(p))
        return JSON.stringify({ screen: { w: shell.width, h: shell.height }, area: { w: shell.workArea.width, h: shell.workArea.height },
                                screens: shell.hosts.map(h => ({ name: h.screenName, primary: h.isPrimary, w: h.width, h: h.height })),
                                taskbarVisible: taskbar.visible, fullscreenActive: shell.fullscreenActive, grab: popupGrab.active,
                                taskItems: shell.taskItems.length, keyboardPid: shell.seatFocus.surface && shell.seatFocus.surface.client ? shell.seatFocus.surface.client.processId : 0, desktop: { shown: shell.desktopLayer.shown, focused: shell.desktopFocused, front: DesktopFiles.front, z: shell.desktopLayer.z, rect: rect(shell.desktopLayer), menu: shell.desktopMenuOpen }, badges: shell.badges, workspace: shell.currentWorkspace,
                                tablet: { on: shell.tabletMode, front: shell.tabletFront ? shell.tabletFront.title : "", list: shell.windowListOpen }, start: shell.startOpen, search: startScreen.searchText,
                                lens: lensState, spoken: ScreenReader.spoken, windowMenu: shell.windowMenuChrome !== null, menuItem: shell.openMenu && shell.openMenu.current >= 0 ? shell.openMenu.items[shell.openMenu.current].label : "", media: Media.available,
                                snapPreview: shell.snapPreviewZone, picker: screenPicker.mode, record: { state: Recorder.state, seconds: Recorder.seconds, open: recordPanel.opened, count: recordPanel.count, kind: recordPanel.kind, options: recordPanel.options, rect: rect(recordPanel.card), available: Recorder.available }, idleInhibitors: shell.idleInhibitors, locked: shell.locked, runDialog: runDialog.opened, power: { menu: powerMenu.opened, current: powerMenu.current, items: powerMenu.actions.map(a => a.id), rect: rect(powerMenu.card), lid: PowerControl.lidClosed, docked: PowerControl.docked, hibernate: PowerControl.canHibernate, minutes: idleControl.sleepMinutes, sleepApps: ScreenSaver.sleepApps },
                                battery: { level: batteryWatch.level, percent: SysStatus.batteryPercent, minutes: SysStatus.batteryMinutes, shown: batteryWatch.visible, left: batteryWatch.secondsLeft,
                                           rect: rect(batteryWatch) }, unread: shell.unread, lockNotes: lockScreen.noteCards, lockTyped: lockScreen.typedLength,
            tasks: taskManager.opened ? { tab: taskManager.tab, rect: rect(taskManager), picked: taskManager.picked, asked: taskManager.asked, count: Processes.count, sort: Processes.sortKey, totals: Processes.totals, samples: (Processes.history.cpu || []).length, tabs: rect(taskManager.tabs), search: rect(taskManager.search), list: rect(taskManager.processList), end: rect(taskManager.endButton) } : null, auth: { shown: authDialog.opened, asking: authDialog.asking, focused: authDialog.fieldFocused, action: PolkitAgent.actionId, program: PolkitAgent.program,
                                        users: PolkitAgent.users.length, error: PolkitAgent.error, rect: rect(authDialog.card) }, clock: taskbar.clockTexts, toasts: notes.toasts.count,
                                toastBottoms: Array.from({ length: notes.toastItems.count }, (_, i) => notes.toastItems.itemAt(i) ? Math.round(notes.toastItems.itemAt(i).mapToItem(null, 0, notes.toastItems.itemAt(i).height).y) : 0),
                                toastTexts: Array.from({ length: notes.toasts.count }, (_, i) => notes.toasts.get(i).summary + ": " + notes.toasts.get(i).body), noteProgress: Array.from({ length: notes.toasts.count }, (_, i) => notes.toasts.get(i).progress), noteLinks: Array.from({ length: notes.toastItems.count }, (_, i) => { const it = notes.toastItems.itemAt(i); return it ? it.content.bodyPoint() : null }), noteButtons: Array.from({ length: notes.toastItems.count }, (_, i) => notes.toastItems.itemAt(i) ? notes.toastItems.itemAt(i).content.points() : []), notePictures: Array.from({ length: notes.toastItems.count }, (_, i) => notes.toastItems.itemAt(i) ? notes.toastItems.itemAt(i).content.pictureReady : false), notes: Array.from({ length: notes.notificationHistory.count }, (_, i) => ({ summary: notes.notificationHistory.get(i).summary, body: notes.notificationHistory.get(i).body, live: notes.notificationHistory.get(i).live })), noteList: trayFlyout.notePoints(), jobs: JobViews.items, jobProgress: shell.jobProgress, jobCards: Array.from({ length: notes.jobItems.count }, (_, i) => notes.jobItems.itemAt(i) ? { id: notes.jobItems.itemAt(i).job, detail: notes.jobItems.itemAt(i).content.detail, points: notes.jobItems.itemAt(i).content.points() } : {}), jobList: trayFlyout.jobPoints(), dnd: shell.dnd, trayPanel: shell.trayPanel, vpns: Network.vpns, osd: shell.osdKind, audio: { items: Audio.items, sinks: Audio.sinks, streams: Audio.streams, cards: Audio.cards, sink: Audio.sink, source: Audio.source },
                                disks: Disks.drives, traySlots: taskbar.traySlots(), ejectAt: trayFlyout.ejectButtons(), diskPrompt: { shown: diskPrompt.opened, focused: diskPrompt.fieldFocused, error: diskPrompt.error, busy: diskPrompt.busy, rect: rect(diskPrompt.card) },
                                shortcutAsk: { shown: shortcutAsk.opened, app: GlobalShortcuts.app, combos: shortcutAsk.combos, errors: shortcutAsk.errors, active: shortcutAsk.active, fields: shortcutAsk.fields.map(rect), rect: rect(shortcutAsk.card) },
                                location: { shown: locationDialog.opened, app: LocationAgent.app, inUse: LocationAgent.inUse, rect: rect(locationDialog.card) }, privacyTip: taskbar.privacyText,
                                pairing: { shown: pairingDialog.opened, kind: BluetoothAgent.kind, device: BluetoothAgent.device, code: BluetoothAgent.code, entered: BluetoothAgent.entered, focused: pairingDialog.fieldFocused, rect: rect(pairingDialog.card) },
                                consent: { shown: consentDialog.visible, app: shell.consentExe, rect: rect(consentDialog) }, share: { open: shell.sharePicking, control: shell.shareControl, text: shell.shareCard.text, remember: rect(shell.shareCard.rememberSwitch), rect: rect(shell.shareCard) }, controllers: ScreenCastPortal.controllers, capture: { active: InputCapture.active, programs: InputCapture.programs }, sharing: { on: shell.screenSharing, by: shell.screenSharingBy },
                                ending: { action: sessionEnd.action, shown: sessionEnd.visible, remaining: sessionEnd.remaining.length, rect: rect(sessionEnd) },
                                blanked: ScreenPower.blanked, pointerOp: shell.pointerOp !== null, cursor: shell.shellCursor, applied: ShellKeys.appliedCursor(), clientShape: shell.clientShape, clientCursor: shell.clientCursorShown, cursorPid: clientCursor.surface && clientCursor.surface.client ? clientCursor.surface.client.processId : 0, pointerFocus: shell.compositor.defaultSeat.mouseFocus !== null, mouseInside: !!mouseTracker.mouseInside, shortcutsInhibited: ShellKeys.shortcutsInhibited, osk: { shown: shell.oskShown, auto: oskControl.oskAuto, pan: Math.round(shell.oskPan), maxPan: Math.round(oskControl.oskMaxPan), manual: oskControl.oskPanManual,
                                       cursor: [Math.round(Qt.inputMethod.cursorRectangle.y), Math.round(Qt.inputMethod.cursorRectangle.height)], tablet: Osk.tabletMode, textField: Osk.textFieldFocused, shellField: shell.shellFieldFocused, height: Math.round(osk.height) }, inputMethod: { running: InputMethods.running, active: InputMethods.active, popups: Array.from({ length: inputPopups.items.count }, (_, i) => inputPopups.items.itemAt(i)).filter(p => p && p.visible).map(rect) }, clipboard: { open: clipboardPanel.opened, texts: Clipboard.entries.map(e => e.kind === "image" ? "[obraz " + e.size + "]" : e.text) }, nightLight: { temperature: NightLight.temperature, wanted: NightLight.wanted, available: NightLight.available }, accent: KTheme.accent + "", startScale: startScreen.k, startGrid: { rows: startScreen.grid.rows, unit: startScreen.grid.unit, customizing: startScreen.customizing, margin: startScreen.margin, groups: startScreen.places.cells.map(c => [Math.round(c.x), Math.round(c.w), c.packed.width]), tiles: startScreen.places.cells.map(c => c.packed.positions.map(p => [p.x, p.y])), names: shell.groups.map(g => [g.name, g.tiles.length]), width: startScreen.places.width, scroll: Math.round(startScreen.scrolled), origin: rect(startScreen.tilesRoot), drag: startScreen.dragItem ? rect(startScreen.dragItem) : null, focus: startScreen.focusedTile() ? rect(startScreen.focusedTile()) : null, overview: startScreen.zoomedOut, apps: startScreen.allApps }, startSize: [Math.round(startScreen.width), Math.round(startScreen.height)], windows: ws, popups: pops })
    }
    Timer { interval: 150; repeat: true; running: Launcher.wmStateWanted(); onTriggered: Launcher.writeWmState(wmState()) }
}
