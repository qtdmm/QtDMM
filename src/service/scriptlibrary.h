// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

class Settings;

/// Where the scripts are and what this QtDMM knows about each: the project's
/// (its folder scripts/), one's own (scripts/ in the configuration folder)
/// and the examples that come with the package (read only).
///
/// A script that came with a project was written by someone else, maybe:
/// it runs only once trusted, by its contents (SHA-256), so a changed one
/// asks again. Whether a script may switch outputs and its arguments are
/// kept by its path. All of it in the settings (Scripts/state, JSON).
class ScriptLibrary
{
public:
  enum Origin { Project, Own, Example };
  struct Entry
  {
    QString path;
    QString name;   ///< the file name without .py
    Origin  origin;
    /// A script of blocks: its .blocks.json; @p path is then the x.py
    /// written from it when it runs (perhaps not there yet).
    QString blocks = {};
  };

  explicit ScriptLibrary(Settings *settings);

  /// The scripts folder of @p project (scripts/, or the project itself
  /// while files are not sorted by kind); empty for none.
  static QString projectDir(const QString &project);
  /// One's own: scripts/ in @p configDir.
  static QString ownDir(const QString &configDir);
  /// The examples of the package that comes with QtDMM; empty without it.
  static QString examplesDir();
  /// The .py files of the three, each sorted by name.
  static QList<Entry> list(const QString &project, const QString &configDir);

  /// Whether @p entry may run without asking: one's own and the examples
  /// always, a project's once trusted as it is now.
  bool        isTrusted(const Entry &entry) const;
  void        trust(const QString &path);
  /// Trusted once, in another form: changed outside QtDMM since.
  bool        wasTrusted(const QString &path) const;
  /// A decision about outputs was made for @p path (asked once).
  bool        outputsDecided(const QString &path) const;
  bool        mayUseOutputs(const QString &path) const;
  void        setMayUseOutputs(const QString &path, bool allowed);
  /// A button on the toolbar Scripts.
  bool        onToolbar(const QString &path) const;
  void        setOnToolbar(const QString &path, bool on);
  /// Its key ("Ctrl+Alt+1", portable text), empty for none.
  QString     shortcut(const QString &path) const;
  void        setShortcut(const QString &path, const QString &key);
  /// The form's last values (dest -> text) and whether it runs with them
  /// without showing the form.
  QMap<QString, QString> formValues(const QString &path) const;
  void        setFormValues(const QString &path, const QMap<QString, QString> &values);
  bool        skipForm(const QString &path) const;
  void        setSkipForm(const QString &path, bool skip);
  QStringList arguments(const QString &path) const;
  void        setArguments(const QString &path, const QStringList &arguments);
  /// Drops what is kept for @p path (toolbar, key, arguments ...): the file went.
  void        forget(const QString &path);

  /// The contents' SHA-256 in hex; empty when it cannot be read.
  static QString hashOf(const QString &path);
  /// The first line of the script's docstring up to a ':' or '.' ("Bode
  /// plot (magnitude) of a filter"); empty when it has none.
  static QString titleOf(const QString &path);

  /// The line before the code of an x.py written from blocks: the hash of
  /// @p code, so a changed file is known (see isGeneratedFromBlocks()).
  static QString blocksHashLine(const QString &code);
  /// @p path was written from blocks and nobody changed it since.
  static bool isGeneratedFromBlocks(const QString &path);

private:
  QVariantMap state() const;
  void        setState(const QVariantMap &state);
  QVariantMap entryOf(const QString &path) const;
  void        setEntry(const QString &path, const QVariantMap &entry);

  Settings   *m_settings;
};
