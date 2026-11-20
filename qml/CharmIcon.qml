import QtQuick

// Proste ikony liniowe rysowane wektorowo (bez zależności od motywu ikon).
Canvas {
    id: ic
    property string name
    property color color: "white"
    property real lineWidth: Math.max(1.5, width / 16)
    width: 24
    height: 24
    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onWidthChanged: requestPaint()

    onPaint: {
        var c = getContext("2d")
        c.reset()
        var w = width, h = height, lw = lineWidth
        c.strokeStyle = color
        c.fillStyle = color
        c.lineWidth = lw
        c.lineCap = "round"
        c.lineJoin = "round"
        c.beginPath()
        switch (name) {
        case "search":
            c.arc(w * 0.42, h * 0.42, w * 0.28, 0, Math.PI * 2)
            c.moveTo(w * 0.62, h * 0.62); c.lineTo(w * 0.9, h * 0.9)
            break
        case "share":
            c.arc(w * 0.75, h * 0.2, w * 0.1, 0, Math.PI * 2)
            c.moveTo(w * 0.35, h * 0.5); c.arc(w * 0.25, h * 0.5, w * 0.1, 0, Math.PI * 2)
            c.moveTo(w * 0.85, h * 0.8); c.arc(w * 0.75, h * 0.8, w * 0.1, 0, Math.PI * 2)
            c.moveTo(w * 0.34, h * 0.45); c.lineTo(w * 0.66, h * 0.25)
            c.moveTo(w * 0.34, h * 0.55); c.lineTo(w * 0.66, h * 0.75)
            break
        case "devices":
            c.rect(w * 0.1, h * 0.15, w * 0.8, h * 0.55)
            c.moveTo(w * 0.5, h * 0.7); c.lineTo(w * 0.5, h * 0.85)
            c.moveTo(w * 0.3, h * 0.88); c.lineTo(w * 0.7, h * 0.88)
            break
        case "settings": {
            var cx = w / 2, cy = h / 2, r1 = w * 0.42, r2 = w * 0.3, n = 8
            for (var i = 0; i < n * 2; ++i) {
                var a0 = i * Math.PI / n, a1 = (i + 1) * Math.PI / n
                var r = (i % 2 === 0) ? r1 : r2
                if (i === 0) c.moveTo(cx + r * Math.cos(a0), cy + r * Math.sin(a0))
                c.lineTo(cx + r * Math.cos(a0), cy + r * Math.sin(a0))
                c.lineTo(cx + r * Math.cos(a1), cy + r * Math.sin(a1))
            }
            c.closePath()
            c.moveTo(cx + w * 0.12, cy); c.arc(cx, cy, w * 0.12, 0, Math.PI * 2)
            break
        }
        case "start":
            c.rect(w * 0.12, h * 0.12, w * 0.76, h * 0.76)
            c.stroke()
            c.beginPath()
            c.rect(w * 0.45, h * 0.45, w * 0.32, h * 0.32)
            c.fill()
            return
        case "power":
            c.arc(w / 2, h / 2 + h * 0.04, w * 0.34, -Math.PI * 0.3, Math.PI * 1.3)
            c.moveTo(w / 2, h * 0.08); c.lineTo(w / 2, h * 0.48)
            break
        case "down":
            c.moveTo(w * 0.2, h * 0.38); c.lineTo(w * 0.5, h * 0.68); c.lineTo(w * 0.8, h * 0.38)
            break
        case "up":
            c.moveTo(w * 0.2, h * 0.62); c.lineTo(w * 0.5, h * 0.32); c.lineTo(w * 0.8, h * 0.62)
            break
        case "back":
            c.moveTo(w * 0.62, h * 0.2); c.lineTo(w * 0.32, h * 0.5); c.lineTo(w * 0.62, h * 0.8)
            break
        case "unpin":
            c.moveTo(w * 0.25, h * 0.25); c.lineTo(w * 0.75, h * 0.75)
            c.moveTo(w * 0.75, h * 0.25); c.lineTo(w * 0.25, h * 0.75)
            break
        case "pin":
            c.moveTo(w * 0.5, h * 0.2); c.lineTo(w * 0.5, h * 0.8)
            c.moveTo(w * 0.2, h * 0.5); c.lineTo(w * 0.8, h * 0.5)
            break
        case "resize":
            c.rect(w * 0.15, h * 0.15, w * 0.7, h * 0.7)
            c.moveTo(w * 0.15, h * 0.5); c.lineTo(w * 0.5, h * 0.5); c.lineTo(w * 0.5, h * 0.85)
            break
        case "group":
            c.rect(w * 0.12, h * 0.25, w * 0.32, h * 0.5)
            c.rect(w * 0.56, h * 0.25, w * 0.32, h * 0.5)
            break
        case "open":
            c.moveTo(w * 0.3, h * 0.2); c.lineTo(w * 0.75, h * 0.5); c.lineTo(w * 0.3, h * 0.8); c.closePath()
            c.fill()
            return
        case "lock":
            c.rect(w * 0.22, h * 0.45, w * 0.56, h * 0.42)
            c.moveTo(w * 0.34, h * 0.45); c.lineTo(w * 0.34, h * 0.32)
            c.arc(w / 2, h * 0.32, w * 0.16, Math.PI, 0)
            c.lineTo(w * 0.66, h * 0.45)
            break
        case "sleep":      // księżyc
            c.arc(w * 0.48, h * 0.52, w * 0.34, Math.PI * 0.32, Math.PI * 1.68)
            c.arc(w * 0.66, h * 0.4, w * 0.24, Math.PI * 1.45, Math.PI * 0.55, true)
            break
        case "restart":    // strzałka w kółku
            c.arc(w / 2, h / 2, w * 0.33, -Math.PI * 0.3, Math.PI * 1.5)
            // grot na końcu łuku (u góry, zgodnie z ruchem wskazówek zegara – w prawo)
            c.moveTo(w * 0.36, h * 0.04); c.lineTo(w * 0.5, h * 0.17); c.lineTo(w * 0.36, h * 0.3)
            break
        case "logout":     // drzwi i strzałka na zewnątrz
            c.moveTo(w * 0.5, h * 0.15); c.lineTo(w * 0.18, h * 0.15); c.lineTo(w * 0.18, h * 0.85); c.lineTo(w * 0.5, h * 0.85)
            c.moveTo(w * 0.4, h * 0.5); c.lineTo(w * 0.88, h * 0.5)
            c.moveTo(w * 0.72, h * 0.34); c.lineTo(w * 0.88, h * 0.5); c.lineTo(w * 0.72, h * 0.66)
            break
        case "user":
            c.arc(w / 2, h * 0.35, w * 0.2, 0, Math.PI * 2)
            c.moveTo(w * 0.15, h * 0.92); c.quadraticCurveTo(w / 2, h * 0.45, w * 0.85, h * 0.92)
            break
        }
        c.stroke()
    }
}
