// Copyright (c) 2001 Matthias Toussaint
// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// MainWindow: the logic nodes' editors and what they can choose from.

#include "ui/mainwindow.h"

#include "automation/ui/newscriptdlg.h"
#include "core/applog.h"
#include "core/devicelibrary.h"
#include "core/photostore.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/sampletypes.h"
#include "core/settings.h"
#include "core/siprefix.h"
#include "device/devicetype.h"
#include "device/metersetup.h"
#include "logic/formulanode.h"
#include "logic/generatornode.h"
#include "logic/integralnode.h"
#include "logic/legacynodes.h"
#include "logic/scriptnode.h"
#include "logic/setpointnode.h"
#include "recording/recordingfile.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/profiles.h"
#include "service/scpiserver.h"
#include "service/scriptlibrary.h"
#include "service/scriptservice.h"
#include "ui/devicesidebar.h"
#include "ui/dialogs/adddevicedlg.h"
#include "ui/dialogs/generatornodedlg.h"
#include "ui/dialogs/integralnodedlg.h"
#include "ui/dialogs/scriptnodedlg.h"
#include "ui/dialogs/simgennodedlg.h"
#include "ui/dialogs/simloadnodedlg.h"
#include "ui/dialogs/simpsunodedlg.h"
#include "ui/dialogs/simrelaynodedlg.h"
#include "ui/instancewidget.h"
#include "ui/labplot.h"
#include "ui/mdiarranger.h"
#include "ui/plaintext.h"
#include "ui/scriptsmenu.h"
#include "ui/settings/alarmprefs.h"
#include "ui/shortcuts.h"
#include "ui/valuemenu.h"
#include "ui/views/graphautofill.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QRegularExpression>
#include <QtGui>
#include <QtWidgets>

#include <memory>

QList<FormulaNodeDlg::Choice> MainWindow::formulaChoices(const QString &id) const
{
  QList<FormulaNodeDlg::Choice> out;
  for (const MyDevice &device : m_wid->devices()->list())
  {
    if (device.id == id)
      continue;
    FormulaNodeDlg::Choice c;
    c.source = "device:" + device.id;
    c.name = device.name;
    const MeterController *ctl = m_session->controller(c.source);
    c.connected = ctl != nullptr;
    // not connected: its values by number, units unknown; a calculated
    // one: its outputs as set. DMM/number-of-values is the frames per
    // reading, not the values: the model's count (MeterSetup)
    std::unique_ptr<LogicNode> node = nodeOf(device.keys);
    // a node by its kind, as on the tiles of Add device
    if (node)
      c.icon = node->type() == QLatin1String(IntegralNode::kType) ? QStringLiteral("qtdmm-integration")
               : node->type() == QLatin1String(ScriptNode::kType)  ? QStringLiteral("text-x-python")
               : node->type() == QLatin1String(SetpointNode::kType) ? QStringLiteral("qtdmm-setpoint")
               : node->type() == QLatin1String(SimLoadNode::kType)   ? QStringLiteral("qtdmm-load")
               : node->type() == QLatin1String(SimRelayNode::kType)  ? QStringLiteral("qtdmm-relay")
               : node->type() == QLatin1String(GeneratorNode::kType) || node->type() == QLatin1String(SimPsuNode::kType)
                   || node->type() == QLatin1String(SimGenNode::kType)
                 ? QStringLiteral("qtdmm-simulated")
                 : QStringLiteral("qtdmm-calculated");
    const QList<LogicNode::Output> outputs = node ? node->outputs() : QList<LogicNode::Output>();
    const int count = ctl ? ctl->valueCount() : node ? int(outputs.size())
                                                     : qBound(1, MeterSetup::fromKeys(device.keys).valueCount, kMaxValues);
    for (int i = 0; i < count && i < kMaxValues; ++i)
    {
      QString value = ctl ? ctl->valueName(i) : QString();
      if (value.isEmpty() && node)
        value = outputs[i].name;
      c.values << (value.isEmpty() ? tr("value %1").arg(i + 1) : value);
      c.units << (ctl ? ctl->lastReading(i).baseUnit : node ? SiPrefix::split(outputs[i].unit).baseUnit : QString());
    }
    // the same name more than once (four "Voltage DC (V)"): told apart by number
    const QStringList names = c.values;
    for (int i = 0; i < c.values.size(); ++i)
      if (names.count(names[i]) > 1)
        c.values[i] = QStringLiteral("%1 · %2").arg(tr("value %1").arg(i + 1), names[i]);
    out << c;
  }
  return out;
}

