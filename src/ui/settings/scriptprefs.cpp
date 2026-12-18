// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/scriptprefs.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

#include "core/settings.h"
#include "service/scriptrunner.h"
#include "automation/ui/codeedit.h"
#include "automation/ui/pythonhighlighter.h"

namespace
{
const QString kInterpreterKey = QStringLiteral("Scripts/interpreter");
constexpr int kDefaultMargin = 100;

/// The system's fixed-width font as the font list names it.
QFontInfo systemFont()
{
  return QFontInfo(EditorOptions().font());
}
}

ScriptPrefs::ScriptPrefs(QWidget *parent) : SettingsPage(parent)
{
  m_label = tr("Scripts");
  m_description = tr("The script editor and the Python that runs the scripts.");
  m_iconName = "text-x-python";

  QFormLayout *form = createForm();
  addSection(form, tr("Font"));
  m_font = new QFontComboBox(this);
  m_font->setObjectName("ui_editorFont");
  m_font->setFontFilters(QFontComboBox::MonospacedFonts);
  m_font->setToolTip(tr("For the text and the output below it"));
  auto *fontLabel = new QLabel(tr("Fon&t:"), this);
  fontLabel->setBuddy(m_font);
  form->addRow(fontLabel, m_font);
  m_size = new QSpinBox(this);
  m_size->setObjectName("ui_editorFontSize");
  m_size->setRange(5, 48);
  m_size->setSuffix(" pt");
  auto *sizeLabel = new QLabel(tr("Si&ze:"), this);
  sizeLabel->setBuddy(m_size);
  form->addRow(sizeLabel, m_size);

  addSection(form, tr("Display"));
  const auto addCheck = [this, form](const QString &text, const char *name)
  {
    auto *box = new QCheckBox(text, this);
    box->setObjectName(name);
    form->addRow(QString(), box);
    connect(box, &QCheckBox::toggled, this, &ScriptPrefs::updatePreview);
    return box;
  };
  m_lineNumbers = addCheck(tr("&Line numbers"), "ui_editorLineNumbers");
  m_currentLine = addCheck(tr("&Mark the current line"), "ui_editorCurrentLine");
  m_wrap = addCheck(tr("&Wrap long lines"), "ui_editorWrap");
  m_whitespace = addCheck(tr("Show &blanks"), "ui_editorWhitespace");
  m_margin = new QCheckBox(tr("Line at col&umn"), this);
  m_margin->setObjectName("ui_editorMargin");
  m_margin->setToolTip(tr("A thin line that shows how long a line should get at most"));
  m_marginColumn = new QSpinBox(this);
  m_marginColumn->setObjectName("ui_editorMarginColumn");
  m_marginColumn->setRange(20, 200);
  m_marginColumn->setValue(kDefaultMargin);
  m_marginColumn->setEnabled(false);
  form->addRow(QString(), row({ m_margin, m_marginColumn }));
  m_preview = new CodeEdit(this);
  m_preview->setReadOnly(true);
  m_preview->setFocusPolicy(Qt::NoFocus);
  m_preview->setPlainText("# 12.3 V\n"
                          "import qtdmm\n\n"
                          "with qtdmm.connect() as qd:\n"
                          "    print(qd.identify())\n");
  m_preview->setMinimumWidth(m_preview->fontMetrics().horizontalAdvance('x') * 60);
  m_preview->setFixedHeight(m_preview->fontMetrics().lineSpacing() * 8);
  m_highlighter = new PythonHighlighter(m_preview->document());
  updateColours();
  form->addRow(tr("Preview:"), m_preview);

  addSection(form, tr("Saving"));
  m_trim = new QCheckBox(tr("Remove blanks at line &ends"), this);
  m_trim->setObjectName("ui_editorTrim");
  form->addRow(QString(), m_trim);

  addSection(form, tr("Python"));
  m_interpreter = new QLineEdit(this);
  m_interpreter->setObjectName("ui_interpreter");
  m_interpreter->setMinimumWidth(m_interpreter->fontMetrics().horizontalAdvance('x') * 45);
  const QStringList found = ScriptRunner::defaultInterpreter();
  m_interpreter->setPlaceholderText(found.isEmpty() ? tr("none found") : QDir::toNativeSeparators(found.join(' ')));
  m_interpreter->setToolTip(tr("The Python that runs the scripts, e.g. the python of a venv with numpy or PyVISA. "
                               "Empty: the one found. A path with blanks in quotes."));
  auto *choose = new QPushButton(tr("C&hoose..."), this);
  connect(choose, &QPushButton::clicked, this, &ScriptPrefs::chooseInterpreter);
  auto *interpreterLabel = new QLabel(tr("&Interpreter:"), this);
  interpreterLabel->setBuddy(m_interpreter);
  form->addRow(interpreterLabel, row({ m_interpreter, choose }));

  connect(m_font, &QFontComboBox::currentFontChanged, this, &ScriptPrefs::updatePreview);
  connect(m_size, &QSpinBox::valueChanged, this, &ScriptPrefs::updatePreview);
  connect(m_margin, &QCheckBox::toggled, this, [this](bool on)
  {
    m_marginColumn->setEnabled(on);
    updatePreview();
  });
  connect(m_marginColumn, &QSpinBox::valueChanged, this, &ScriptPrefs::updatePreview);
  setOptions({});
}

