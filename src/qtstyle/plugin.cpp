#include <QStylePlugin>

#include "kafelstyle.h"

class KafelStylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QStyleFactoryInterface" FILE "kafel.json")
public:
    QStyle *create(const QString &key) override
    {
        return key.compare(QLatin1String("kafel"), Qt::CaseInsensitive) == 0 ? new KafelStyle : nullptr;
    }
};

#include "plugin.moc"
