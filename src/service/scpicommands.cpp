// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scpicommands.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace
{
/// One node of a typed header ("MEAS", "volt", "OUTP1") against one of the
/// command ("MEASure"): the short form or the long one, any case, a channel
/// number on the typed one left out.
bool nodeMatches(const QString &node, QString typed)
{
  while (!typed.isEmpty() && typed.back().isDigit())
    typed.chop(1);
  if (typed.compare(node, Qt::CaseInsensitive) == 0)
    return true;
  QString shortForm;
  for (const QChar c : node)
    if (!c.isLower())
      shortForm += c;
  return typed.compare(shortForm, Qt::CaseInsensitive) == 0;
}
}   // namespace

void ScpiCommands::load(const QString &userFile, QStringList *errors)
{
  m_sets.clear();
  QStringList files;
  for (const QString &name : QDir(QStringLiteral(":/scpi")).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Name))
    files << QStringLiteral(":/scpi/") + name;
  // the user's own ones first: they come before the shipped ones of a model
  if (!userFile.isEmpty() && QFile::exists(userFile))
    files.prepend(userFile);
  for (const QString &path : files)
  {
    QFile file(path);
    QString error;
    if (!file.open(QIODevice::ReadOnly))
      error = file.errorString();
    else
      add(file.readAll(), &error);
    if (!error.isEmpty() && errors)
      errors->append(QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(path), error));
  }
}

bool ScpiCommands::add(const QByteArray &json, QString *error)
{
  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
  if (doc.isNull() || !doc.object().value(QStringLiteral("sets")).isArray())
  {
    if (error)
      *error = doc.isNull() ? parseError.errorString() : QStringLiteral("no \"sets\" in it");
    return false;
  }
  for (const QJsonValue &setValue : doc.object().value(QStringLiteral("sets")).toArray())
  {
    const QJsonObject setObject = setValue.toObject();
    Set set;
    for (const QJsonValue &model : setObject.value(QStringLiteral("models")).toArray())
      set.models << model.toString().trimmed();
    for (const QJsonValue &commandValue : setObject.value(QStringLiteral("commands")).toArray())
    {
      const QJsonObject o = commandValue.toObject();
      const QString command = o.value(QStringLiteral("command")).toString().trimmed();
      if (!command.isEmpty())
        set.commands.append({ command, o.value(QStringLiteral("usage")).toString().trimmed() });
    }
    m_sets.append(set);
  }
  return true;
}

QString ScpiCommands::modelKey(const QString &idn)
{
  const QStringList fields = idn.split(',');
  if (fields.size() < 2)
    return idn.trimmed();
  return fields.at(0).trimmed() + ',' + fields.at(1).trimmed();
}

QList<ScpiCommands::Command> ScpiCommands::commandsFor(const QString &key) const
{
  QList<Command> own;
  QList<Command> common;
  QSet<QString> seen;
  for (const Set &set : m_sets)
  {
    bool forModel = false;
    for (const QString &model : set.models)
      forModel = forModel || (!key.isEmpty() && key.startsWith(model, Qt::CaseInsensitive));
    if (!forModel && !set.models.isEmpty())
      continue;
    for (const Command &command : set.commands)
    {
      const QString id = command.command.toUpper();
      if (seen.contains(id))
        continue;
      seen.insert(id);
      (forModel ? own : common).append(command);
    }
  }
  return own + common;
}

bool ScpiCommands::matches(const QString &command, const QString &header)
{
  QString typed = header.trimmed();
  if (typed.startsWith(':'))
    typed.remove(0, 1);
  const bool typedQuery = typed.endsWith('?');
  const bool commandQuery = command.endsWith('?');
  if (typedQuery != commandQuery)
    return false;
  if (typedQuery)
    typed.chop(1);
  const QStringList commandNodes = command.left(command.size() - (commandQuery ? 1 : 0)).split(':');
  const QStringList typedNodes = typed.split(':');
  if (commandNodes.size() != typedNodes.size())
    return false;
  for (qsizetype i = 0; i < commandNodes.size(); ++i)
    if (!nodeMatches(commandNodes.at(i), typedNodes.at(i)))
      return false;
  return true;
}

const ScpiCommands::Command *ScpiCommands::find(const QList<Command> &commands, const QString &line)
{
  // the line's last command: "VOLT 5;:OUTP ON" is about OUTP
  QString last = line.section(';', -1).trimmed();
  const QString header = last.section(' ', 0, 0);
  if (header.isEmpty())
    return nullptr;
  for (const Command &command : commands)
    if (matches(command.command, header))
      return &command;
  return nullptr;
}