QList<SetpointNodeEditor::Target> MainWindow::setpointTargets() const
{
  QList<SetpointNodeEditor::Target> out;
  for (const MyDevice &device : m_wid->devices()->list())
  {
    SetpointNodeEditor::Target t;
    t.source = "device:" + device.id;
    t.name = device.name;
    const MeterController *ctl = m_session->controller(t.source);
    const NodeRunner *runner = ctl ? NodeRunner::of(ctl) : nullptr;
    PowerSupply *supply = ctl ? ctl->powerSupply() : nullptr;
    FunctionGenerator *generator = ctl ? ctl->functionGenerator() : nullptr;
    ElectronicLoad *load = ctl ? ctl->electronicLoad() : nullptr;
    if (runner && !supply && !generator)
    {
      supply = runner->node()->powerSupply();
      generator = runner->node()->functionGenerator();
      load = runner->node()->electronicLoad();
    }
    std::unique_ptr<LogicNode> node = nodeOf(device.keys);
    if (node)
    {
      // a simulated supply, generator or load: also when it is not open
      const bool psu = node->type() == QLatin1String(SimPsuNode::kType);
      const bool gen = node->type() == QLatin1String(SimGenNode::kType);
      t.load = node->type() == QLatin1String(SimLoadNode::kType);
      if (!psu && !gen && !t.load)
        continue;
      if (const auto *sim = dynamic_cast<const SimLoadNode *>(node.get()))
        t.quantity = SetpointNode::loadQuantities().value(int(sim->mode()));
      t.simulated = true;
      t.generator = gen;
    }
    else if (supply || generator || load)
    {
      t.generator = generator && !supply;
      t.load = load && !supply && !generator;
    }
    else
    {
      // not open: by the kind of its model
      const DeviceType::Type type = DeviceType::of(MeterSetup::fromKeys(device.keys).info);
      if (type != DeviceType::PowerSupply && type != DeviceType::FunctionGenerator && type != DeviceType::ElectronicLoad)
        continue;
      t.generator = type == DeviceType::FunctionGenerator;
      t.load = type == DeviceType::ElectronicLoad;
    }
    if (supply)
      for (int ch = 0; ch < supply->channelCount(); ++ch)
        t.channels << supply->channel(ch).name;
    else if (generator)
      for (int ch = 0; ch < generator->channelCount(); ++ch)
        t.channels << generator->channel(ch).name;
    else if (load)
    {
      for (int ch = 0; ch < load->channelCount(); ++ch)
        t.channels << load->channel(ch).name;
      t.quantity = SetpointNode::loadQuantities().value(int(load->state(0).mode()));
    }
    out << t;
  }
  return out;
}

std::unique_ptr<LogicNode> MainWindow::nodeOf(const QVariantMap &keys, QString *why) const
{
  if (keys.contains("Node/json"))
    return LogicNode::fromJsonText(keys.value("Node/json").toString());
  if (LegacyNodes::isLegacy(keys))
    return LegacyNodes::fromKeys(keys, [this](const QString &v) { return m_session->sourceOfVariable(v); }, why);
  return nullptr;
}

