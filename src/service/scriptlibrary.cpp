// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptlibrary.h"

#include "core/projectfolder.h"
#include "core/settings.h"
#include "service/scriptrunner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
const QString kStateKey = QStringLiteral("Scripts/state");
const QString kTrustedKey = QStringLiteral("trusted");   // in the state: hashes
const QString kBlocksSuffix = QStringLiteral(".blocks.json");
const QString kGeneratedHash = QStringLiteral("# qtdmm-blocks-sha256: ");

QString sha256(const QString &text)
{
  return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QList<ScriptLibrary::Entry> scriptsIn(const QString &dir, ScriptLibrary::Origin origin)
{
  QList<ScriptLibrary::Entry> out;
  if (dir.isEmpty())
    return out;
  // blocks once, by their name: the x.py written from them is theirs; an
  // x.py changed by hand is a script of its own
  const QFileInfoList files = QDir(dir).entryInfoList({ "*.py", "*" + kBlocksSuffix }, QDir::Files | QDir::Readable,
                                                     QDir::Name | QDir::IgnoreCase);
  QSet<QString> ofBlocks;
  for (const QFileInfo &fi : files)
    if (fi.fileName().endsWith(kBlocksSuffix, Qt::CaseInsensitive))
    {
      const QString py = fi.absoluteFilePath().chopped(int(kBlocksSuffix.size())) + ".py";
      if (ScriptLibrary::isGeneratedFromBlocks(py))
        ofBlocks << py;
    }
  for (const QFileInfo &fi : files)
  {
    const QString abs = fi.absoluteFilePath();
    if (abs.endsWith(kBlocksSuffix, Qt::CaseInsensitive))
    {
      const QString base = abs.chopped(int(kBlocksSuffix.size()));
      out << ScriptLibrary::Entry{ base + ".py", QFileInfo(base).fileName(), origin, abs };
    }
    else if (!ofBlocks.contains(abs))
      out << ScriptLibrary::Entry{ abs, fi.completeBaseName(), origin };
  }
  return out;
}
}

ScriptLibrary::ScriptLibrary(Settings *settings) : m_settings(settings) {}

QString ScriptLibrary::projectDir(const QString &project)
{
  if (project.isEmpty())
    return {};
  return ProjectFolder::byType() ? QDir(project).filePath(ProjectFolder::folderName(ProjectFolder::Scripts)) : project;
}

QString ScriptLibrary::ownDir(const QString &configDir)
{
  return configDir.isEmpty() ? QString() : QDir(configDir).filePath("scripts");
}

QString ScriptLibrary::examplesDir()
{
  const QString package = ScriptRunner::packageDir();
  return package.isEmpty() ? QString() : QDir(package).filePath("examples");
}

QList<ScriptLibrary::Entry> ScriptLibrary::list(const QString &project, const QString &configDir)
{
  return scriptsIn(projectDir(project), Project) + scriptsIn(ownDir(configDir), Own)
         + scriptsIn(examplesDir(), Example);
}

QString ScriptLibrary::blocksHashLine(const QString &code)
{
  return kGeneratedHash + sha256(code);
}

bool ScriptLibrary::isGeneratedFromBlocks(const QString &path)
{
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return false;
  const QString text = QString::fromUtf8(f.readAll());
  const qsizetype at = text.indexOf(kGeneratedHash);
  const qsizetype end = at < 0 ? -1 : text.indexOf('\n', at);
  if (end < 0)
    return false;
  return text.mid(at, end - at) == blocksHashLine(text.mid(end + 1));
}

QString ScriptLibrary::hashOf(const QString &path)
{
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&f))
    return {};
  return QString::fromLatin1(hash.result().toHex());
}

QString ScriptLibrary::titleOf(const QString &path)
{
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  // the docstring comes after the comments at the top
  static const QRegularExpression doc(R"(^(?:\s*#[^\n]*\n|\s*\n)*\s*(?:"""|\'\'\')\s*([^\n]*))");
  const QRegularExpressionMatch m = doc.match(QString::fromUtf8(f.read(4096)));
  if (!m.hasMatch())
    return {};
  QString line = m.captured(1);
  for (const QString &end : { QStringLiteral(":"), QStringLiteral(". "), QStringLiteral("\"\"\""), QStringLiteral("\'\'\'") })
    if (const qsizetype at = line.indexOf(end); at > 0)
      line.truncate(at);
  if (line.endsWith('.'))
    line.chop(1);
  return line.trimmed();
}

QVariantMap ScriptLibrary::state() const
{
  return QJsonDocument::fromJson(m_settings->getString(kStateKey).toUtf8()).object().toVariantMap();
}

void ScriptLibrary::setState(const QVariantMap &state)
{
  m_settings->setString(kStateKey, QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(state)).toJson(QJsonDocument::Compact)));
  m_settings->save();   // set only stages it; a decision holds at once
}

