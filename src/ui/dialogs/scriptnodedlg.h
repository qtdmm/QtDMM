// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>

#include "core/valueref.h"
#include "logic/scriptnode.h"
#include "ui/dialogs/nodeeditor.h"
#include "ui/sourcelist.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

/// The settings of a script node (ScriptNode): its name, its inputs (as a
/// formula's: devices, v1, v1.2 ...; one leads), the Python script that
/// computes it - one of the project's or one's own scripts, a new one from
/// a template, opened in the script editor -, the time limit of one
/// computation, a clock instead of the leading input, and, for a script
/// that came with a project, whether it is trusted and may switch outputs.
class QRadioButton;
class ScriptNodeEditor : public NodeEditor
{
  Q_OBJECT
public:
  /// A script to choose: shown as @p name, stored as @p path.
  struct Script
  {
    QString name;
    QString path;
  };
  /// What the editor asks of QtDMM: the scripts, a new one, opening one,
  /// and the trust and output permission of one (ScriptLibrary).
  struct Host
  {
    std::function<QList<Script>()> scripts;
    /// A new script of blocks or from a template, its name asked
    /// (suggested: @p nodeName); empty when cancelled.
    std::function<QString(QWidget *parent, const QString &nodeName)> create;
    /// Opens @p path in the script editor; false when it opens only once
    /// this dialog is closed (a modal dialog takes all input until then).
    std::function<bool(const QString &path)> edit;
    std::function<bool(const QString &path)> isTrusted;
    std::function<void(const QString &path)> trust;
    /// Trusted once, changed outside QtDMM since.
    std::function<bool(const QString &path)> wasTrusted;
    std::function<bool(const QString &path)> mayUseOutputs;
    std::function<void(const QString &path, bool on)> setMayUseOutputs;
  };

  explicit ScriptNodeEditor(QWidget *parent = nullptr);

  void        setHost(Host host);
  /// The devices to take as inputs.
  void        setChoices(const QList<SourceList::Source> &choices);
  /// Whether these inputs would close a loop (editing a node others take).
  void        setLoopCheck(std::function<bool(const QList<ValueRef> &inputs)> makesLoop);
  /// Fills in @p name and @p node.
  void        load(const QString &name, const ScriptNode &node);
  QString     name() const override;
  std::unique_ptr<ScriptNode> node() const;
  std::unique_ptr<LogicNode> logicNode() const override;
  QString     model() const override { return QStringLiteral("QtDMM Script"); }

  /// The script chosen, as stored (empty: none).
  QString     script() const;
  /// The scripts anew from the host, @p select chosen.
  void        refillScripts(const QString &select);

private:
  void        validate();
  void        updateTrust();
  void        editScript(const QString &path);
  /// The script or, of blocks, their x.blocks.json is there.
  static bool scriptThere(const QString &path);
  QList<ValueRef> inputs() const;

  Host            m_host;
  QLineEdit      *m_name;
  SourceList     *m_sources;
  QComboBox      *m_script;
  QPushButton    *m_new;
  QPushButton    *m_edit;
  QCheckBox      *m_trusted;
  QCheckBox      *m_outputs;
  QDoubleSpinBox *m_timeout;
  QRadioButton   *m_eachReading;
  QRadioButton   *m_onClock;
  QDoubleSpinBox *m_period;
  QDoubleSpinBox *m_maxAge;
  QLabel         *m_outputsShown;
  QLabel         *m_scriptHint;
  QLabel         *m_status;
  std::function<bool(const QList<ValueRef> &)> m_makesLoop;
  QList<LogicNode::Output> m_announced;   ///< as loaded: the script tells them when it runs
  bool            m_on = true;
  bool            m_updating = false;
  bool            m_needsTrust = false;
  bool            m_changedOutside = false;
  bool            m_existing = false;         ///< a node set up before, not a new one   ///< trusted once, changed since   ///< a project's script not trusted yet
};

/// ScriptNodeEditor in a dialog of its own.
class ScriptNodeDlg : public NodeDlg
{
  Q_OBJECT
public:
  explicit ScriptNodeDlg(QWidget *parent = nullptr);
  ScriptNodeEditor *scriptEditor() const;
};
