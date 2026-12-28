#include "fakekeychain.h"
#include "sync/keychain.h"

#include <QList>

namespace FakeKeychain {

QHash<QString, QString> items;
int reads = 0;
bool held = false;

static QList<std::function<void()>> queue;

void release()
{
    held = false;
    while (!queue.isEmpty())
        queue.takeFirst()();
}

} // namespace FakeKeychain

namespace BookWorm::Keychain {

using namespace FakeKeychain;

bool store(const QString &account, const QString &key, const QString &secret)
{
    items.insert(account + QLatin1Char(':') + key, secret);
    return true;
}

QString retrieve(const QString &account, const QString &key)
{
    ++reads;
    return items.value(account + QLatin1Char(':') + key);
}

bool remove(const QString &account, const QString &key)
{
    items.remove(account + QLatin1Char(':') + key);
    return true;
}

void runSerial(std::function<void()> job)
{
    queue.append(std::move(job));
    if (!held)
        release();
}

bool flush(int)
{
    return !held;
}

} // namespace BookWorm::Keychain