EditorOptions ScriptPrefs::options() const
{
  // the system's font stays "the system's": it follows when that changes
  const QFontInfo system = systemFont();
  EditorOptions o;
  if (const QString family = m_font->currentFont().family(); family != system.family())
    o.family = family;
  if (m_size->value() != qRound(system.pointSizeF()))
    o.size = m_size->value();
  o.lineNumbers = m_lineNumbers->isChecked();
  o.currentLine = m_currentLine->isChecked();
  o.wrap = m_wrap->isChecked();
  o.whitespace = m_whitespace->isChecked();
  o.margin = m_margin->isChecked() ? m_marginColumn->value() : 0;
  o.trim = m_trim->isChecked();
  return o;
}

void ScriptPrefs::setOptions(const EditorOptions &options)
{
  const QFontInfo system = systemFont();
  m_font->setCurrentFont(QFont(options.family.isEmpty() ? system.family() : options.family));
  m_size->setValue(options.size > 0 ? options.size : qRound(system.pointSizeF()));
  m_lineNumbers->setChecked(options.lineNumbers);
  m_currentLine->setChecked(options.currentLine);
  m_wrap->setChecked(options.wrap);
  m_whitespace->setChecked(options.whitespace);
  m_margin->setChecked(options.margin > 0);
  m_marginColumn->setValue(options.margin > 0 ? options.margin : kDefaultMargin);
  m_trim->setChecked(options.trim);
  updatePreview();
}

void ScriptPrefs::updatePreview()
{
  options().applyTo(m_preview);
}

void ScriptPrefs::updateViewOptions()
{
  const EditorOptions stored = EditorOptions::load(m_cfg);
  m_wrap->setChecked(stored.wrap);
  m_whitespace->setChecked(stored.whitespace);
}

void ScriptPrefs::updateColours()
{
  m_highlighter->setDark(palette().color(QPalette::Base).lightness() < 128);
}

void ScriptPrefs::changeEvent(QEvent *event)
{
  SettingsPage::changeEvent(event);
  // the window design comes after the page is made, and may change
  if (event->type() == QEvent::PaletteChange && m_highlighter)
    updateColours();
}

void ScriptPrefs::chooseInterpreter()
{
  const QString path = QFileDialog::getOpenFileName(this, tr("Python interpreter"));
  if (!path.isEmpty())
    m_interpreter->setText(path.contains(' ') ? '"' + path + '"' : path);
}

void ScriptPrefs::defaultsSLOT()
{
  setOptions(EditorOptions::load(m_cfg));
  m_interpreter->setText(m_cfg->getString(kInterpreterKey));
}

void ScriptPrefs::factoryDefaultsSLOT()
{
  setOptions({});
  m_interpreter->clear();
}

void ScriptPrefs::applySLOT()
{
  options().store(m_cfg);
  m_cfg->setString(kInterpreterKey, m_interpreter->text().trimmed());
}
