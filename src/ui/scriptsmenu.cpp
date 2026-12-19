// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scriptsmenu.h"

#include "logic/scriptnode.h"

#include "automation/core/blockmodel.h"
#include "automation/ui/newscriptdlg.h"

#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/settings.h"
#include "service/scriptrunner.h"
#include "service/scriptservice.h"
#include "ui/plaintext.h"
#include "ui/scriptargsdialog.h"
#include "ui/scriptconsole.h"
#include "ui/scripteditor.h"

#include <QPointer>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>

namespace
{
const QString kInterpreterKey = QStringLiteral("Scripts/interpreter");

void openInEditor(const QString &path)
{
  ScriptEditor::openExternally(path);
}

/// @p args as one line again, those with a space in quotes
QString quoted(QStringList args)
{
  static const QRegularExpression spaced("^(.*\\s.*)$");
  return args.replaceInStrings(spaced, "\"\\1\"").join(' ');
}
}

ScriptsMenu::ScriptsMenu(ScriptService *service, Settings *settings, std::function<QString()> project, QWidget *parent)
  : QMenu(parent)
  , m_service(service)
  , m_settings(settings)
  , m_project(std::move(project))
  , m_library(settings)
  , m_console(new ScriptConsole(parent))
  , m_editor(new ScriptEditor(
      settings, [this](const QString &path, std::function<void(ScriptRunner *)> started)
      { run(entryFor(path), false, std::move(started)); },
      [this] { return m_service->deviceNames(); }, parent))
{
  // changed in the editor: trusted as before. A stranger's script stays one
  // after a word changed in it: its first run asks (R25-04)
  connect(m_editor, &ScriptEditor::saving, this,
          [this](const QString &path) { m_savingTrusted = QFileInfo::exists(path) && m_library.isTrusted(entryFor(path)); });
  connect(m_editor, &ScriptEditor::saved, this, [this](const QString &path)
  {
    if (std::exchange(m_savingTrusted, false))
      m_library.trust(path);
  });
  // F5 on blocks: their Python is trusted as the blocks are (own ones
  // always, a project's once trusted, their changes here keep it)
  connect(m_editor, &ScriptEditor::generated, this, [this](const QString &blocks, const QString &python)
  {
    if (m_library.isTrusted(entryFor(blocks)))
      m_library.trust(python);
    Q_EMIT scriptsChanged(QFileInfo(python).absolutePath());
  });
  connect(m_editor, &ScriptEditor::newRequested, this, [this] { newScript(m_editor); });
  connect(m_editor, &ScriptEditor::settingsRequested, this, &ScriptsMenu::settingsRequested);
  m_editor->setFolder([this] { return targetDir(); });
  m_editor->setAlarmNames([this] { return m_service->alarmNames(); });
  // a script node's prints and traceback in the script output
  ScriptNode::setStarted([console = QPointer<ScriptConsole>(m_console)](ScriptRunner *runner, const QString &script)
  {
    if (console)
      console->addRun(runner, QFileInfo(script).completeBaseName(), false);
  });
  setTitle(tr("Scripts"));
  setToolTipsVisible(true);
  connect(this, &QMenu::aboutToShow, this, &ScriptsMenu::rebuild);
  // the service knows the same scripts and decisions (QTDMM:SCRipt);
  // a script started from outside shows its output here as well
  m_service->setContext(settings, m_project);
  // a node starts while a bench loads: no box, its problem says why (R29-08)
  m_service->setBlocksWriter([this](const QString &blocks)
  {
    QString why;
    m_editor->writeBlocksPython(blocks, nullptr, &why);
    return why;
  });
  connect(m_service, &ScriptService::runningChanged, this, &ScriptsMenu::updateButtonStates);
  connect(m_service, &ScriptService::remoteStarted, this,
          [this](ScriptRunner *runner, const QString &name) { m_console->addRun(runner, name); });
  applyInterpreter();
}

void ScriptsMenu::applySettings()
{
  applyInterpreter();
  m_editor->applyOptions();
}

void ScriptsMenu::applyInterpreter()
{
  m_service->setInterpreter(QProcess::splitCommand(m_settings->getString(kInterpreterKey)));
}

