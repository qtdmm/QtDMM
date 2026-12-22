// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The script editor: indenting, commenting, the Python highlighter's strings
// over lines, saving, reading a file changed outside, a traceback's line as a
// link (with python3: a real script that fails). Argument: tools/qtdmm-py.

#include <QMenu>
#include <QtWidgets>

#include "core/projectfolder.h"
#include "core/settings.h"
#include "logic/scriptnode.h"
#include "service/scriptrunner.h"
#include "testutil.h"
#include "automation/ui/automation.h"
#include "automation/ui/automationdocument.h"
#include "automation/ui/workspaceview.h"
#include "automation/core/blockmodel.h"
#include "automation/core/blockdefinition.h"
#include "automation/ui/codeedit.h"
#include "automation/ui/findbar.h"
#include "automation/ui/pythonhighlighter.h"
#include "ui/plaintext.h"
#include "ui/scripteditor.h"
#include "ui/scriptsmenu.h"
#include "ui/scriptargsdialog.h"
#include "service/scpiserver.h"
#include "recording/resulttable.h"
#include "ui/resultswidget.h"
#include "ui/views/resultplot.h"
#include "service/scriptlibrary.h"
#include "service/scriptservice.h"

namespace
{
void key(QWidget *w, int k, Qt::KeyboardModifiers m = Qt::NoModifier, const QString &text = {})
{
  QKeyEvent press(QEvent::KeyPress, k, m, text);
  QCoreApplication::sendEvent(w, &press);
}

void type(QWidget *w, const QString &text)
{
  for (const QChar c : text)
    key(w, 0, Qt::NoModifier, QString(c));
}
}

