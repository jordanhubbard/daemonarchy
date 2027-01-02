/*
    Copyright 2016-2022 Gleb Popov <6yearold@gmail.com>
    Copyright (c) 2023 Serenity Cyber Security, LLC <license@futurecrew.ru>
                Author: Alexey Yushkin <x636808@gmail.com>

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

#include "bsdisks.h"
#include "blockfilesystem.h"
#include "block.h"
#include "objectmanager.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QDir>

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>

#include <sys/param.h>
#include <sys/ucred.h>
#include <sys/mount.h>
#include <sys/stat.h>

#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>
#include <errno.h>

namespace ranges = std::ranges;
namespace views = std::views;

static bool alreadyMounted(QDir d)
{
    struct statfs* buf;
    int count = ::getmntinfo(&buf, MNT_NOWAIT);

    if(!count)
    {
        QString error = QString::fromLocal8Bit(::strerror(errno));
        qDebug() << "alreadyMounted: getmntinfo failed: " << error;
        return false;
    }

    for(const auto b : std::span(buf, count))
    {
        auto mntOn = QString::fromLocal8Bit(b.f_mntonname);
        if(d == QDir(mntOn))
            return true;
    }

    return false;
}

static QString createMountPoint(QString id, uid_t uid, int suff = 0)
{
    // The trusted parent must exist before we touch anything under it.
    if(!QDir(QStringLiteral("/media")).mkpath(QStringLiteral(".")))
    {
        qWarning() << "createMountPoint: cannot create /media";
        return QString();
    }

    auto mp = suff == 0 ? QStringLiteral("/media/") + id
                        : QStringLiteral("/media/") + id + QString::number(suff);
    QDir mpDir(mp);

    if(mpDir.exists() && alreadyMounted(mpDir))
        return createMountPoint(id, uid, ++suff);

    // Create the leaf ourselves with mkdir(2) rather than mkpath(): we must
    // never follow a symlink that a previous run (or a malicious user) may
    // have left in /media.
    const QByteArray path = mp.toLocal8Bit();
    if(::mkdir(path.constData(), 0755))
    {
        if(errno != EEXIST)
        {
            qWarning() << "createMountPoint: cannot create " << mp << ": " << QString::fromLocal8Bit(::strerror(errno));
            return QString();
        }

        // Something is already at that path. Reuse only a real directory; a
        // symlink or file (possibly planted) must not be followed, move on.
        struct stat st;
        if(::lstat(path.constData(), &st) || !S_ISDIR(st.st_mode))
            return createMountPoint(id, uid, ++suff);
    }

    // Only cosmetic: filesystems without Unix permissions get their owner
    // passed to the mount helper, the others are covered by their own root
    // directory. AT_SYMLINK_NOFOLLOW so chown cannot be redirected elsewhere.
    if(::fchownat(AT_FDCWD, path.constData(), uid, -1, AT_SYMLINK_NOFOLLOW))
        qWarning() << "createMountPoint: chown of " << mp << " failed: " << QString::fromLocal8Bit(::strerror(errno));

    return mp;
}

static void removeMountPoint(QString mp, bool checkIfEmpty = false)
{
    if(!mp.startsWith(QStringLiteral("/media")))
        return;

    QDir mpDir(mp);

    if(checkIfEmpty && mpDir.entryList().count() > 2) // '.' and '..' also counts
        return;

    auto dirName = mpDir.dirName();
    mpDir.cdUp();
    mpDir.rmdir(dirName);
}

static std::optional<gid_t> primaryGid(uid_t uid)
{
    if(const struct passwd* pw = ::getpwuid(uid))
        return pw->pw_gid;

    qWarning() << "Mount: no passwd entry for uid " << uid << ", not setting a group";
    return std::nullopt;
}

// Owner and mode for the FUSE drivers of filesystems without Unix
// permissions. Their umask defaults to 0, i.e. world-writable, where Linux'
// in-kernel vfat/exfat/ntfs3 use the umask of the mounting process (022).
static QString fuseOwnerOpts(uid_t uid)
{
    QString opts = QStringLiteral("uid=") + QString::number(uid);

    if(const auto gid = primaryGid(uid))
        opts += QStringLiteral(",gid=") + QString::number(*gid);

    return opts + QStringLiteral(",umask=022");
}

QString BlockFilesystem::Mount(const QVariantMap& options)
{
    auto context = parentBlock();

    // Prefer the device's filesystem label if one exists
    QString id = parentBlock()->idLabel();
    // Otherwise fall back to the device ID. GEOM accepts "." and ".." as
    // labels, never use them as a path component.
    if (id.isEmpty() || id == QStringLiteral(".") || id == QStringLiteral("..")) {
        id = parentBlock()->id();
    }
    // The label (and the description/serial the device ID is built from) is
    // attacker-controlled; keep it a single printable component below /media.
    // A '/' would create sub-directories or let "../" escape, and a NUL or
    // control character makes QDir and the mount helper disagree on the path.
    static const QRegularExpression unsafe(QStringLiteral("[\\x00-\\x1f/]"));
    id.replace(unsafe, QStringLiteral("_"));

    // fail if already mounted
    if(mountPoints.count() > 0)
    {
        QString error = "Mount: device " + id + " already mounted";
        qDebug() << error;
        DBUS_THROW_CONTEXT_IMPL("org.freedesktop.UDisks2.Error.AlreadyMounted", error, parentBlock());
    }

    // https://dbus.freedesktop.org/doc/dbus-specification.html#bus-messages-get-connection-credentials
    auto uidReply = context->connection().interface()->serviceUid(context->message().service());
    if(!uidReply.isValid()) {
        QString error = "Mount: interface.serviceUid() failed";
        DBUS_RETHROW_CONTEXT(uidReply);
    }

    ObjectManager::Instance().CheckAuth(QStringLiteral("org.freedesktop.udisks2.filesystem-mount"), parentBlock(),
                                 [this, id, uid = uidReply.value()](auto result, auto context) mutable
    {
        if (result != PolkitQt1::Authority::Result::Yes)
            DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.NotAuthorized", "Not authorized");

        QProcess mount;
        QString mountPoint = filesystem == "zfs"
            ? zfsDataset
            : createMountPoint(id.replace(' ', '_'), uid);

        if(mountPoint.isEmpty())
            DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.Failed", "Mount: cannot create mount point for " + id);

        QStringList args;

        auto mountProg = QStringLiteral("/sbin/mount");
        if(filesystem == "msdosfs")
        {
            mountProg = QStringLiteral("/sbin/mount_msdosfs");

            // Without -u/-g mount_msdosfs takes them from the mount point,
            // which silently depends on the chown of the mount point. Pass
            // them before the configured flags, so those can still override
            // them. The mask keeps coming from the mount point.
            args << QStringLiteral("-u") << QString::number(uid);

            if(const auto gid = primaryGid(uid))
                args << QStringLiteral("-g") << QString::number(*gid);

            args << BsdisksConfig::get().MountMsdosfsFlags.simplified().split(' ', Qt::SkipEmptyParts);
        }
        else if(filesystem == "ntfs")
        {
            // Resolved through PATH by QProcess like mount.exfat-fuse, so that
            // a missing ntfs-3g fails to start instead of running "".
            mountProg = QStringLiteral("ntfs-3g");

            // ntfs-3g enables allow_other (and more) on its own, via its
            // no_def_opts default, so we do not pass it here.
            args << QStringLiteral("-o") << fuseOwnerOpts(uid);
            // Passed on to FUSE. Not strictly needed without "permissions",
            // where the modes only come from the umask, but cheap.
            args << QStringLiteral("-o") << QStringLiteral("nosuid");
        }
        else if(filesystem == "cd9660")
        {
            mountProg = QStringLiteral("/sbin/mount_cd9660");

            // Rock Ridge can carry setuid binaries.
            args << QStringLiteral("-o") << QStringLiteral("nosuid");

            args << BsdisksConfig::get().MountCd9660Flags.simplified().split(' ', Qt::SkipEmptyParts);
        }
        else if(filesystem == "ext2fs")
        {
            mountProg = QStandardPaths::findExecutable("fuse-ext2");

            if (BsdisksConfig::get().PreferNativeExt2 || mountProg.isEmpty())
            {
                mountProg = QStringLiteral("/sbin/mount");
                args << QStringLiteral("-t") << QStringLiteral("ext2fs");
                args << QStringLiteral("-o") << QStringLiteral("async,nosuid");
            }
            else
            {
                // fuse-ext2 exposes the real inode modes, passes nosuid to FUSE
                args << QStringLiteral("-o") << (QStringLiteral("uid=") + QString::number(uid));
                args << QStringLiteral("-o") << QStringLiteral("allow_other");
                args << QStringLiteral("-o") << QStringLiteral("nosuid");
            }
        }
        else if(filesystem == "exfat")
        {
            mountProg = QStringLiteral("mount.exfat-fuse");

            // mount.exfat-fuse hardcodes allow_other,big_writes,default_permissions
            // before it parses -o, so we do not pass allow_other here.
            args << QStringLiteral("-o") << fuseOwnerOpts(uid);
        }
        else if(filesystem == "ufs")
        {
            args << QStringLiteral("-o") << QStringLiteral("nosuid,untrusted");
        }
        else if(filesystem != "zfs")
        {
            // Any other device-probed filesystem is mounted on-demand for an
            // unprivileged user just like the above, so default to nosuid.
            // zfs is handled below: it comes from an already-imported pool and
            // keeps its own setuid property.
            args << QStringLiteral("-o") << QStringLiteral("nosuid");
        }

        if(filesystem == "zfs")
        {
            mountProg = QStringLiteral("/sbin/zfs");

            args << QStringLiteral("mount") << mountPoint;
        }
        else
            // device() keeps the trailing NUL for its D-Bus byte-array
            // property; drop it for the argv, as the device() comparisons do.
            args << parentBlock()->device().chopped(1) << mountPoint;

        mount.setProgram(mountProg);
        mount.setArguments(args);

        qDebug() << "Mount: executing" << mountProg << args;

        mount.start();

        // A helper that fails to start leaves exitCode() at 0, as does one
        // that is still running or was killed by a signal, so do not trust the
        // exit code alone.
        if(!mount.waitForStarted(-1))
        {
            QString error = "Mount: cannot run " + mountProg + " to mount " + filesystem + ": " + mount.errorString();
            removeMountPoint(mountPoint);

            DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.Failed", error);
        }

        mount.waitForFinished(-1);

        if(mount.state() != QProcess::NotRunning || mount.exitStatus() != QProcess::NormalExit || mount.exitCode())
        {
            QString error = "Mount: failed with " + mount.readAllStandardError();
            removeMountPoint(mountPoint);

            DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.Failed", error);
        }

        QByteArray incomingMount = filesystem == "zfs"
            ? zfsMountpoint.toLocal8Bit() // For ZFS, this value contains the dataset name
            : mountPoint.toLocal8Bit();

        mountPoints << qMakePair(incomingMount, uid);

        context->sendReply(mountPoint);

        signalMountPointsChanged();
    });

    return QString();
}

void BlockFilesystem::unmountImplementation(QList<QPair<QByteArray, uid_t>>::iterator it, bool force, bool changed, std::shared_ptr<DBusSavedContext> context)
{
    if (it == mountPoints.end())
    {
        context->sendReply();
        unmounting = false;
        if (changed)
            signalMountPointsChanged();
        return;
    }

    QProcess* umount = new QProcess();

    QProcessEnvironment umountEnv;
    umountEnv.insert("LANG", QStringLiteral("C.UTF-8"));
    umountEnv.insert("LANGUAGE", QStringLiteral("C.UTF-8"));
    umount->setProcessEnvironment(umountEnv);

    QStringList args;
    if(force)
        args << QStringLiteral("-f");
    args << it->first;

    // TODO: handle timeouts
    QObject::connect(umount, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                     [this, umount, it, force, changed, context](int exitCode, QProcess::ExitStatus exitStatus)
    {
        if(exitCode == 0) {
            removeMountPoint(QString::fromLocal8Bit(it->first), /*checkIfEmpty = */ true);
            unmountImplementation(mountPoints.erase(it), force, true, context);
        } else {
            QString errorMessage = umount->readAllStandardError();
            QString udisksError = QStringLiteral("org.freedesktop.UDisks2.Error.Failed");

            if (errorMessage.contains("Device busy"))
                udisksError = QStringLiteral("org.freedesktop.UDisks2.Error.DeviceBusy");

            context->sendErrorReply(udisksError, errorMessage);
            unmounting = false;
            qDebug() << errorMessage;
            if (changed)
                signalMountPointsChanged();
        }
    });

    unmounting = true;
    umount->start(QStringLiteral("/sbin/umount"), args);
}