void ScriptsMenu::rebuild()
{
  clear();
  // the running ones first: Stop at hand
  for (ScriptRunner *r : m_service->running())
  {
    const QString name = QFileInfo(r->script()).completeBaseName();
    QAction *a = addAction(QIcon::fromTheme("process-stop"), tr("Stop %1").arg(QString(name).replace('&', "&&")));
    connect(a, &QAction::triggered, r, &ScriptRunner::stop);
  }
  if (!m_service->running().isEmpty())
    addSeparator();

  const QString project = m_project();
  const QList<ScriptLibrary::Entry> all = ScriptLibrary::list(project, m_settings->configDir());
  QList<ScriptLibrary::Entry> mine, examples, ofProject;
  for (const ScriptLibrary::Entry &e : all)
    (e.origin == ScriptLibrary::Project ? ofProject : e.origin == ScriptLibrary::Own ? mine : examples) << e;
  if (!project.isEmpty())
    addEntries(this, tr("Project"), ofProject);
  addEntries(this, tr("My scripts"), mine);
  if (ofProject.isEmpty() && mine.isEmpty())
    addAction(tr("No scripts yet"))->setEnabled(false);
  // the examples in a menu of their own: not in the way of one's scripts
  if (!examples.isEmpty())
    addEntries(addMenu(QIcon::fromTheme("help-contents"), tr("&Examples")), QString(), examples);

  addSeparator();
  QAction *create = addAction(QIcon::fromTheme("document-new"), tr("&New script..."), this, [this] { newScript(parentWidget()); });
  create->setToolTip(QDir::toNativeSeparators(targetDir()));
  QMenu *folders = addMenu(QIcon::fromTheme("document-open"), tr("Open &folder"));
  const auto addFolder = [folders](const QString &text, const QString &dir)
  {
    QAction *a = folders->addAction(text);
    a->setEnabled(!dir.isEmpty());
    QObject::connect(a, &QAction::triggered, folders, [dir]
    {
      QDir().mkpath(dir);
      QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
  };
  if (!project.isEmpty())
    addFolder(tr("The &project's scripts"), ScriptLibrary::projectDir(project));
  addFolder(tr("&My scripts"), ScriptLibrary::ownDir(m_settings->configDir()));
  addFolder(tr("&Examples"), ScriptLibrary::examplesDir());
  connect(addAction(tr("Python &interpreter...")), &QAction::triggered, this, &ScriptsMenu::settingsRequested);
  connect(addAction(tr("Script &output")), &QAction::triggered, this, [this]
  {
    m_console->show();
    m_console->raise();
    m_console->activateWindow();
  });
}

void ScriptsMenu::addEntries(QMenu *menu, const QString &title, const QList<ScriptLibrary::Entry> &entries)
{
  if (entries.isEmpty())
    return;
  if (!title.isEmpty())
    menu->addSection(title);
  for (const ScriptLibrary::Entry &e : entries)
  {
    // an example by its title, one's own by the file name it was given
    const QString title = e.origin == ScriptLibrary::Example ? ScriptArgs::shown(ScriptLibrary::titleOf(e.path)) : QString();
    const QIcon icon = e.blocks.isEmpty() ? QIcon::fromTheme("text-x-python") : QIcon(":/automation/script-blocks.svg");
    QMenu *m = menu->addMenu(icon, QString(title.isEmpty() ? e.name : title).replace('&', "&&"));
    const QStringList args = m_library.arguments(e.path);
    QAction *runIt = m->addAction(tr("&Run"));
    runIt->setToolTip(args.isEmpty() ? e.path : e.path + "\n" + args.join(' '));
    connect(runIt, &QAction::triggered, this, [this, e] { run(e); });
    QAction *outputs = m->addAction(tr("May switch &outputs"));
    outputs->setCheckable(true);
    outputs->setChecked(m_library.mayUseOutputs(e.path));
    outputs->setToolTip(tr("Whether this script may set power supplies and function generators and switch their outputs"));
    connect(outputs, &QAction::toggled, this, [this, e](bool on) { m_library.setMayUseOutputs(e.path, on); });
    QAction *button = m->addAction(tr("On the &toolbar"));
    button->setCheckable(true);
    button->setChecked(m_library.onToolbar(e.path));
    connect(button, &QAction::toggled, this, [this, e](bool on)
    {
      m_library.setOnToolbar(e.path, on);
      updateButtons();
    });
    QAction *ask = m->addAction(tr("Ask &before running"));
    ask->setCheckable(true);
    ask->setChecked(!m_library.skipForm(e.path));
    ask->setToolTip(tr("Shows the form of the script's arguments before it runs; off: the last values"));
    connect(ask, &QAction::toggled, this, [this, e](bool on) { m_library.setSkipForm(e.path, !on); });
    const QString key = m_library.shortcut(e.path);
    QAction *keyAction = m->addAction(key.isEmpty() ? tr("&Key...")
                                                    : tr("&Key: %1").arg(QKeySequence(key).toString(QKeySequence::NativeText)));
    connect(keyAction, &QAction::triggered, this, [this, e] { chooseShortcut(e); });
    m->addSeparator();
    if (e.origin == ScriptLibrary::Example)
    {
      const QString copy = m_project().isEmpty() ? tr("&Copy to my scripts") : tr("&Copy to the project");
      connect(m->addAction(QIcon::fromTheme("document-new"), copy), &QAction::triggered, this, [this, e] { copyExample(e); });
    }
    else
    {
      const QString source = e.blocks.isEmpty() ? e.path : e.blocks;
      connect(m->addAction(QIcon::fromTheme("document-edit"), tr("&Edit")), &QAction::triggered, this, [this, source] { edit(source); });
      if (e.blocks.isEmpty())   // blocks are no text to edit elsewhere
        connect(m->addAction(tr("Open in e&xternal editor")), &QAction::triggered, this, [e] { openInEditor(e.path); });
      m->addSeparator();
      connect(m->addAction(QIcon::fromTheme("edit-delete"), tr("&Delete...")), &QAction::triggered, this, [this, e] { remove(e); });
    }
  }
}

QString ScriptsMenu::targetDir() const
{
  const QString project = m_project();
  return project.isEmpty() ? ScriptLibrary::ownDir(m_settings->configDir()) : ProjectFolder::dirFor(project, ProjectFolder::Scripts);
}

void ScriptsMenu::copyExample(const ScriptLibrary::Entry &entry)
{
  QWidget *window = parentWidget();
  const QString dir = targetDir();
  QDir().mkpath(dir);
  const QString target = QDir(dir).filePath(QFileInfo(entry.path).fileName());
  if (QFileInfo::exists(target))
  {
    // one's changes would go: asked, and the old one kept in the trash
    if (QMessageBox::question(window, tr("Copy %1").arg(entry.name),
                              plainText(tr("%1 exists already. Replace it with the example? The old file goes to the trash.")
                                          .arg(QDir::toNativeSeparators(target))),
                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
      return;
    if (m_service->runnerOf(target))
    {
      QMessageBox::warning(window, tr("Copy %1").arg(entry.name), tr("The script is running already."));
      return;
    }
    // no trash, nothing replaced: the file is not lost unasked
    if (!QFile::moveToTrash(target))
    {
      QMessageBox::warning(window, tr("Copy %1").arg(entry.name), plainText(tr("Could not replace %1.").arg(QDir::toNativeSeparators(target))));
      return;
    }
  }
  if (!QFile::copy(entry.path, target))
  {
    QMessageBox::warning(window, tr("Copy %1").arg(entry.name), plainText(tr("Could not write %1.").arg(QDir::toNativeSeparators(target))));
    return;
  }
  QFile(target).setPermissions(QFile(target).permissions() | QFileDevice::WriteOwner);
  m_library.trust(target);   // copied here by hand: no stranger's script
  Q_EMIT scriptsChanged(dir);
  edit(target);
}

void ScriptsMenu::remove(const ScriptLibrary::Entry &entry)
{
  QWidget *window = parentWidget();
  if (m_service->runnerOf(entry.path))
  {
    QMessageBox::information(window, tr("Delete %1").arg(entry.name), tr("The script is running: stop it first."));
    return;
  }
  // blocks: the file of blocks, and the x.py written from them with it
  const QString file = entry.blocks.isEmpty() ? entry.path : entry.blocks;
  if (QMessageBox::question(window, tr("Delete %1").arg(entry.name),
                            plainText(tr("Move %1 to the trash?").arg(QDir::toNativeSeparators(file))),
                            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
    return;
  if (!QFile::moveToTrash(file))
  {
    QMessageBox::warning(window, tr("Delete %1").arg(entry.name),
                         plainText(tr("Could not move %1 to the trash.").arg(QDir::toNativeSeparators(file))));
    return;
  }
  if (!entry.blocks.isEmpty())
  {
    m_editor->discard(entry.blocks);
    if (ScriptLibrary::isGeneratedFromBlocks(entry.path))
      QFile::moveToTrash(entry.path);
  }
  m_editor->discard(entry.path);
  m_library.forget(entry.path);
  updateButtons();
  Q_EMIT scriptsChanged(QFileInfo(entry.path).absolutePath());
}

void ScriptsMenu::run(const ScriptLibrary::Entry &entry, bool toConsole, std::function<void(ScriptRunner *)> started)
{
  QWidget *window = parentWidget();
  const auto give = [&started](ScriptRunner *r)
  {
    if (started)
      started(r);
  };
  if (m_service->runnerOf(entry.path) || m_describing.contains(entry.path))
  {
    QMessageBox::information(window, tr("Run %1").arg(entry.name), tr("The script is running already."));
    return give(nullptr);
  }
  // blocks: their Python first, as F5 writes it; trusted when the blocks are
  if (!entry.blocks.isEmpty() && m_editor->writeBlocksPython(entry.blocks, window).isEmpty())
    return give(nullptr);
  // a logic node's script waits for QtDMM's readings: its nodes start anew (R2-3)
  if (isNodeScript(entry.path))
  {
    if (!m_restartNodes || m_restartNodes(entry.path) == 0)
      QMessageBox::information(window, tr("Run %1").arg(entry.name),
                               tr("This script runs as a logic node: Add device, the tile Calculated, Logic node (script)."));
    return give(nullptr);
  }
  // a project's script not trusted yet: asked first, before the form, which
  // starts the script to ask it. Whether it may switch outputs is asked
  // there too, else in the form, without one here.
  const bool trusted = m_library.isTrusted(entry);
  const auto ask = [&]
  {
    const QString asked = ScriptLibrary::hashOf(entry.path);
    QMessageBox box(window);
    box.setIcon(trusted ? QMessageBox::Question : QMessageBox::Warning);
    box.setWindowTitle(tr("Run %1").arg(entry.name));
    box.setTextFormat(Qt::PlainText);   // the name is the project's
    box.setText(trusted ? tr("Run the script %1?").arg(entry.name)
                        : tr("The script %1 came with the project. It runs as a program with your rights: "
                             "run it only if you know where it comes from.").arg(entry.name));
    box.setInformativeText(plainText(QDir::toNativeSeparators(entry.path)));
    auto *outputs = new QCheckBox(tr("It may set power supplies and function generators and switch their outputs"), &box);
    // allowed for the script that was here; another one in its place is asked anew
    outputs->setChecked(trusted && m_library.mayUseOutputs(entry.path));
    box.setCheckBox(outputs);
    QPushButton *go = box.addButton(tr("&Run"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(trusted ? go : qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)));
    box.exec();
    if (box.clickedButton() != go)
      return false;
    // changed while the question was open: that one was not asked about
    if (ScriptLibrary::hashOf(entry.path) != asked)
    {
      QMessageBox::warning(window, tr("Run %1").arg(entry.name), changedMeanwhile());
      return false;
    }
    if (!trusted)
      m_library.trust(entry.path);
    m_library.setMayUseOutputs(entry.path, outputs->isChecked());
    return true;
  };
  if (!trusted && !ask())
    return give(nullptr);
  // its arguments: the script asked without waiting (heavy imports take
  // seconds), the window busy meanwhile
  m_describing << entry.path;
  QGuiApplication::setOverrideCursor(Qt::BusyCursor);
  m_service->describeAsync(entry.path, this, [this, entry, toConsole, started](const ScriptArgs &form)
  {
    m_describing.remove(entry.path);
    QGuiApplication::restoreOverrideCursor();
    ScriptRunner *r = runWithForm(entry, form, toConsole);
    if (started)
      started(r);
  });
}

QString ScriptsMenu::changedMeanwhile()
{
  return tr("The script has changed meanwhile. Run it again to be asked about it as it is now.");
}

ScriptRunner *ScriptsMenu::runWithForm(const ScriptLibrary::Entry &entry, const ScriptArgs &form, bool toConsole)
{
  QWidget *window = parentWidget();
  // the form from its argparse, or a line for the arguments when it has none:
  // shown unless told not to and complete
  QMap<QString, QString> values = m_library.formValues(entry.path);
  if (form.isEmpty() && !values.contains(ScriptArgsDialog::kCommandLine))
    values.insert(ScriptArgsDialog::kCommandLine, quoted(m_library.arguments(entry.path)));
  if (!m_library.skipForm(entry.path) || !form.missing(values).isEmpty() || !m_library.outputsDecided(entry.path))
  {
    ScriptArgsDialog dlg(entry.name, form, values, m_service->instruments(), m_library.skipForm(entry.path),
                         m_library.mayUseOutputs(entry.path), window);
    if (dlg.exec() != QDialog::Accepted)
      return nullptr;
    values = dlg.values();
    m_library.setFormValues(entry.path, values);
    m_library.setSkipForm(entry.path, dlg.skipForm());
    m_library.setMayUseOutputs(entry.path, dlg.outputs());
  }
  const QStringList args = form.isEmpty() ? QProcess::splitCommand(values.value(ScriptArgsDialog::kCommandLine))
                                          : form.arguments(values);
  m_library.setArguments(entry.path, args);
  // changed since the question, e.g. while the form was open
  if (!m_library.isTrusted(entry))
  {
    QMessageBox::warning(window, tr("Run %1").arg(entry.name), changedMeanwhile());
    return nullptr;
  }

  QString error;
  ScriptRunner *runner = m_service->run(entry.path, args, m_library.mayUseOutputs(entry.path), &error);
  if (!runner)
  {
    QMessageBox::warning(window, tr("Run %1").arg(entry.name), plainText(error));
    return nullptr;
  }
  if (toConsole)
    m_console->addRun(runner, entry.name);
  return runner;
}

void ScriptsMenu::newScript(QWidget *window)
{
  // blocks or Python, the tiles of the automation editor
  NewScriptDlg how(window);
  if (how.exec() != QDialog::Accepted)
    return;
  const bool blocks = how.choice() == NewScriptDlg::Blocks;
  bool ok = false;
  QString name = QInputDialog::getText(window, tr("New script"), tr("Name:"), QLineEdit::Normal, QString(), &ok).trimmed();
  if (!ok || name.isEmpty())
    return;
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  for (const QString &suffix : { QStringLiteral(".blocks.json"), QStringLiteral(".py") })
    if (name.endsWith(suffix, Qt::CaseInsensitive))
      name.chop(int(suffix.size()));
  const QString dir = targetDir();
  QDir().mkpath(dir);
  const QString path = QDir(dir).filePath(name + (blocks ? ".blocks.json" : ".py"));
  if (QFileInfo::exists(path))
  {
    QMessageBox::warning(window, tr("New script"), tr("%1 exists already.").arg(QDir::toNativeSeparators(path)));
    return;
  }
  if (blocks)
  {
    // an empty workspace; F5 writes its Python next to it
    QJsonObject empty{ { "format", BlockModel::FormatVersion }, { "blocks", QJsonArray() }, { "variables", QJsonArray() } };
    if (!SafeFile::write(path, QJsonDocument(empty).toJson()))
    {
      QMessageBox::warning(window, tr("New script"), tr("Could not write %1.").arg(QDir::toNativeSeparators(path)));
      return;
    }
    m_library.trust(path);   // written here, as a new Python script
    Q_EMIT scriptsChanged(dir);
    edit(path);
    return;
  }
  QString devices;
  for (const QString &d : m_service->deviceNames())
    devices += QString("#   qd.device(\"%1\")\n").arg(d);
  // the comments in the user's language, the code as it is
  const QString text = "# " + name + "\n"
                       "# " + tr("Runs from QtDMM's Scripts button, or with F5 in the script editor.") + "\n"
                       "# " + tr("The package: docs/user/python.md") + "\n"
                       "import qtdmm\n\n"
                       "# " + tr("the devices open now:") + "\n"
                       + (devices.isEmpty() ? "#   " + tr("(none)") + "\n" : devices) + "\n"
                       "with qtdmm.connect() as qd:\n"
                       "    print(qd.identify())\n";
  if (!SafeFile::write(path, text.toUtf8()))
  {
    QMessageBox::warning(window, tr("New script"), tr("Could not write %1.").arg(QDir::toNativeSeparators(path)));
    return;
  }
  m_library.trust(path);   // written here: no question about where it comes from
  Q_EMIT scriptsChanged(dir);
  edit(path);
}

bool ScriptsMenu::isNodeScript(const QString &path)
{
  QFile f(path);
  return f.open(QIODevice::ReadOnly) && f.readAll().contains("qtdmm.node");
}

ScriptLibrary::Entry ScriptsMenu::entryFor(const QString &path) const
{
  const QFileInfo fi(path);
  for (const ScriptLibrary::Entry &e : ScriptLibrary::list(m_project(), m_settings->configDir()))
  {
    if (QFileInfo(e.path) == fi)
      return e;
    // the blocks themselves, to ask whether they are trusted
    if (!e.blocks.isEmpty() && QFileInfo(e.blocks) == fi)
      return { e.blocks, e.name, e.origin };
  }
  // anywhere else (a project's subfolder, Documents): from someone else
  // until trusted, like a project's script
  return { fi.absoluteFilePath(), fi.completeBaseName(), ScriptLibrary::Project };
}

void ScriptsMenu::edit(const QString &path)
{
  m_editor->open(path);
}

void ScriptsMenu::updateButtons()
{
  qDeleteAll(std::exchange(m_buttons, {}));
  QWidget *window = parentWidget();
  for (const ScriptLibrary::Entry &e : ScriptLibrary::list(m_project(), m_settings->configDir()))
  {
    const bool bar = m_library.onToolbar(e.path);
    const QString key = m_library.shortcut(e.path);
    if (!bar && key.isEmpty())
      continue;
    auto *a = new QAction(QIcon::fromTheme("text-x-python"), QString(e.name).replace('&', "&&"), this);
    a->setToolTip(plainText(tr("Runs the script %1").arg(e.name)) + (key.isEmpty() ? QString()
                                                          : QString(" (%1)").arg(QKeySequence(key).toString(QKeySequence::NativeText))));
    if (!key.isEmpty())
    {
      a->setShortcut(QKeySequence(key));
      a->setShortcutContext(Qt::ApplicationShortcut);
    }
    a->setProperty(kToolbarProperty, bar);
    a->setProperty(kNameProperty, e.name);
    a->setProperty(kRunTipProperty, a->toolTip());
    a->setData(e.path);
    // while it runs the button stops it
    connect(a, &QAction::triggered, this, [this, e]
    {
      if (ScriptRunner *r = m_service->runnerOf(e.path))
        r->stop();
      else
        run(e);
    });
    if (window)
      window->addAction(a);   // its key also without the button
    m_buttons << a;
  }
  updateButtonStates();
  Q_EMIT buttonsChanged();
}

void ScriptsMenu::updateButtonStates()
{
  for (QAction *a : std::as_const(m_buttons))
  {
    const bool running = m_service->runnerOf(a->data().toString()) != nullptr;
    a->setIcon(QIcon::fromTheme(running ? "process-stop" : "text-x-python"));
    a->setToolTip(running ? plainText(tr("Stops the script %1").arg(a->property(kNameProperty).toString()))
                          : a->property(kRunTipProperty).toString());
  }
}

void ScriptsMenu::chooseShortcut(const ScriptLibrary::Entry &entry)
{
  QWidget *window = parentWidget();
  QDialog dlg(window);
  dlg.setWindowTitle(tr("Key for %1").arg(entry.name));
  auto *edit = new QKeySequenceEdit(QKeySequence(m_library.shortcut(entry.path)), &dlg);
  edit->setMaximumSequenceLength(1);
  edit->setClearButtonEnabled(true);
  auto *note = new QLabel(&dlg);
  note->setWordWrap(true);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
  auto *layout = new QVBoxLayout(&dlg);
  layout->addWidget(new QLabel(tr("Press the key that runs the script; empty for none."), &dlg));
  layout->addWidget(edit);
  layout->addWidget(note);
  layout->addWidget(buttons);
  // a key another command has: said, and OK waits
  const auto taken = [window, entry](const QKeySequence &key) -> QString
  {
    if (key.isEmpty() || !window)
      return {};
    for (const QAction *a : window->findChildren<QAction *>())
      if (a->shortcuts().contains(key) && a->data().toString() != entry.path)
        return QString(a->text()).remove('&');
    return {};
  };
  connect(edit, &QKeySequenceEdit::keySequenceChanged, &dlg, [=](const QKeySequence &key)
  {
    const QString other = taken(key);
    note->setText(other.isEmpty() ? QString() : tr("%1 has this key already.").arg(other));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(other.isEmpty());
  });
  connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  if (dlg.exec() != QDialog::Accepted)
    return;
  m_library.setShortcut(entry.path, edit->keySequence().toString(QKeySequence::PortableText));
  updateButtons();
}
