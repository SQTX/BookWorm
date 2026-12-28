#pragma once

#include <QCollator>
#include <QString>

namespace BookWorm {

/** "pl" or "en": what was chosen in the settings, else what the system speaks. */
QString interfaceLanguage();

/**
 * The order names and titles are shown in: by the rules of the interface
 * language. SQLite compares bytes, which puts "Łódź" after "Zoo".
 *
 * Usable as the comparison of a sort. Only identical texts are equal in it, so
 * the order does not depend on how the rows came. Reads the language when made.
 */
class NameOrder
{
public:
    NameOrder();

    int compare(const QString &a, const QString &b) const;
    bool operator()(const QString &a, const QString &b) const { return compare(a, b) < 0; }

private:
    QCollator m_collator;
};

} // namespace BookWorm