int main(int argc, char **argv)
{
  // no display in CI: offscreen, as the other widget tests
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  Automation::initResources();   // the block sets for tabs of blocks
  const QString package = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
  QTemporaryDir tmp;
  const QDir dir(tmp.path());

  // R31-03: a line break in the name of the .blocks file starts no code
  {
    const QString py = ScriptEditor::generatedPython("a\nimport os\u2028b.blocks", "print(1)\n");
    check(py.count('\n') == 4 && !py.contains("\nimport"), "the name in the head stays one comment line");
  }

  // CodeEdit: indent after ':', Tab to the next step, Backspace a step back, comments
  {
    CodeEdit e;
    type(&e, "for x in y:");
    key(&e, Qt::Key_Return);
    type(&e, "a = 1");
    key(&e, Qt::Key_Return);
    check(e.toPlainText() == "for x in y:\n    a = 1\n    ", "indent: after ':' one step, then kept: " + e.toPlainText());
    key(&e, Qt::Key_Backspace);
    check(e.toPlainText().endsWith("a = 1\n"), "indent: Backspace in the indent goes a whole step");
    type(&e, "b");
    key(&e, Qt::Key_Tab);
    check(e.toPlainText().endsWith("\nb   "), "Tab: to the next step of four: " + e.toPlainText());
    e.setPlainText("x = 1\n    y = 2\n");
    e.selectAll();
    e.toggleComment();
    check(e.toPlainText() == "# x = 1\n#     y = 2\n", "comment: in at the smallest indent: " + e.toPlainText());
    e.selectAll();
    e.toggleComment();
    check(e.toPlainText() == "x = 1\n    y = 2\n", "comment: out again: " + e.toPlainText());
    e.selectAll();
    e.indentLines(false);
    check(e.toPlainText() == "    x = 1\n        y = 2\n", "indent lines: one step");
    e.selectAll();
    e.indentLines(true);
    check(e.toPlainText() == "x = 1\n    y = 2\n", "unindent lines: one step back");
  }

  // CodeEdit: lines moved and doubled, the bracket's partner, places found, Ins
  {
    CodeEdit e;
    PythonHighlighter h(e.document());
    e.setPlainText("a\nb\nc");
    e.goToLine(3);
    e.moveLines(true);
    check(e.toPlainText() == "a\nc\nb" && e.textCursor().blockNumber() == 1, "line up: " + e.toPlainText());
    e.moveLines(false);
    e.moveLines(false);   // the last one stays
    check(e.toPlainText() == "a\nb\nc" && e.textCursor().blockNumber() == 2, "line down: " + e.toPlainText());
    e.goToLine(1);
    e.moveLines(true);    // the first one stays
    QTextCursor two(e.document());
    two.setPosition(4, QTextCursor::KeepAnchor);   // a and b, to the start of c
    e.setTextCursor(two);
    e.moveLines(false);
    check(e.toPlainText() == "c\na\nb", "two lines down: " + e.toPlainText());
    e.undo();
    check(e.toPlainText() == "a\nb\nc", "moving is one step to undo");
    e.goToLine(2);
    e.duplicateLines();
    check(e.toPlainText() == "a\nb\nb\nc" && e.textCursor().blockNumber() == 2, "line doubled: " + e.toPlainText());

    e.setPlainText("f(a[1], ')',\n  2)  # )\n(");
    h.rehighlight();
    const int close = int(e.toPlainText().indexOf("2)")) + 1;
    check(e.matchingBracket(1) == close && e.matchingBracket(close) == 1, "bracket: over lines, not the one in a string");
    check(e.matchingBracket(9) == -1 && e.matchingBracket(0) == -1, "bracket: none in a string, none for a letter");
    check(e.matchingBracket(int(e.toPlainText().size()) - 1) == -1, "bracket: one without a partner");

    e.setPlainText("Volt volt\nvolt");
    e.setSearch("volt", false);
    check(e.searchHits() == 3, "search: every place");
    e.setSearch("volt", true);
    check(e.searchHits() == 2, "search: the case counts");
    e.appendPlainText("volt");
    check(e.searchHits() == 3, "search: what is typed counts too");

    int toggled = 0;
    QObject::connect(&e, &CodeEdit::overwriteToggled, [&] { ++toggled; });
    key(&e, Qt::Key_Insert);
    key(&e, Qt::Key_Insert, Qt::ShiftModifier);   // paste
    check(toggled == 1, "Ins: alone switches, Shift+Ins pastes");
  }

  // the highlighter: a """ string goes on over the next line
  {
    QTextDocument doc;
    doc.setPlainText("a = \"\"\"one\ntwo # not a comment\nthree\"\"\" # a comment\nb = 1");
    PythonHighlighter h(&doc);
    h.rehighlight();
    check(doc.findBlockByNumber(0).userState() == 1 && doc.findBlockByNumber(1).userState() == 1
            && doc.findBlockByNumber(2).userState() == 0 && doc.findBlockByNumber(3).userState() == 0,
          "highlighter: the triple string open over two lines, closed in the third");
  }

  // the editor: open, save, read again when changed outside, tracebacks
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor", cfgDir.path());
    QString ranPath;
    ScriptEditor editor(&cfg, [&](const QString &p, auto started) { ranPath = p; started(nullptr); },
                        [] { return QStringList{ "SIMPSU" }; }, nullptr);
    const QString file = dir.filePath("t.py");
    {
      QFile f(file);
      check(f.open(QIODevice::WriteOnly) && f.write("print(1)\n") > 0, "wrote t.py");
    }
    check(editor.open(file) && editor.fileCount() == 1 && editor.currentPath() == QFileInfo(file).absoluteFilePath(), "open");
    check(editor.open(file) && editor.fileCount() == 1, "open again: the same tab");
    editor.currentEdit()->moveCursor(QTextCursor::End);
    editor.currentEdit()->insertPlainText("print(2)\n");
    QStringList saved;
    QObject::connect(&editor, &ScriptEditor::saved, [&](const QString &p) { saved << p; });
    editor.run();   // saves first
    QFile f(file);
    check(f.open(QIODevice::ReadOnly) && f.readAll() == "print(1)\nprint(2)\n" && saved.size() == 1,
          "run: saved first, saved() said so");
    f.close();
    check(ranPath == QFileInfo(file).absoluteFilePath(), "run: the runner got the file");
    QCoreApplication::processEvents();
    {
      QFile g(file);
      check(g.open(QIODevice::WriteOnly) && g.write("print('outside')\n") > 0, "changed outside");
    }
    check(waitFor([&] { return editor.currentEdit()->toPlainText() == "print('outside')\n"; }, 5000),
          "a file changed outside is read again: " + editor.currentEdit()->toPlainText());
    check(ScriptEditor::tracebackLine(QString("  File \"%1\", line 7, in <module>").arg(file), file) == 7,
          "traceback: its line in this file");
    check(ScriptEditor::tracebackLine("  File \"/elsewhere/x.py\", line 7, in f", file) == 0, "traceback: another file");
    check(ScriptEditor::tracebackLine("nothing", file) == 0, "traceback: not one");
    editor.currentEdit()->document()->setModified(false);
    editor.close();
  }

  // a .blocks.json: a tab of blocks; F5 writes x.py (ours: replaced, else
  // asked) and runs it; "Edit as Python" makes
  // a Python tab of it, x.py next to it (a free name), unsaved
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor-blocks", cfgDir.path());
    QString ranPath;
    ScriptEditor editor(&cfg, [&](const QString &p, auto started) { ranPath = p; started(nullptr); },
                        [] { return QStringList(); }, nullptr);
    const QString blocks = dir.filePath("b.blocks.json");
    check(QFile::copy(":/automation/samples/hello.blocks.json", blocks)
          && QFile::setPermissions(blocks, QFile::ReadOwner | QFile::WriteOwner), "wrote b.blocks.json");
    check(editor.open(blocks) && editor.currentBlocks() && !editor.currentEdit()
          && editor.currentBlocks()->mode() == AutomationDocument::Mode::Blocks, "blocks: a tab of blocks");
    const auto readAll = [](const QString &path)
    {
      QFile r(path);
      return r.open(QIODevice::ReadOnly) ? QString::fromUtf8(r.readAll()) : QString();
    };
    QStringList generated;
    QObject::connect(&editor, &ScriptEditor::generated, [&](const QString &, const QString &py) { generated << py; });
    const QString py = QFileInfo(dir.filePath("b.py")).absoluteFilePath();
    editor.run();
    check(ranPath == py && generated == QStringList{ py } && readAll(py).contains("print(\"Hello, world!\")")
          && readAll(py).startsWith("# ") && ScriptEditor::isUntouchedGenerated(py),
          "blocks: F5 writes b.py (a head, the code) and runs it: " + ranPath);
    editor.currentBlocks()->undoStack()->push(new QUndoCommand("test"));
    check(editor.currentBlocks()->isModified(), "blocks: changed");
    ranPath.clear();
    editor.run();
    check(ranPath == py && !editor.currentBlocks()->isModified(), "blocks: F5 saves first, b.py of ours replaced without asking");
    QFile f(blocks);
    check(f.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(f.readAll()).object().value("format").toInt() == 1,
          "blocks: the file is the blocks' JSON");
    f.close();
    {
      QFile hand(py);
      check(hand.open(QIODevice::Append) && hand.write("# by hand\n") > 0, "b.py changed by hand");
    }
    check(!ScriptEditor::isUntouchedGenerated(py), "b.py: no longer ours");
    ranPath.clear();
    QTimer::singleShot(0, [] { if (QWidget *box = QApplication::activeModalWidget()) box->close(); });
    editor.run();
    check(ranPath.isEmpty() && readAll(py).endsWith("# by hand\n"), "blocks: a changed b.py is asked about (cancelled: kept)");

    // Edit as Python with an untouched b.py of ours: the tab takes it over
    {
      QFile::remove(py);
      ranPath.clear();
      editor.run();
      check(ranPath == py, "blocks: b.py written again");
      AutomationDocument *doc = editor.currentBlocks();
      check(doc && doc->convertToPython(false), "edit as Python (b.py ours)");
      QCoreApplication::processEvents();
      check(editor.currentEdit() && editor.currentPath() == py && editor.currentEdit()->document()->isModified(),
            "edit as Python: takes over our b.py: " + editor.currentPath());
      editor.currentEdit()->document()->setModified(false);
      editor.discard(py);
      check(editor.open(blocks) && editor.currentBlocks(), "blocks open again");
    }

    {
      QFile taken(py);
      check(taken.open(QIODevice::WriteOnly) && taken.write("# mine\n") > 0, "a b.py of someone else");
    }
    check(editor.currentBlocks()->convertToPython(false), "edit as Python");
    QCoreApplication::processEvents();
    check(editor.fileCount() == 1 && editor.currentEdit() && !editor.currentBlocks()
          && editor.currentPath() == QFileInfo(dir.filePath("b-2.py")).absoluteFilePath()
          && editor.currentEdit()->toPlainText().contains("print(\"Hello, world!\")")
          && editor.currentEdit()->document()->isModified(),
          "edit as Python: a Python tab, b-2.py (b.py is someone's), unsaved: " + editor.currentPath());
    QFile mine(dir.filePath("b.py"));
    check(mine.open(QIODevice::ReadOnly) && mine.readAll() == "# mine\n", "edit as Python: b.py untouched");
    editor.currentEdit()->document()->setModified(false);
    editor.close();
  }

  // blocks: a traceback line of their x.py links to the block it came from;
  // a block deleted since the run: a note in the status line
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor-traceback", cfgDir.path());
    ScriptRunner runner;
    ScriptEditor editor(&cfg, [&](const QString &, auto started) { started(&runner); },
                        [] { return QStringList(); }, nullptr);
    const QString blocks = dir.filePath("tb.blocks.json");
    check(QFile::copy(":/automation/samples/hello.blocks.json", blocks)
          && QFile::setPermissions(blocks, QFile::ReadOwner | QFile::WriteOwner), "wrote tb.blocks.json");
    check(editor.open(blocks) && editor.currentBlocks(), "traceback: blocks open");
    editor.run();
    const QString py = QFileInfo(dir.filePath("tb.py")).absoluteFilePath();
    QFile pyFile(py);
    check(pyFile.open(QIODevice::ReadOnly), "traceback: tb.py written");
    const QStringList pyLines = QString::fromUtf8(pyFile.readAll()).split('\n');
    const int answer = int(pyLines.indexOf("answer = 42")) + 1;
    check(answer > 0, "traceback: the line in tb.py");
    Q_EMIT runner.output(QString("Traceback (most recent call last):\n  File \"%1\", line %2, in <module>\n"
                                 "  File \"/usr/lib/python3/x.py\", line 3, in f\nValueError: x\n").arg(py).arg(answer), true);
    QTextBrowser *out = nullptr;
    for (QTextBrowser *b : editor.findChildren<QTextBrowser *>())
      if (!b->document()->isEmpty())
        out = b;
    QStringList hrefs;
    for (QTextBlock tb = out ? out->document()->begin() : QTextBlock(); tb.isValid(); tb = tb.next())
      for (auto it = tb.begin(); !it.atEnd(); ++it)
        if (it.fragment().charFormat().isAnchor())
          hrefs << it.fragment().charFormat().anchorHref();
    check(hrefs.size() == 2 && hrefs[0].startsWith("block:") && hrefs[1].startsWith("file:"),
          "traceback: our line a block link, the other file a file link: " + hrefs.join(' '));
    WorkspaceView *view = editor.currentBlocks()->workspace();
    Block *variable = nullptr;
    for (Block *b : view->model()->blocks())
      if (QString("block:%1").arg(b->id) == hrefs.value(0))
        variable = b;
    check(variable && variable->def->type == "variables_set", "traceback: the link names the set block");
    Q_EMIT out->anchorClicked(QUrl(hrefs.value(0)));
    check(variable && view->itemFor(variable)->isSelected(), "traceback: a click selects the block");
    view->model()->remove(variable);
    Q_EMIT out->anchorClicked(QUrl(hrefs.value(0)));
    check(!editor.statusBar()->currentMessage().isEmpty(), "traceback: a deleted block: a note");
    editor.currentBlocks()->undoStack()->setClean();
    editor.close();
  }

  // the editor: line ends kept, Save as, a file that is not UTF-8, the status line
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor2", cfgDir.path());
    const auto write = [&](const QString &name, const QByteArray &data)
    {
      QFile f(dir.filePath(name));
      check(f.open(QIODevice::WriteOnly) && f.write(data) == data.size(), "wrote " + name);
      return QFileInfo(f).absoluteFilePath();
    };
    const auto read = [](const QString &path)
    {
      QFile f(path);
      return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const auto statusHas = [](const ScriptEditor &e, const QString &text)
    {
      const QList<QWidget *> widgets = e.statusBar()->findChildren<QWidget *>();
      return std::any_of(widgets.cbegin(), widgets.cend(), [&](const QWidget *w)
      { return !w->isHidden() && w->property("text").toString() == text; });
    };
    ScriptEditor editor(&cfg, [](const QString &, auto started) { started(nullptr); }, [] { return QStringList(); }, nullptr);
    const QString crlf = write("crlf.py", "a = 1\r\nb = 2\r\n");
    check(editor.open(crlf) && statusHas(editor, "CRLF") && statusHas(editor, "Line 1, column 1"), "status: CRLF, the cursor");
    editor.currentEdit()->appendPlainText("c = 3");
    check(editor.save() && read(crlf) == "a = 1\r\nb = 2\r\n\r\nc = 3", "save: the line ends stay CR LF");
    QCoreApplication::processEvents();
    check(!editor.currentEdit()->document()->isModified(), "save: not read again as changed outside");

    check(statusHas(editor, "INS"), "status: insert");
    key(editor.currentEdit(), Qt::Key_Insert);
    const QString lf = write("lf.py", "xyz\n");
    check(editor.open(lf) && statusHas(editor, "OVR") && statusHas(editor, "LF") && editor.currentEdit()->overwriteMode(),
          "Ins: a tab opened later overwrites too");
    type(editor.currentEdit(), "A");
    check(editor.currentEdit()->toPlainText() == "Ayz\n", "overwrite: the letter replaced");
    editor.setOverwrite(false);
    check(!editor.currentEdit()->overwriteMode() && statusHas(editor, "INS"), "Ins: back");

    // find: the bar of the automation editor (FindBar), on the tab shown
    auto *bar = editor.findChild<FindBar *>();
    check(bar && bar->isHidden(), "find: the bar hidden at first");
    bar->showFind(false);
    auto *what = bar->findChild<QLineEdit *>();
    what->setText("yz");
    bar->find(false);
    check(!bar->isHidden() && editor.currentEdit()->textCursor().selectedText() == "yz", "find: the place selected");
    bar->hideFind();

    QTimer::singleShot(0, [] { if (QWidget *box = QApplication::activeModalWidget()) box->close(); });
    check(!editor.saveAs(crlf), "save as: not over a file open in another tab");
    const QString copy = dir.filePath("copy.py");
    check(editor.saveAs(copy) && editor.currentPath() == QFileInfo(copy).absoluteFilePath() && read(copy) == "Ayz\n"
          && read(lf) == "xyz\n", "save as: the tab is the copy, the first file as it was");

    const QString latin = write("latin.py", "# \xb5V\n");
    check(editor.open(latin) && editor.currentEdit()->isReadOnly() && statusHas(editor, "not UTF-8")
          && editor.currentEdit()->toPlainText() == QString::fromUtf8("# \u00b5V\n"), "not UTF-8: shown, only to read");

    // the options: taken by an open tab, trimmed when saved, the View menu's
    check(editor.open(write("trim.py", "a = 1  \n\tb\n")), "open trim.py");
    EditorOptions options;
    options.trim = true;
    options.lineNumbers = false;
    options.size = 20;
    options.store(&cfg);
    cfg.save();
    editor.applyOptions();
    check(editor.currentEdit()->lineNumberWidth() == 0 && qRound(editor.currentEdit()->font().pointSizeF()) == 20,
          "options: an open tab takes them");
    check(editor.save() && read(dir.filePath("trim.py")) == "a = 1\n\tb\n", "options: blanks at the ends removed");
    int changed = 0;
    QObject::connect(&editor, &ScriptEditor::optionsChanged, [&] { ++changed; });
    for (QAction *a : editor.findChildren<QAction *>())
      if (a->text() == "&Wrap long lines")
        a->trigger();
    check(changed == 1 && EditorOptions::load(&cfg).wrap && EditorOptions::load(&cfg).trim
          && editor.currentEdit()->lineWrapMode() == QPlainTextEdit::WidgetWidth, "options: the View menu's kept, the others too");

    const qreal size = editor.currentEdit()->font().pointSizeF();
    editor.setZoom(200);
    check(qAbs(editor.currentEdit()->font().pointSizeF() - 2 * size) < 0.1 && statusHas(editor, "200 %"), "zoom: twice the size");
    editor.setZoom(1000);
    check(editor.zoom() == 300, "zoom: within its limits");
    editor.close();
    check(editor.fileCount() == 0, "closed");
    ScriptEditor again(&cfg, [](const QString &, auto started) { started(nullptr); }, [] { return QStringList(); }, nullptr);
    check(again.zoom() == 300, "zoom: kept");
  }

  // scripts go into the project, the default one too; an example copied there
  {
    QTemporaryDir cfgDir, project, examples;
    Settings cfg("copy", cfgDir.path());
    ScpiServer scpi;
    ScriptService service(&scpi);
    QWidget window;
    ScriptsMenu menu(&service, &cfg, [&] { return project.path(); }, &window);
    const QString scripts = ProjectFolder::dirFor(project.path(), ProjectFolder::Scripts);
    check(menu.targetDir() == scripts, "scripts: new ones into the project " + menu.targetDir());
    {
      // a .py elsewhere (Documents, a subfolder): not one's own, asked before it runs
      const QString stray = QDir(examples.path()).filePath("stray.py");
      QFile f(stray);
      check(f.open(QIODevice::WriteOnly) && f.write("print(1)\n") > 0, "wrote a stray script");
      f.close();
      const ScriptLibrary::Entry e = menu.entryFor(stray);
      check(e.origin == ScriptLibrary::Project && !ScriptLibrary(&cfg).isTrusted(e),
            "scripts: one from elsewhere counts as a project's, untrusted");
    }
    {
      // the project's, not trusted: a word changed in the editor does not
      // make it so; trusted, it stays so when saved (R25-04)
      const QString theirs = QDir(scripts).filePath("theirs.py");
      QFile f(theirs);
      check(f.open(QIODevice::WriteOnly) && f.write("print(1)\n") > 0, "wrote a project's script");
      f.close();
      ScriptLibrary lib(&cfg);
      menu.edit(theirs);
      menu.editor()->currentEdit()->insertPlainText("# mine\n");
      check(menu.editor()->save() && !lib.isTrusted(menu.entryFor(theirs)), "scripts: a stranger's, saved: still to be asked about");
      const QString other = QDir(scripts).filePath("theirs2.py");
      check(menu.editor()->saveAs(other) && !lib.isTrusted(menu.entryFor(other)), "scripts: ... also under another name");
      lib.trust(other);
      menu.editor()->currentEdit()->insertPlainText("# again\n");
      check(menu.editor()->save() && lib.isTrusted(menu.entryFor(other)), "scripts: a trusted one stays trusted when saved");
      menu.editor()->discard(other);
      QFile::remove(theirs);
      QFile::remove(other);
    }
    {
      // a project's logic node of blocks, trusted: saved, its x.py is trusted
      // too, so the node starts after a restart (R29-01)
      const QString blocks = QDir(scripts).filePath("count.blocks.json");
      const QString py = QDir(scripts).filePath("count.py");
      QFile src(":/automation/samples/node_count.blocks.json");
      QFile f(blocks);
      // a blank line more: the editor writes it otherwise, a new hash
      check(src.open(QIODevice::ReadOnly) && f.open(QIODevice::WriteOnly) && f.write(src.readAll() + "\n\n") > 0,
            "wrote a project's node blocks");
      f.close();
      ScriptLibrary lib(&cfg);
      lib.trust(blocks);
      menu.edit(blocks);
      check(menu.editor()->save() && QFileInfo::exists(py) && lib.isTrusted(menu.entryFor(py)),
            "scripts: a trusted node of blocks, saved: its Python trusted");
      menu.editor()->discard(blocks);
      QFile::remove(blocks);
      QFile::remove(py);
    }
    {
      // a new node of blocks, its x.py not written yet: trusted as its
      // blocks, also when trusted by the x.py's name (R2-1)
      const QString blocks = QDir(scripts).filePath("fresh.blocks.json");
      const QString py = QDir(scripts).filePath("fresh.py");
      QFile f(blocks);
      check(f.open(QIODevice::WriteOnly) && f.write(ScriptNode::blocksTemplate().toUtf8()) > 0, "wrote new node blocks");
      f.close();
      ScriptLibrary lib(&cfg);
      check(!lib.isTrusted(service.entryOf(py)), "scripts: new blocks of a project, not trusted yet");
      lib.trust(py);
      check(!QFileInfo::exists(py) && lib.isTrusted(service.entryOf(py)), "scripts: blocks without x.py trusted by its name");
      QFile::remove(blocks);
    }
    {
      // F5 on a logic node's script: its nodes start anew, it does not run
      // as a script from the menu (R2-3)
      const QString node = QDir(scripts).filePath("nodescript.py");
      QFile f(node);
      check(f.open(QIODevice::WriteOnly) && f.write(ScriptNode::templateScript().toUtf8()) > 0, "wrote a node script");
      f.close();
      ScriptLibrary(&cfg).trust(node);
      check(ScriptsMenu::isNodeScript(node), "scripts: a node's script known as one");
      QStringList restarted;
      menu.setNodeRestart([&](const QString &path) { restarted << path; return 1; });
      bool ran = true;
      menu.run(menu.entryFor(node), false, [&](ScriptRunner *r) { ran = r != nullptr; });
      check(restarted == QStringList { node } && !ran && !service.runnerOf(node), "scripts: F5 on a node's script restarts its nodes");
      menu.setNodeRestart({});
      QFile::remove(node);
    }
    // a name that is HTML shows as it is
    const QString html = "<b>measure<!--.py";
    QTextDocument shown;
    shown.setHtml(plainText(html));
    check(plainText("a & b.py") == "a & b.py" && shown.toPlainText() == html, "a name with HTML in it: shown as it is");
    const QString example = QDir(examples.path()).filePath("bode.py");
    {
      QFile f(example);
      check(f.open(QIODevice::WriteOnly) && f.write("import qtdmm\n") > 0, "wrote the example");
    }
    QFile(example).setPermissions(QFileDevice::ReadOwner);   // as installed: read only
    menu.copyExample(ScriptLibrary::Entry{ example, "bode", ScriptLibrary::Example });
    const QString copy = QDir(scripts).filePath("bode.py");
    const ScriptLibrary::Entry copied{ copy, "bode", ScriptLibrary::Project };
    ScriptLibrary lib(&cfg);
    check(QFileInfo(copy).isWritable() && lib.isTrusted(copied), "scripts: the example in the project, writable, trusted");
    check(ScriptLibrary::list(project.path(), cfg.configDir()).value(0).path == copy, "scripts: listed with the project's");
    ScriptsMenu none(&service, &cfg, [] { return QString(); }, &window);
    check(none.targetDir() == ScriptLibrary::ownDir(cfg.configDir()), "scripts: without a project, one's own folder");
    check(menu.editor()->currentEdit() != nullptr && menu.editor()->isVisible(), "scripts: the copy open in the editor");
    menu.editor()->discard(copy);
    check(menu.editor()->currentEdit() == nullptr && !menu.editor()->isVisible(),
          "scripts: its tab closed when it goes, the empty editor too");
    lib.setOnToolbar(copy, true);
    lib.forget(copy);
    check(!lib.onToolbar(copy), "scripts: forgotten, no button");
    menu.editor()->close();
  }

  // blocks in the Scripts menu: one entry each, its Python written when it
  // runs; an x.py changed by hand is a script of its own
  {
    QTemporaryDir cfgDir;
    Settings cfg("menu-blocks", cfgDir.path());
    ScpiServer scpi;
    ScriptService service(&scpi);
    QWidget window;
    ScriptsMenu menu(&service, &cfg, [] { return QString(); }, &window);
    const QString own = ScriptLibrary::ownDir(cfg.configDir());
    QDir().mkpath(own);
    const QString blocks = QDir(own).filePath("hello.blocks.json");
    const QString py = QDir(own).filePath("hello.py");
    check(QFile::copy(":/automation/samples/hello.blocks.json", blocks)
          && QFile::setPermissions(blocks, QFile::ReadOwner | QFile::WriteOwner), "menu: wrote hello.blocks.json");
    const auto ownOnes = [&]
    {
      QList<ScriptLibrary::Entry> out = ScriptLibrary::list(QString(), cfg.configDir());
      out.removeIf([](const ScriptLibrary::Entry &e) { return e.origin != ScriptLibrary::Own; });
      return out;
    };
    QList<ScriptLibrary::Entry> all = ownOnes();
    check(all.size() == 1 && all[0].blocks == blocks && all[0].path == py && all[0].name == "hello",
          "menu: blocks listed before they ever ran");
    check(menu.entryFor(blocks).path == blocks && menu.entryFor(blocks).origin == ScriptLibrary::Own,
          "menu: the blocks' own entry, to ask about trust");
    Q_EMIT menu.aboutToShow();
    QStringList titles;
    for (QAction *a : menu.actions())
      if (a->menu())
        titles << a->text();
    check(titles.contains("hello"), "menu: shown in the Scripts menu: " + titles.join(','));
    check(menu.editor()->writeBlocksPython(blocks, &window) == py && ScriptLibrary::isGeneratedFromBlocks(py),
          "menu: the Python of the blocks written");
    all = ownOnes();
    check(all.size() == 1 && all[0].blocks == blocks, "menu: the written x.py is no entry of its own");
    {
      QFile hand(py);
      check(hand.open(QIODevice::Append) && hand.write("# by hand\n") > 0, "menu: hello.py changed by hand");
    }
    all = ownOnes();
    {
      // a node of blocks without its x.py: written when the node starts
      // (R29-07); blocks broken: the node's problem says so, no box (R29-08)
      const QString nodeBlocks = QDir(own).filePath("count.blocks.json");
      const QString nodePy = QDir(own).filePath("count.py");
      check(QFile::copy(":/automation/samples/node_count.blocks.json", nodeBlocks)
            && QFile::setPermissions(nodeBlocks, QFile::ReadOwner | QFile::WriteOwner), "node: wrote count.blocks.json");
      ScriptNode node;
      node.setScript(nodePy);
      node.setRunning(true);
      check(QFileInfo::exists(nodePy) && ScriptLibrary::isGeneratedFromBlocks(nodePy) && !node.problem().contains("not there"),
            "node: blocks only, x.py written at the start: " + node.problem());
      node.setRunning(false);
      QFile broken(nodeBlocks);
      check(broken.open(QIODevice::WriteOnly) && broken.write("{\"blocks\": [") > 0, "node: blocks broken");
      broken.close();
      node.setRunning(true);
      check(node.problem().contains("count.blocks.json"), "node: broken blocks, its problem: " + node.problem());
      node.setRunning(false);
    }
    check(all.size() == 2, "menu: a hand-changed x.py is a script of its own");
    menu.editor()->close();
  }

  // the Scripts menu's buttons: on the toolbar, a key, gone again
  {
    QTemporaryDir cfgDir;
    Settings cfg("buttons", cfgDir.path());
    ScpiServer scpi;
    ScriptService service(&scpi);
    QWidget window;
    ScriptsMenu menu(&service, &cfg, [] { return QString(); }, &window);
    const QString own = ScriptLibrary::ownDir(cfg.configDir());
    QDir().mkpath(own);
    const QString a = QDir(own).filePath("a.py"), b = QDir(own).filePath("b.py");
    for (const QString &p : { a, b })
    {
      QFile f(p);
      check(f.open(QIODevice::WriteOnly) && f.write("print(1)\n") > 0, "wrote " + p);
    }
    int changed = 0;
    QObject::connect(&menu, &ScriptsMenu::buttonsChanged, [&] { ++changed; });
    ScriptLibrary lib(&cfg);
    lib.setOnToolbar(a, true);
    lib.setShortcut(b, "Ctrl+Alt+7");
    menu.updateButtons();
    QStringList bar, keys;
    for (const QAction *x : menu.buttons())
    {
      if (x->property(ScriptsMenu::kToolbarProperty).toBool())
        bar << x->text();
      if (!x->shortcut().isEmpty())
        keys << x->text() + "=" + x->shortcut().toString(QKeySequence::PortableText);
    }
    check(changed == 1 && bar == QStringList{ "a" } && keys == QStringList{ "b=Ctrl+Alt+7" },
          "buttons: a on the toolbar, b by its key: " + bar.join(',') + " / " + keys.join(','));
    check(window.actions().size() == 2, "buttons: their keys work in the window");
    lib.setOnToolbar(a, false);
    lib.setShortcut(b, QString());
    menu.updateButtons();
    check(menu.buttons().isEmpty() && window.actions().isEmpty(), "buttons: gone again");
  }

  // the form: a field per argument, Run waits for the required ones
  {
    ScriptArgs a;
    a.description = "Sweeps.\n\nMore.";
    ScriptArgs::Param psuParam{ "psu", "--psu", ScriptArgs::Device, "", "the supply", {}, true };
    psuParam.deviceKind = "supply";
    ScriptArgs::Param meterParam{ "vmeter", "--vmeter", ScriptArgs::Device, "", "", {}, false };
    meterParam.deviceKind = "meter";
    meterParam.label = "Voltmeter";
    a.params << psuParam << meterParam
             << ScriptArgs::Param{ "stop", "--stop", ScriptArgs::Float, "0.8", "V", {}, false }
             << ScriptArgs::Param{ "shape", "--shape", ScriptArgs::Choice, "SIN", "", { "SIN", "SQU" }, false }
             << ScriptArgs::Param{ "log", "--log", ScriptArgs::Switch, "0", "", {}, false };
    const QList<ScriptArgs::Instrument> devices = {
      { "SIM_T", "Thermometer", true, false, false },
      { "NETZTEIL", "Netzteil", true, true, false },
      { "OLD_PSU", "Old supply", false, true, false },
      { "GEN", "Generator", true, false, true },
    };
    ScriptArgsDialog dlg("sweep", a, { { "stop", "1.2" } }, devices, false, false);
    auto *psu = qobject_cast<QComboBox *>(dlg.field("psu"));
    auto *vmeter = qobject_cast<QComboBox *>(dlg.field("vmeter"));
    auto *stop = qobject_cast<QLineEdit *>(dlg.field("stop"));
    auto *shape = qobject_cast<QComboBox *>(dlg.field("shape"));
    auto *log = qobject_cast<QCheckBox *>(dlg.field("log"));
    auto *run = dlg.findChild<QDialogButtonBox *>()->buttons().value(0);
    for (QAbstractButton *b : dlg.findChild<QDialogButtonBox *>()->buttons())
      if (dlg.findChild<QDialogButtonBox *>()->buttonRole(b) == QDialogButtonBox::AcceptRole)
        run = b;
    check(psu && psu->count() == 1 && psu->currentText() == "Netzteil" && psu->currentData() == "NETZTEIL",
          "form: only the connected supply, by name, chosen");
    check(vmeter && vmeter->count() == 3 && vmeter->currentText() == "(none)" && vmeter->itemText(1) == "Thermometer",
          "form: a meter, optional: none, then all but the generator");
    const QLabel *vlabel = qobject_cast<QLabel *>(dlg.findChild<QFormLayout *>()->labelForField(vmeter->parentWidget()));
    check(vlabel && vlabel->text() == "Voltmeter", "form: the script's label");
    check(stop && stop->text() == "1.2" && shape && !shape->isEditable() && log, "form: the last value, choices, a box");
    stop->setText("1.2.3");
    check(!run->isEnabled(), "form: not a number, Run waits");
    stop->setText("2,5");
    log->setChecked(true);
    const QMap<QString, QString> v = dlg.values();
    check(run->isEnabled() && v.value("psu") == "NETZTEIL" && v.value("vmeter").isEmpty() && v.value("stop") == "2,5"
            && v.value("shape") == "SIN" && v.value("log") == "1",
          "form: the values");
    check(a.arguments(v) == QStringList({ "--psu", "NETZTEIL", "--stop", "2.5", "--shape", "SIN", "--log" }),
          "form: the command line " + a.arguments(v).join(' '));
    auto *outputs = dlg.findChild<QCheckBox *>();
    check(!dlg.outputs(), "form: outputs not allowed yet");
    for (QCheckBox *box : dlg.findChildren<QCheckBox *>())
      if (box->text().startsWith("It may set"))
        outputs = box;
    outputs->setChecked(true);
    check(dlg.outputs(), "form: the outputs tick");

    // a device last chosen, not connected now: kept and said; a required one with none waits
    ScriptArgs b;
    b.params << psuParam;
    ScriptArgsDialog gone("x", b, { { "psu", "OLD_PSU" } }, devices, false);
    auto *gonePsu = qobject_cast<QComboBox *>(gone.field("psu"));
    check(gonePsu->currentData() == "OLD_PSU" && gonePsu->currentText().contains("not connected"),
          "form: the last device, not connected: " + gonePsu->currentText());
    // a long help wraps and shows whole
    ScriptArgs c;
    c.params << ScriptArgs::Param{ "resistor", "--resistor", ScriptArgs::Float, "0",
                                   QString("the series resistor in ohm: with --vmeter the current is (U supply - U diode) / R, ").repeated(3),
                                   {}, false };
    ScriptArgsDialog longHelp("x", c, {}, {}, false);
    longHelp.show();
    QCoreApplication::processEvents();
    bool whole = false;
    for (const QLabel *l : longHelp.findChildren<QLabel *>())
      if (l->text().startsWith("the series"))
        whole = l->height() >= l->heightForWidth(l->width()) && l->heightForWidth(l->width()) > l->fontMetrics().height() * 2;
    check(whole, "form: a long help shows whole");
    ScriptArgsDialog none("x", b, {}, {}, false);
    check(none.values().value("psu").isEmpty(), "form: no supply, none chosen");
  }

  // an example by the first line of its docstring
  {
    QTemporaryDir d;
    QFile f(d.filePath("bode.py"));
    check(f.open(QIODevice::WriteOnly) && f.write("#!/usr/bin/env python3\n# Copyright\n\"\"\"Bode plot (magnitude) of a filter: the generator sweeps\nmore\"\"\"\n") > 0,
          "wrote bode.py");
    f.close();
    QFile g(d.filePath("plain.py"));
    check(g.open(QIODevice::WriteOnly) && g.write("import qtdmm\n") > 0, "wrote plain.py");
    g.close();
    check(ScriptLibrary::titleOf(f.fileName()) == "Bode plot (magnitude) of a filter" && ScriptLibrary::titleOf(g.fileName()).isEmpty(),
          "title from the docstring: " + ScriptLibrary::titleOf(f.fileName()));
  }

  // no argparse: one line for the command line, kept in the values
  {
    ScriptArgsDialog line("x", ScriptArgs(), { { ScriptArgsDialog::kCommandLine, "-n 3" } }, {}, false);
    auto *edit = qobject_cast<QLineEdit *>(line.field(ScriptArgsDialog::kCommandLine));
    check(edit && edit->text() == "-n 3", "no form: the line with the last arguments");
    edit->setText("--name \"a b\"");
    check(line.values().value(ScriptArgsDialog::kCommandLine) == "--name \"a b\"", "no form: the line in the values");
  }

  // the editor's toolbar: fixed, Device with the devices
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor3", cfgDir.path());
    ScriptEditor editor(&cfg, [](const QString &, auto started) { started(nullptr); },
                        [] { return QStringList{ "SIMPSU" }; }, nullptr);
    auto *bar = editor.findChild<QToolBar *>("ScriptToolBar");
    QStringList withMenu;
    for (QAction *a : bar->actions())
      if (a->menu())
        withMenu << QString(a->text()).remove('&');
    check(bar && !bar->isMovable() && withMenu == QStringList{ "Device" },
          "editor toolbar: not movable, Device with a menu " + withMenu.join(','));
    editor.setToolButtonStyle(Qt::ToolButtonIconOnly);
    check(bar->toolButtonStyle() == Qt::ToolButtonIconOnly, "editor toolbar: the window's style");
  }

  // the results window: dB beside V on an axis of its own, short numbers,
  // the table's log axes
  {
    ResultTable table;
    ResultsWidget results(&table);
    table.setColumns({ "f[Hz]", "Vout[V]", "Gain[dB]" });
    table.addRow({ 177.82794, 0.70710678, -3.0103 });
    ResultPlot *plot = results.plot();
    check(plot->curveCount() == 2 && plot->rightCurveCount() == 1, "results: dB on the right axis");
    table.setColumns({ "U[V]", "U2[V]" });
    check(plot->rightCurveCount() == 0, "results: one unit, one axis");
    auto *view = results.findChild<QTableView *>();
    table.addRow({ 177.82794, -0.043213055 });
    check(view && view->model()->index(0, 0).data().toString() == "177.828"
            && view->model()->index(0, 1).data().toString() == "-0.0432131",
          "results: six digits " + view->model()->index(0, 0).data().toString());
    table.setLogX(true);
    check(plot->logX() && !plot->logY(), "results: the table's log X in the plot");
    plot->setLogY(true);
    check(table.logY(), "results: the menu's log Y in the table");
    // the menu's "Data": saving only with a project, the file named by the table
    auto dataTexts = [&results](const std::function<void()> &save)
    {
      QMenu menu;
      results.addMenuActions(&menu, save);
      QStringList texts;
      for (QAction *a : menu.actions())
        if (a->menu())
          for (QAction *entry : a->menu()->actions())
            texts << QString(entry->text()).remove('&');
      return texts;
    };
    check(dataTexts({}) == QStringList{ "Export...", "Clear table" }, "results: no save without a project");
    check(dataTexts([] {}) == QStringList{ "Save (with picture)", "Export...", "Clear table" }, "results: save with a project");
    check(results.fileBase() == "results", "results: file name without a name");
    table.setName("1N4148 a/b");
    check(results.fileBase() == "1N4148 a_b", "results: the file takes the table's name " + results.fileBase());
    const QString csv = dir.filePath("table.csv");
    QString error;
    check(results.writeTable(csv, &error) && QFileInfo(csv).size() > 10, "results: the table written " + error);
    // narrow: the table above the graph, whole; wide: side by side
    table.setColumns({ "f[Hz]", "Vout[V]", "Gain[dB]" });
    results.resize(440, 500);
    results.show();
    QCoreApplication::processEvents();
    check(results.orientation() == Qt::Vertical && view->width() > 300,
          QString("results: narrow, one above the other, table %1 px of %2, vertical %3").arg(view->width()).arg(results.width()).arg(results.orientation() == Qt::Vertical));
    results.resize(1200, 500);
    QCoreApplication::processEvents();
    check(results.orientation() == Qt::Horizontal && view->width() > 250,
          QString("results: wide, side by side, table %1 px").arg(view->width()));
  }

  // with python3: a script that fails, its traceback a link to the line
  if (!package.isEmpty() && !ScriptRunner::defaultInterpreter().isEmpty())
  {
    QTemporaryDir cfgDir;
    Settings cfg("editor2", cfgDir.path());
    ScriptRunner runner;
    runner.setPackageDir(package);
    ScriptEditor editor(&cfg, [&](const QString &p, auto started) { started(runner.start(p) ? &runner : nullptr); },
                        [] { return QStringList(); }, nullptr);
    const QString file = dir.filePath("fails.py");
    {
      QFile g(file);
      check(g.open(QIODevice::WriteOnly) && g.write("x = 1\ny = 1 / 0\n") > 0, "wrote fails.py");
    }
    editor.open(file);
    bool done = false;
    QObject::connect(&runner, &ScriptRunner::finished, [&] { done = true; });
    editor.run();
    check(waitFor([&] { return done; }, 10000), "failing script ended");
    QCoreApplication::processEvents();
    const QString html = editor.currentOutput()->toHtml();
    check(html.contains("href=\"line:2\"") && editor.currentOutput()->toPlainText().contains("ZeroDivisionError"),
          "traceback: the line as a link line:2");
    editor.close();
  }

  if (failed)
    qWarning() << failed << "check(s) failed";
  else
    qInfo() << "all checks passed";
  return failed ? 1 : 0;
}
