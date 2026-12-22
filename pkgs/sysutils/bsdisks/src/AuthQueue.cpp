/*
    Copyright (c) 2023 Serenity Cyber Security, LLC <license@futurecrew.ru>
                Author: Gleb Popov <arrowd@FreeBSD.org>

    Redistribution and use in source and binary forms, with or without modification,
    are permitted provided that the following conditions are met:
    1. Redistributions of source code must retain the above copyright notice,
    this list of conditions and the following disclaimer.
    2. Redistributions in binary form must reproduce the above copyright notice,
    this list of conditions and the following disclaimer in the documentation
    and/or other materials provided with the distribution.
    3. Neither the name of the copyright holder nor the names of its contributors may
    be used to endorse or promote products derived from this software without specific
    prior written permission.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
    ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
    WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
    IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
    INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
    BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
    DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
    LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
    OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
    ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include <QDBusContext>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDebug>

#include <PolkitQt1/Subject>

#include "AuthQueue.h"
#include "block.h"
#include "drive.h"
#include "objectmanager.h"

using namespace PolkitQt1;

void AuthQueue::Enqueue(const QString& actionId, QObject* subject,
                        Continuation continuation)
{
    BlockOrDrive bod;
    QDBusContext* context;

    if (Block* b = qobject_cast<Block*>(subject)) {
        bod = b;
        context = b;
    }
    else if (Drive* d = qobject_cast<Drive*>(subject)) {
        bod = d;
        context = d;
    }
    else
        Q_UNREACHABLE();

    Item item {actionId, bod, std::make_shared<DBusSavedContext>(context), continuation};

    m_items.enqueue(item);
    if (m_items.size() == 1)
        dispatchItem();
}

void AuthQueue::onCheckAuthorizationFinished(Authority::Result result)
{
    Item item = m_items.dequeue();

    // start next authentication eagerly
    if (m_items.size() != 0)
        dispatchItem();

    switch (item.bod.index()) {
    case 0:
        if (!ObjectManager::Instance().BlockObjectValid(std::get<Block*>(item.bod)))
            return;
        break;
    case 1:
        if (!ObjectManager::Instance().DriveObjectValid(std::get<Drive*>(item.bod)))
            return;
        break;
    }

    item.continuation(result, item.context);
}

void AuthQueue::dispatchItem()
{
    const Item& item = m_items.head();
    auto subject = SystemBusNameSubject(item.context->message().service());
    Authority::AuthorizationFlags flags = item.context->message().isInteractiveAuthorizationAllowed()
                                        ? Authority::AllowUserInteraction
                                        : Authority::None;

    m_authority->checkAuthorization(item.actionId, subject, flags);
}

AuthQueue::AuthQueue()
{
    m_authority = Authority::instance();

    connect(m_authority, &Authority::checkAuthorizationFinished, this, &AuthQueue::onCheckAuthorizationFinished);
}
