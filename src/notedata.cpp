#include "notedata.h"

#include <QDBusArgument>
#include <QRegularExpression>
#include <QUrl>

QImage NoteData::image(int width, int height, int stride, bool alpha, int bits, int channels, const QByteArray &data)
{
    if (width < 1 || height < 1 || width > 4096 || height > 4096 || bits != 8 || channels != (alpha ? 4 : 3)) return {};
    if (stride < width * channels || qint64(stride) * (height - 1) + width * channels > data.size()) return {};
    const QImage view(reinterpret_cast<const uchar *>(data.constData()), width, height, stride, alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
    // kopia: dane należą do komunikatu D-Bus; w dymku i tak jest mały
    return width > 256 || height > 256 ? view.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation) : view.copy();
}

QImage NoteData::image(const QVariant &hint)
{
    if (!hint.canConvert<QDBusArgument>()) return {};
    const auto arg = hint.value<QDBusArgument>();
    if (arg.currentSignature() != QLatin1String("(iiibiiay)")) return {};
    int width, height, stride, bits, channels;
    bool alpha;
    QByteArray data;
    arg.beginStructure();
    arg >> width >> height >> stride >> alpha >> bits >> channels >> data;
    arg.endStructure();
    return image(width, height, stride, alpha, bits, channels, data);
}

QString NoteData::body(const QString &text)
{
    static const QRegularExpression token(QStringLiteral("<(/?)([A-Za-z]+)(?:\\s[^<>]*)?(/?)>|&(?:[A-Za-z]{2,8}|#[0-9]{1,7}|#x[0-9A-Fa-f]{1,6});|[<>&\\n]"));
    const QString in = text.left(4000).trimmed();
    QString out;
    qsizetype at = 0;
    for (auto it = token.globalMatch(in); it.hasNext();) {
        const auto m = it.next();
        out += QStringView(in).mid(at, m.capturedStart() - at);
        at = m.capturedEnd();
        const QString t = m.captured(), tag = m.captured(2).toLower();
        if (!tag.isEmpty()) {
            if (tag == QLatin1String("br") || (tag == QLatin1String("p") && !m.captured(1).isEmpty())) out += QLatin1String("<br>");
            else if (tag == QLatin1String("b") || tag == QLatin1String("i") || tag == QLatin1String("u")) out += QLatin1Char('<') + m.captured(1) + tag + QLatin1Char('>');
        } else if (t == QLatin1String("\n")) out += QLatin1String("<br>");
        else out += t.size() > 1 ? t : t.toHtmlEscaped();
    }
    out += QStringView(in).mid(at);
    while (out.endsWith(QLatin1String("<br>"))) out.chop(4);
    return out;
}

QString NoteData::icon(const QString &value)
{
    return value.startsWith(QLatin1String("file:")) ? QUrl(value).toLocalFile() : value;
}
