/*
 *   SPDX-FileCopyrightText: 2013 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "DummyTransaction.h"
#include "DummyBackend.h"
#include "DummyResource.h"
#include <KRandom>
#include <QDebug>
#include <QTimer>
#include <chrono>

// #define TEST_PROCEED

constexpr int MAX_CONCURRENT_TRANSACTIONS = 5;

static std::chrono::milliseconds stepInterval()
{
    static const std::chrono::milliseconds interval(qEnvironmentVariableIsSet("DISCOVER_DUMMY_FAST_TRANSACTIONS") ? 1 : 10);
    return interval;
}

class OverseeTransactions : public QObject
{
public:
    static OverseeTransactions *self()
    {
        static OverseeTransactions *m_self = nullptr;
        if (!m_self) {
            m_self = new OverseeTransactions;
        }
        return m_self;
    }
    int m_concurrentTransactions = 0;

    void scheduleNext()
    {
        if (m_transactions.isEmpty()) {
            return;
        }

        if (m_concurrentTransactions < MAX_CONCURRENT_TRANSACTIONS) {
            auto x = m_transactions.takeFirst();
            Q_ASSERT(x->status() == Transaction::QueuedStatus);

            m_concurrentTransactions++;
            x->iterateTransaction();
        }
    }

    void scheduleTransaction(DummyTransaction *t)
    {
        t->setStatus(DummyTransaction::QueuedStatus);
        m_transactions += t;
        scheduleNext();
    }

    void transactionFinished(DummyTransaction *t)
    {
        m_concurrentTransactions--;
        Q_ASSERT(!m_transactions.contains(t));
        scheduleNext();
    }

    void cancel(DummyTransaction *t)
    {
        if (t->status() >= Transaction::DoneStatus) {
            return;
        }

        const bool wasQueued = m_transactions.removeAll(t) > 0;
        t->setStatus(DummyTransaction::CancelledStatus);
        if (!wasQueued) {
            m_concurrentTransactions--;
            scheduleNext();
        }
    }

private:
    QList<DummyTransaction *> m_transactions;
};

DummyTransaction::DummyTransaction(DummyResource *app, Role role)
    : DummyTransaction(app, {}, role)
{
}

DummyTransaction::DummyTransaction(DummyResource *app, const AddonList &addons, Transaction::Role role)
    : Transaction(app, role, addons)
    , m_app(app)
{
    setCancellable(true);

    OverseeTransactions::self()->scheduleTransaction(this);
}

void DummyTransaction::iterateTransaction()
{
    if (!m_iterate)
        return;

    if (progress() < 100) {
        setStatus(DownloadingStatus);
        setProgress(qBound(0, progress() + QRandomGenerator::global()->bounded(5), 100));
        QTimer::singleShot(stepInterval(), this, &DummyTransaction::iterateTransaction);
    } else if (status() == DownloadingStatus) {
        setStatus(CommittingStatus);
        QTimer::singleShot(stepInterval(), this, &DummyTransaction::iterateTransaction);
#ifdef TEST_PROCEED
    } else if (resource()->name() == "Dummy 101") {
        Q_EMIT proceedRequest(QStringLiteral("yadda yadda"),
                              QStringLiteral("Biii BOooo<ul><li>A</li><li>A</li>") + QStringLiteral("<li>A</li>").repeated(2)
                                  + QStringLiteral("<li>A</li></ul>"));
#endif
    } else {
        finishTransaction();
    }
}

void DummyTransaction::proceed()
{
    finishTransaction();
}

void DummyTransaction::cancel()
{
    m_iterate = false;
    OverseeTransactions::self()->cancel(this);
}

void DummyTransaction::finishTransaction()
{
    OverseeTransactions::self()->transactionFinished(this);
    AbstractResource::State newState = AbstractResource::State::Broken;
    switch (role()) {
    case InstallRole:
    case ChangeAddonsRole:
        newState = AbstractResource::Installed;
        break;
    case RemoveRole:
        newState = AbstractResource::None;
        break;
    }
    m_app->setAddons(addons());
    m_app->setState(newState);
    setStatus(DoneStatus);
}

#include "moc_DummyTransaction.cpp"