NodeEditor *MainWindow::makeNodeEditor(const QString &type, const QString &id, const LogicNode *stored,
                                       const QString &name, const ValueRef &input)
{
  if (type == QLatin1String(IntegralNode::kType))
  {
    auto *editor = new IntegralNodeEditor;
    editor->setSources(formulaChoices(id));
    // one open: where it is now, and setting it to 0
    if (!id.isEmpty())
      if (MeterController *ctl = m_session->controller("device:" + id); NodeRunner::of(ctl))
        editor->setState([this, id]() -> std::optional<Reading>
                         {
                           const MeterController *c = m_session->controller("device:" + id);
                           return c && c->lastReading().msecs > 0 ? std::optional(c->lastReading()) : std::nullopt;
                         },
                         [this, id]
                         {
                           if (NodeRunner *runner = NodeRunner::of(m_session->controller("device:" + id)))
                             runner->reset();
                         });
    const auto *integral = dynamic_cast<const IntegralNode *>(stored);
    IntegralNode fresh;
    if (!input.source.isEmpty())
      fresh.setInputs({ input });
    editor->load(name, integral ? *integral : fresh);
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(SetpointNode::kType))
  {
    auto *editor = new SetpointNodeEditor;
    editor->setSources(formulaChoices(id));
    const auto *setpoint = dynamic_cast<const SetpointNode *>(stored);
    SetpointNode fresh;
    if (!input.source.isEmpty())
      fresh.setInputs({ input });
    editor->load(name, setpoint ? *setpoint : fresh);
    editor->setTargets(setpointTargets());
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(ScriptNode::kType))
  {
    auto *editor = new ScriptNodeEditor;
    editor->setChoices(formulaChoices(id));
    editor->setHost(scriptNodeHost());
    const auto *script = dynamic_cast<const ScriptNode *>(stored);
    if (script)
      editor->load(name, *script);
    else
      editor->load(name, ScriptNode());
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(GeneratorNode::kType))
  {
    auto *editor = new GeneratorNodeEditor;
    const auto *generator = dynamic_cast<const GeneratorNode *>(stored);
    editor->load(name, generator ? *generator : GeneratorNode());
    return editor;
  }

  if (type == QLatin1String(SimRelayNode::kType))
  {
    auto *editor = new SimRelayNodeEditor;
    if (const auto *card = dynamic_cast<const SimRelayNode *>(stored))
      editor->load(name, *card);
    else
      editor->load(name, SimRelayNode());
    return editor;
  }

  if (type == QLatin1String(SimLoadNode::kType))
  {
    auto *editor = new SimLoadNodeEditor;
    // no copy: the node keeps its load
    if (const auto *load = dynamic_cast<const SimLoadNode *>(stored))
      editor->load(name, *load);
    else
      editor->load(name, SimLoadNode());
    return editor;
  }

  if (type == QLatin1String(SimPsuNode::kType))
  {
    auto *editor = new SimPsuNodeEditor;
    const auto *supply = dynamic_cast<const SimPsuNode *>(stored);
    // no copy: the node keeps its supply
    if (supply)
      editor->load(name, *supply);
    else
      editor->load(name, SimPsuNode());
    return editor;
  }

  if (type == QLatin1String(SimGenNode::kType))
  {
    auto *editor = new SimGenNodeEditor;
    // no copy: the node keeps its generator
    const auto *generator = dynamic_cast<const SimGenNode *>(stored);
    if (generator)
      editor->load(name, *generator);
    else
      editor->load(name, SimGenNode());
    return editor;
  }

  auto *editor = new FormulaNodeEditor;
  editor->setChoices(formulaChoices(id));
  editor->setCurrent([this](const ValueRef &ref) -> std::optional<Reading>
  {
    const MeterController *ctl = m_session->controller(ref.source);
    if (!ctl)
      return std::nullopt;
    const Reading r = ctl->lastReading(ref.id);
    return r.msecs > 0 ? std::optional(r) : std::nullopt;
  });
  const auto *formula = dynamic_cast<const FormulaNode *>(stored);
  editor->load(name, formula ? *formula : FormulaNode());
  // the inputs of the calculated values of My devices, for loops
  if (!id.isEmpty())
    editor->setLoopCheck(loopCheck(id));
  return editor;
}