void BlockFilesystem::Unmount(const QVariantMap& options)
{
    auto context = parentBlock();

    if(mountPoints.empty()) {
        QString error = QStringLiteral("Unmount: requested filesystem is not mounted");
        qDebug() << error;
        DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.NotMounted", error);
    }

    auto uidReply = context->connection().interface()->serviceUid(context->message().service());
    if(!uidReply.isValid())
        DBUS_RETHROW_CONTEXT_VOID(uidReply);

    uid_t callerUid = uidReply.value();
    bool needAuthorization = std::any_of(mountPoints.begin(), mountPoints.end(), [callerUid](const auto& mountPair)
    {
        return callerUid != mountPair.second;
    });
    bool force = options["force"].toBool();

    if (needAuthorization)
    {
        ObjectManager::Instance().CheckAuth(QStringLiteral("org.freedesktop.udisks2.filesystem-unmount-others"), parentBlock(),
                        [this, force](auto result, auto context)
        {
            if (result != PolkitQt1::Authority::Result::Yes)
                DBUS_THROW_CONTEXT_VOID("org.freedesktop.UDisks2.Error.NotAuthorized", "Not authorized");

            BlockFilesystem::unmountImplementation(mountPoints.begin(), force, false, context);
        });
    }
    else
    {
        BlockFilesystem::unmountImplementation(mountPoints.begin(), force, false, std::make_shared<DBusSavedContext>(context));
    }
}

