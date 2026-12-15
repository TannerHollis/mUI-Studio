#include "core/Toolchain.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

namespace {

Toolchain::Kind kindOf(const QString &path)
{
    const QString name = QFileInfo(path).completeBaseName().toLower();
    return name == QLatin1String("cl") ? Toolchain::Kind::Msvc : Toolchain::Kind::Gcc;
}

// For cl.exe in <VS>\VC\Tools\MSVC\<version>\bin\Host<arch>\<arch>, the script that sets up the environment.
QString vcvarsNear(const QString &clPath)
{
    QDir d(QFileInfo(clPath).absolutePath());
    for (int i = 0; i < 8 && d.cdUp(); ++i) {
        const QString script = d.filePath(QStringLiteral("VC/Auxiliary/Build/vcvars64.bat"));
        if (QFileInfo::exists(script)) return QDir::toNativeSeparators(script);
    }
    return {};
}

Toolchain fromPath(const QString &path, const QString &source)
{
    Toolchain t;
    t.compiler = path;
    t.kind = kindOf(path);
    if (t.kind == Toolchain::Kind::Msvc && qEnvironmentVariableIsEmpty("INCLUDE")) t.vcvars = vcvarsNear(path);
    t.description = QStringLiteral("%1 (%2)").arg(QDir::toNativeSeparators(path), source);
    return t;
}

QString vswhereInstall()
{
    const QString programFiles = qEnvironmentVariable("ProgramFiles(x86)");
    const QString vswhere = programFiles + QStringLiteral("/Microsoft Visual Studio/Installer/vswhere.exe");
    if (programFiles.isEmpty() || !QFileInfo::exists(vswhere)) return {};
    QProcess p;
    p.start(vswhere, { QStringLiteral("-latest"), QStringLiteral("-products"), QStringLiteral("*"), QStringLiteral("-requires"),
                       QStringLiteral("Microsoft.VisualStudio.Component.VC.Tools.x86.x64"), QStringLiteral("-property"),
                       QStringLiteral("installationPath") });
    if (!p.waitForFinished(15000) || p.exitCode() != 0) return {};
    return QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
}

}  // namespace

QString Toolchain::configuredPath() { return QSettings().value(QStringLiteral("deviceCheck/compiler")).toString(); }

void Toolchain::setConfiguredPath(const QString &path)
{
    QSettings s;
    if (path.isEmpty()) s.remove(QStringLiteral("deviceCheck/compiler"));
    else s.setValue(QStringLiteral("deviceCheck/compiler"), path);
}

Toolchain Toolchain::find(const QString &configured)
{
    const QString setting = configured.isEmpty() ? configuredPath() : configured;
    QString why;
    if (!setting.isEmpty()) {
        if (QFileInfo(setting).isFile()) return fromPath(setting, QObject::tr("from the setting"));
        why = QObject::tr("The compiler in the setting, %1, doesn't exist. ").arg(QDir::toNativeSeparators(setting));
    }
    const QString cc = qEnvironmentVariable("CC");
    if (!cc.isEmpty()) {
        const QString found = QFileInfo(cc).isAbsolute() ? cc : QStandardPaths::findExecutable(cc);
        if (!found.isEmpty() && QFileInfo(found).isFile()) return fromPath(found, QObject::tr("from the CC variable"));
    }
    for (const char *name : { "cl", "gcc", "clang", "cc" }) {
        const QString found = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (found.isEmpty()) continue;
        if (QLatin1String(name) == QLatin1String("cl") && qEnvironmentVariableIsEmpty("INCLUDE")) continue;     // not set up
        return fromPath(found, QObject::tr("on the PATH"));
    }
    const QString install = vswhereInstall();
    if (!install.isEmpty()) {
        const QString script = QDir(install).filePath(QStringLiteral("VC/Auxiliary/Build/vcvars64.bat"));
        if (QFileInfo::exists(script)) {
            Toolchain t;
            t.kind = Kind::Msvc;
            t.compiler = QStringLiteral("cl");
            t.vcvars = QDir::toNativeSeparators(script);
            t.description = QObject::tr("Visual Studio at %1 (found with vswhere)").arg(QDir::toNativeSeparators(install));
            return t;
        }
    }
    Toolchain none;
    none.problem = why + QObject::tr("Studio didn't find a C compiler, and “Check against device” needs one to build your exported code. "
                                     "Install Visual Studio with the C++ workload, or MinGW or Clang, and then either put it on the PATH or "
                                     "choose it in Project Properties, on the Output tab, under “C compiler”. You can also set the CC "
                                     "environment variable. Nothing else in Studio needs a compiler.");
    return none;
}
