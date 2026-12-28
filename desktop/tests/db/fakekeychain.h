#pragma once

#include <QHash>
#include <QString>

/** What keychain.cpp is in the application, kept in memory. */
namespace FakeKeychain {

extern QHash<QString, QString> items;   // "account:key" to secret
extern int reads;
/** Whether queued work waits, as behind a permission panel, until release(). */
extern bool held;
void release();

} // namespace FakeKeychain
