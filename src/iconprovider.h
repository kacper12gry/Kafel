#pragma once

#include <QFileInfo>
#include <QIcon>
#include <QQuickImageProvider>

// image://icon/<nazwa-lub-ścieżka> – ikony z motywu ikon (QIcon::fromTheme) albo pliku.
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    QPixmap requestPixmap(const QString &request, QSize *size, const QSize &requestedSize) override
    {
        const QString id = request.section(QLatin1Char('?'), 0, 0);       // „?motyw” tylko odświeża pamięć podręczną QML
        const int s = requestedSize.width() > 0 ? requestedSize.width() : 64;
        QIcon icon;
        if (QFileInfo(id).isAbsolute())
            icon = QIcon(id);
        else
            icon = QIcon::fromTheme(id);
        if (icon.isNull())
            icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
        const QPixmap pm = icon.pixmap(QSize(s, s));
        if (size)
            *size = pm.size();
        return pm;
    }
};