void BlockFilesystem::signalMountPointsChanged()
{
    // TODO: this probably need a less hacky fix
    // See https://foss.heptapod.net/bsdutils/bsdisks/-/issues/12
    auto mounts = mountPoints
        | views::transform([](const auto& pair) { return pair.first + '\0'; });
    auto mps = QByteArrayList(mounts.begin(), mounts.end());

    QVariantMap props;
    props.insert(QStringLiteral("MountPoints"), QVariant::fromValue(mps));

    QDBusMessage signal = QDBusMessage::createSignal(
                                parentBlock()->dbusPath.path(),
                                QStringLiteral("org.freedesktop.DBus.Properties"),
                                QStringLiteral("PropertiesChanged"));

    signal << QStringLiteral("org.freedesktop.UDisks2.Filesystem")
           << props
           << QStringList();
    QDBusConnection::systemBus().send(signal);
}

void BlockFilesystem::tryAddMountPoint(QString mountDevice, QString mountPoint)
{
    bool match = !mountDevice.toLocal8Bit().compare(parentBlock()->device().chopped(1));
    if(!match) {
        for(const auto& label : parentBlock()->labels)
        {
            match = !label.toLocal8Bit().compare(parentBlock()->device().chopped(1));
            if(match)
                break;
        }
    }

    if(match) {
        auto exists = [mountPoint](const auto& mountPair) { return mountPoint == mountPair.first; };
        if (ranges::any_of(mountPoints, exists))
            return;

        mountPoints << qMakePair(mountPoint.toLocal8Bit(), 0);

        signalMountPointsChanged();
    }
}

void BlockFilesystem::tryRemoveMountPoint(QString mountPoint)
{
    // ignore unmounting notifications if we are already
    // in the Unmount() call chain
    if (unmounting)
        return;

    for (const auto& mountPair : mountPoints)
    {
        QByteArray mp = mountPair.first;

        if(mp == mountPoint.toLocal8Bit()) {
            mountPoints.removeAll(mountPair);
            signalMountPointsChanged();
            break;
        }
    }
}

BlockFilesystem::~BlockFilesystem()
{
}

Block* BlockFilesystem::parentBlock()
{
    return qobject_cast<Block*>(parent());
}

BlockFilesystem::BlockFilesystem(Block* parent)
    : QObject(parent)
{
}
