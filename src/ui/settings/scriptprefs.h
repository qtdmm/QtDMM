// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/editoroptions.h"
#include "ui/settings/settingspage.h"

class PythonHighlighter;
class CodeEdit;
class QCheckBox;
class QFontComboBox;
class QLineEdit;
class QSpinBox;

/// Settings page "Scripts": the script editor's font and look, with a
/// preview, and the Python that runs the scripts. Keys Scripts/editor-*
/// (EditorOptions) and Scripts/interpreter.
class ScriptPrefs : public SettingsPage
{
  Q_OBJECT

public:
  ScriptPrefs(QWidget *parent = nullptr);

  /// What the page shows now.
  EditorOptions options() const;
  /// The options the editor's View menu changed: the page takes them, so OK
  /// does not bring the old ones back.
  void updateViewOptions();

protected:
  void changeEvent(QEvent *event) override;

public Q_SLOTS:
  void defaultsSLOT() override;
  void factoryDefaultsSLOT() override;
  void applySLOT() override;

private:
  void setOptions(const EditorOptions &options);
  void updatePreview();
  /// The preview's colours for a light or dark background.
  void updateColours();
  void chooseInterpreter();

  QFontComboBox *m_font;
  QSpinBox *m_size;
  QCheckBox *m_lineNumbers;
  QCheckBox *m_currentLine;
  QCheckBox *m_wrap;
  QCheckBox *m_whitespace;
  QCheckBox *m_margin;
  QSpinBox *m_marginColumn;
  QCheckBox *m_trim;
  CodeEdit *m_preview;
  PythonHighlighter *m_highlighter = nullptr;
  QLineEdit *m_interpreter;
};
