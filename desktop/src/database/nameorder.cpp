#include "nameorder.h"

#include <QLocale>
#include <QSettings>

namespace BookWorm {

// Main.qml keeps the language in the settings, under this name. Until it is
// saved for the first time the rule is the one Main.qml starts with.
QString interfaceLanguage()
{
    const QString system = QLocale().name().startsWith(QLatin1String("pl")) ? QStringLiteral("pl")
                                                                            : QStringLiteral("en");
    return QSettings().value(QStringLiteral("language"), system).toString();
}

NameOrder::NameOrder()
    : m_collator(QLocale(interfaceLanguage() == QLatin1String("pl") ? QStringLiteral("pl_PL")
                                                                    : QStringLiteral("en_US")))
{
}

int NameOrder::compare(const QString &a, const QString &b) const
{
    const int order = m_collator.compare(a, b);
    return order != 0 ? order : QString::compare(a, b);
}

} // namespace BookWorm
