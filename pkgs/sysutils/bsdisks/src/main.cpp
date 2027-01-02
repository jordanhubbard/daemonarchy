/*
    Copyright 2016-2022 Gleb Popov <6yearold@gmail.com>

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

#include <QSet>

#include <stdarg.h>
#include <sysexits.h>
#include <syslog.h>

#include "bsdisks.h"
#include "manageradaptor.h"
#include "adaptors.h"
#include "objectmanager.h"
#include "block.h"
#include "drive.h"
#include "geomprober.h"
#include "filesystemprober.h"
#include "zfsprober.h"
#include "devdthread.h"

ObjectManager manager;
BsdisksConfig config;

BsdisksConfig& BsdisksConfig::get()
{
    return config;
}

/* Initialized in main */
static QtMessageHandler old_message_handler = NULL;
static bool syslog_output;
static bool no_debug;

static void message_handler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    if(syslog_output)
    {
        QByteArray local_msg = msg.toLocal8Bit();
        switch (type)
        {
        case QtDebugMsg:
            syslog(LOG_DEBUG | LOG_DAEMON, "%s\n", local_msg.constData());
            break;
        case QtInfoMsg:
            syslog(LOG_INFO | LOG_DAEMON, "%s\n", local_msg.constData());
            break;
        case QtWarningMsg:
            syslog(LOG_WARNING | LOG_DAEMON, "%s\n", local_msg.constData());
            break;
        case QtCriticalMsg:
            /* Tone it down a bit here */
            syslog(LOG_ERR | LOG_DAEMON, "%s\n", local_msg.constData());
            break;
        case QtFatalMsg:
            /* Tone it down a bit here */
            syslog(LOG_CRIT | LOG_DAEMON, "%s\n", local_msg.constData());
            break;
        }
    }

    if((old_message_handler != NULL) && !no_debug)
        (*old_message_handler)(type, context, msg);
}

int main(int argc, char** argv)
{
    qRegisterMetaType<Configuration>();
    qRegisterMetaType<ConfigurationList>();
    qRegisterMetaType<QVariantMapMap>();
    qRegisterMetaType<DBUSManagerStruct>();
    qRegisterMetaType<QSet<QString>>();
    qRegisterMetaType<DiskInfo>();
    qRegisterMetaType<Part>();
    qRegisterMetaType<PartTableInfo>();
    qRegisterMetaType<ZFSInfo>();

    qDBusRegisterMetaType<QByteArrayList>();
    qDBusRegisterMetaType<Configuration>();
    qDBusRegisterMetaType<ConfigurationList>();
    qDBusRegisterMetaType<QVariantMapMap>();
    qDBusRegisterMetaType<DBUSManagerStruct>();

    QFile configFile(INSTALL_PREFIX "/etc/bsdisks.conf");

    if(configFile.open(QIODevice::ReadOnly))
    {
        QTextStream stream(&configFile);

        while(!stream.atEnd())
        {
            const auto line = stream.readLine().trimmed();

            if(line.startsWith('#'))
                continue;

            // Split on the first '=' only, flags like "-o foo=bar" contain more
            const auto eq = line.indexOf('=');

            if(eq < 0)
                continue;

            auto key = line.left(eq).trimmed();
            auto value = line.mid(eq + 1).trimmed();

            if(key == QStringLiteral("mount_msdosfs_flags"))
                BsdisksConfig::get().MountMsdosfsFlags = value;

            if(key == QStringLiteral("mount_cd9660_flags"))
                BsdisksConfig::get().MountCd9660Flags = value;

            else if(key == QStringLiteral("prefer_native_ext2"))
                BsdisksConfig::get().PreferNativeExt2 = value != "false";

            else if(key == QStringLiteral("handle_zfs_filesystems"))
                BsdisksConfig::get().HandleZFSFilesystems = value != "false";
        }
    }
    configFile.close();

    QCoreApplication::setSetuidAllowed(true);
    QCoreApplication app(argc, argv);

    if(!QDBusConnection::systemBus().registerService("org.freedesktop.UDisks2"))
    {
        qCritical() << "Could not register UDisks2 service";
        return EX_UNAVAILABLE;
    }

    syslog_output = QCoreApplication::arguments().contains("--syslog-output");
    no_debug = QCoreApplication::arguments().contains("--no-debug");
    old_message_handler = qInstallMessageHandler(&message_handler);

    new ObjectManagerAdaptor(&manager);

    QThreadPool::globalInstance()->setExpiryTimeout(-1);
    QThreadPool::globalInstance()->setMaxThreadCount(4);

    QDBusConnection::systemBus().registerObject(
        "/org/freedesktop/UDisks2", &manager);

    manager.initialProbe();

    DevdThread devd;
    QObject::connect(&devd, &DevdThread::blockAdded, &manager, &ObjectManager::addBlock);
    QObject::connect(&devd, &DevdThread::blockChanged, &manager, &ObjectManager::updateBlock);
    QObject::connect(&devd, &DevdThread::blockRemoved, &manager, &ObjectManager::removeBlock);
    QObject::connect(&devd, &DevdThread::fsMounted, &manager, &ObjectManager::mountFS);
    QObject::connect(&devd, &DevdThread::fsUnmounted, &manager, &ObjectManager::unmountFS);
    devd.start();

    app.exec();
}