ScriptNodeEditor::Host MainWindow::scriptNodeHost()
{
  ScriptService *service = m_session->host()->scripts();
  Settings *settings = m_wid->settings();
  ScriptNodeEditor::Host host;
  // the project's scripts and one's own; of blocks only logic nodes
  host.scripts = [settings]
  {
    // a logic node block in them (R29-03)
    const auto isNode = [](const QString &blocks)
    {
      QFile f(blocks);
      return f.open(QIODevice::ReadOnly) && f.readAll().contains("\"qtdmm_node\"");
    };
    // an x.py changed by hand runs as it is: listed as itself, not as blocks
    const auto ofBlocks = [&isNode](const ScriptLibrary::Entry &e)
    {
      return isNode(e.blocks) && (!QFileInfo::exists(e.path) || ScriptLibrary::isGeneratedFromBlocks(e.path));
    };
    QList<ScriptNodeEditor::Script> out;
    for (const ScriptLibrary::Entry &e : ScriptLibrary::list(ProjectFolder::current(), settings->configDir()))
      if (e.origin != ScriptLibrary::Example && (e.blocks.isEmpty() || ofBlocks(e)))
      {
        // blocks: their x.py, written before the node starts
        QStringList shown { e.name };
        if (!e.blocks.isEmpty())
          shown << tr("blocks");
        if (e.origin == ScriptLibrary::Project)
          shown << tr("project");
        out << ScriptNodeEditor::Script { shown.join(QStringLiteral(" \u00b7 ")), e.path };
      }
    return out;
  };
  host.create = [this, settings](QWidget *parent, const QString &nodeName) -> QString
  {
    // blocks or Python, the tiles of a new script
    NewScriptDlg how(parent);
    if (how.exec() != QDialog::Accepted)
      return QString();
    const bool blocks = how.choice() == NewScriptDlg::Blocks;
    // Python: a template and a name; the name follows the template until typed in
    QDialog dlg(parent);
    dlg.setWindowTitle(tr("New logic node script"));
    auto *kind = new QComboBox(&dlg);
    for (const ScriptNode::Template &t : ScriptNode::templates())
      kind->addItem(t.title, QStringList { t.file, t.name });
    kind->setVisible(!blocks);
    const QString dir = m_scriptsMenu ? m_scriptsMenu->targetDir() : ScriptLibrary::ownDir(settings->configDir());
    // the name: the node's, else the template's; one not taken yet (R2-4)
    const auto fileBase = [dir](const QString &n) { return QDir(dir).filePath(QString(n).replace(QRegularExpression("[^\\w.-]+"), "_")); };
    const auto taken = [fileBase](const QString &n)
    {
      return QFileInfo::exists(fileBase(n) + ".py") || QFileInfo::exists(fileBase(n) + ".blocks.json");
    };
    const auto free = [taken](const QString &n)
    {
      QString out = n;
      for (int i = 2; taken(out) && i < 1000; ++i)
        out = QString("%1_%2").arg(n).arg(i);
      return out;
    };
    auto *nameEdit = new QLineEdit(&dlg);
    const QString fromNode = nodeName.trimmed();
    nameEdit->setText(free(!fromNode.isEmpty() ? fromNode : blocks ? tr("logic_node") : kind->currentData().toStringList().value(1)));
    QObject::connect(kind, &QComboBox::currentIndexChanged, nameEdit, [kind, nameEdit, fromNode, free]
    {
      if (!nameEdit->isModified() && fromNode.isEmpty())
        nameEdit->setText(free(kind->currentData().toStringList().value(1)));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto *form = new QFormLayout(&dlg);
    if (!blocks)
      form->addRow(tr("&Template:"), kind);
    form->addRow(tr("&Name of the script:"), nameEdit);
    form->addRow(buttons);
    const QString name = dlg.exec() == QDialog::Accepted ? nameEdit->text().trimmed() : QString();
    if (name.isEmpty())
      return QString();
    QDir().mkpath(dir);
    const QString base = fileBase(name);
    // blocks: x.blocks.json with the start block; the node runs its x.py, written before it starts
    const QString path = base + ".py";
    const QString file = blocks ? base + ".blocks.json" : path;
    if (QFileInfo::exists(path) || QFileInfo::exists(base + ".blocks.json"))
    {
      QMessageBox::warning(parent, tr("New logic node script"), plainText(tr("%1 exists already.").arg(QDir::toNativeSeparators(file))));
      return QString();
    }
    const QByteArray text = blocks ? ScriptNode::blocksTemplate().toUtf8()
                                   : ScriptNode::templateScript(kind->currentData().toStringList().value(0)).toUtf8();
    if (!SafeFile::write(file, text))
    {
      QMessageBox::warning(parent, tr("New logic node script"), plainText(tr("Could not save %1.").arg(QDir::toNativeSeparators(file))));
      return QString();
    }
    ScriptLibrary(settings).trust(file);   // written here: no question about where it comes from
    if (blocks)
      ScriptLibrary(settings).trust(path);
    return path;
  };
  host.edit = [this](const QString &path) -> bool
  {
    // a script of blocks: the blocks, not the Python written from them
    // (also when x.py is not written yet)
    const QString blocks = path.endsWith(".py") ? path.chopped(3) + QStringLiteral(".blocks.json") : QString();
    const bool ofBlocks = !blocks.isEmpty() && QFileInfo::exists(blocks)
                          && (!QFileInfo::exists(path) || ScriptLibrary::isGeneratedFromBlocks(path));
    const QString target = ofBlocks ? blocks : path;
    // a modal dialog (the node's settings) takes all input: the editor
    // opens once it is closed
    // opens once it is closed, only the script asked for last (R2-2)
    if (auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
    {
      const bool hooked = modal->property("qtdmm_scriptToEdit").isValid();
      modal->setProperty("qtdmm_scriptToEdit", target);
      if (!hooked)
      {
        QPointer<ScriptsMenu> menu = m_scriptsMenu;
        QPointer<QDialog> dlg = modal;
        connect(modal, &QDialog::finished, this, [menu, dlg]
        {
          if (menu && dlg)
            menu->edit(dlg->property("qtdmm_scriptToEdit").toString());
        }, Qt::SingleShotConnection);
      }
      return false;
    }
    if (m_scriptsMenu)
      m_scriptsMenu->edit(target);
    return true;
  };
  host.isTrusted = [service, settings](const QString &path) { return ScriptLibrary(settings).isTrusted(service->entryOf(path)); };
  host.trust = [settings](const QString &path) { ScriptLibrary(settings).trust(path); };
  host.wasTrusted = [settings](const QString &path) { return ScriptLibrary(settings).wasTrusted(path); };
  host.mayUseOutputs = [settings](const QString &path) { return ScriptLibrary(settings).mayUseOutputs(path); };
  host.setMayUseOutputs = [settings](const QString &path, bool on) { ScriptLibrary(settings).setMayUseOutputs(path, on); };
  return host;
}

std::function<bool(const QList<ValueRef> &)> MainWindow::loopCheck(const QString &id) const
{
  // the inputs of the calculated values of My devices
  const QString source = "device:" + id;
  return [this, source](const QList<ValueRef> &inputs)
  {
    return LogicNode::makesLoop(source, inputs, [this](const QString &s) -> QList<ValueRef>
    {
      const std::optional<MyDevice> d = m_wid->devices()->find(s.mid(int(qstrlen("device:"))));
      const std::unique_ptr<LogicNode> n = d ? nodeOf(d->keys) : nullptr;
      return n ? n->inputs() : QList<ValueRef>();
    });
  };
}

std::optional<QVariantMap> MainWindow::editNode(const QString &id, const QVariantMap &keys, QString *name)
{
  QString why;
  std::unique_ptr<LogicNode> stored = nodeOf(keys, &why);
  // a calculated value of before naming a device no longer there: set up anew
  if (!stored && LegacyNodes::isLegacy(keys))
    QMessageBox::warning(this, *name, plainText(tr("%1\nSet up its formula anew.").arg(why)));
  const QString type = stored ? stored->type() : QString::fromLatin1(FormulaNode::kType);
  const QString title = type == QLatin1String(IntegralNode::kType)    ? tr("Integral")
                        : type == QLatin1String(ScriptNode::kType)    ? tr("Logic node")
                        : type == QLatin1String(SetpointNode::kType)  ? tr("Setpoint")
                        : type == QLatin1String(GeneratorNode::kType) ? tr("Simulated values")
                        : type == QLatin1String(SimPsuNode::kType)    ? tr("Power supply")
                        : type == QLatin1String(SimGenNode::kType)    ? tr("Function generator")
                        : type == QLatin1String(SimLoadNode::kType)   ? tr("Electronic load")
                        : type == QLatin1String(SimRelayNode::kType)  ? tr("Relay card")
                                                                       : tr("Calculated value");
  NodeDlg dlg(makeNodeEditor(type, id, stored.get(), *name), title, this);
  dlg.resize(type == QLatin1String(GeneratorNode::kType) ? QSize(760, 360)
             : type == QLatin1String(SimPsuNode::kType) ? QSize(720, 560)
             : type == QLatin1String(SimGenNode::kType) ? QSize(820, 640)
             : type == QLatin1String(SimLoadNode::kType) ? QSize(560, 360)
             : type == QLatin1String(SimRelayNode::kType) ? QSize(640, 560)
             : type == QLatin1String(ScriptNode::kType) ? QSize(680, 680)
             : type == QLatin1String(SetpointNode::kType) ? QSize(640, 560)
                                                         : QSize(640, 480));
  if (dlg.exec() != QDialog::Accepted)
    return std::nullopt;
  *name = dlg.editor()->name();
  return QVariantMap { { "DMM/model", dlg.editor()->model() }, { "Node/json", dlg.editor()->logicNode()->toJsonText() } };
}

void MainWindow::addNode(const QString &type, const ValueRef &input)
{
  addDevice(type == QLatin1String(GeneratorNode::kType) ? AddDeviceDlg::Simulated
            : type == QLatin1String(SimPsuNode::kType)  ? AddDeviceDlg::SimulatedPsu
            : type == QLatin1String(SimGenNode::kType)  ? AddDeviceDlg::SimulatedGen
            : type == QLatin1String(SimLoadNode::kType) ? AddDeviceDlg::SimulatedLoad
            : type == QLatin1String(SimRelayNode::kType) ? AddDeviceDlg::SimulatedRelay
            : type == QLatin1String(IntegralNode::kType) ? AddDeviceDlg::Integral
            : type == QLatin1String(ScriptNode::kType)  ? AddDeviceDlg::Scripted
            : type == QLatin1String(SetpointNode::kType) ? AddDeviceDlg::Setpoint
                                                          : AddDeviceDlg::Calculated,
            input);
}