QVariantMap ScriptLibrary::entryOf(const QString &path) const
{
  return state().value("scripts").toMap().value(QFileInfo(path).absoluteFilePath()).toMap();
}

void ScriptLibrary::setEntry(const QString &path, const QVariantMap &entry)
{
  QVariantMap s = state();
  QVariantMap scripts = s.value("scripts").toMap();
  scripts.insert(QFileInfo(path).absoluteFilePath(), entry);
  s.insert("scripts", scripts);
  setState(s);
}

void ScriptLibrary::forget(const QString &path)
{
  QVariantMap s = state();
  QVariantMap scripts = s.value("scripts").toMap();
  if (scripts.remove(QFileInfo(path).absoluteFilePath()) == 0)
    return;
  s.insert("scripts", scripts);
  setState(s);
}

// a script of blocks whose x.py is not written yet: trusted as its blocks
static QString trustedFile(const QString &path, const QString &blocks = QString())
{
  if (QFileInfo::exists(path) || !path.endsWith(QLatin1String(".py")))
    return path;
  const QString b = blocks.isEmpty() ? path.chopped(3) + QStringLiteral(".blocks.json") : blocks;
  return QFileInfo::exists(b) ? b : path;
}

bool ScriptLibrary::isTrusted(const Entry &entry) const
{
  if (entry.origin != Project)
    return true;
  const QString hash = hashOf(trustedFile(entry.path, entry.blocks));
  return !hash.isEmpty() && state().value(kTrustedKey).toStringList().contains(hash);
}

void ScriptLibrary::trust(const QString &path)
{
  const QString file = trustedFile(path);
  const QString hash = hashOf(file);
  if (hash.isEmpty())
    return;
  QVariantMap s = state();
  QStringList trusted = s.value(kTrustedKey).toStringList();
  if (!trusted.contains(hash))
    trusted << hash;
  s.insert(kTrustedKey, trusted);
  setState(s);
  // remembered: changed later outside QtDMM, it is said so (R3-1)
  QVariantMap e = entryOf(file);
  if (!e.value("trusted").toBool())
  {
    e.insert("trusted", true);
    setEntry(file, e);
  }
}

bool ScriptLibrary::wasTrusted(const QString &path) const
{
  return entryOf(trustedFile(path)).value("trusted").toBool();
}

bool ScriptLibrary::outputsDecided(const QString &path) const
{
  return entryOf(path).contains("outputs");
}

bool ScriptLibrary::mayUseOutputs(const QString &path) const
{
  return entryOf(path).value("outputs").toBool();
}

void ScriptLibrary::setMayUseOutputs(const QString &path, bool allowed)
{
  QVariantMap e = entryOf(path);
  e.insert("outputs", allowed);
  setEntry(path, e);
}

QStringList ScriptLibrary::arguments(const QString &path) const
{
  return entryOf(path).value("arguments").toStringList();
}

void ScriptLibrary::setArguments(const QString &path, const QStringList &arguments)
{
  QVariantMap e = entryOf(path);
  e.insert("arguments", arguments);
  setEntry(path, e);
}

bool ScriptLibrary::onToolbar(const QString &path) const
{
  return entryOf(path).value("toolbar").toBool();
}

void ScriptLibrary::setOnToolbar(const QString &path, bool on)
{
  QVariantMap e = entryOf(path);
  e.insert("toolbar", on);
  setEntry(path, e);
}

QString ScriptLibrary::shortcut(const QString &path) const
{
  return entryOf(path).value("key").toString();
}

void ScriptLibrary::setShortcut(const QString &path, const QString &key)
{
  QVariantMap e = entryOf(path);
  e.insert("key", key);
  setEntry(path, e);
}

QMap<QString, QString> ScriptLibrary::formValues(const QString &path) const
{
  QMap<QString, QString> out;
  const QVariantMap m = entryOf(path).value("form").toMap();
  for (auto it = m.cbegin(); it != m.cend(); ++it)
    out.insert(it.key(), it.value().toString());
  return out;
}

void ScriptLibrary::setFormValues(const QString &path, const QMap<QString, QString> &values)
{
  QVariantMap m;
  for (auto it = values.cbegin(); it != values.cend(); ++it)
    m.insert(it.key(), it.value());
  QVariantMap e = entryOf(path);
  e.insert("form", m);
  setEntry(path, e);
}

bool ScriptLibrary::skipForm(const QString &path) const
{
  return entryOf(path).value("skipForm").toBool();
}

void ScriptLibrary::setSkipForm(const QString &path, bool skip)
{
  QVariantMap e = entryOf(path);
  e.insert("skipForm", skip);
  setEntry(path, e);
}
