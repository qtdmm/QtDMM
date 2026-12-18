// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation.h"

#include "automation/core/blockregistry.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

// outside the namespace: Q_INIT_RESOURCE declares the init functions
static void initAutomationResources()
{
  Q_INIT_RESOURCE(automation);
  Q_INIT_RESOURCE(automation_i18n);
}

namespace Automation
{
void initResources()
{
  initAutomationResources();
}

void installTranslator(QObject *parent)
{
  auto *translator = new QTranslator(parent);
  if (translator->load(QLocale(), "automation", "_", ":/automation/i18n"))
    QCoreApplication::installTranslator(translator);
}

QStringList loadBlockSets(BlockRegistry &registry)
{
  QStringList errors;
  for (const char *set : { ":/automation/blocks/standard.json", ":/automation/blocks/qtdmm.json" })
  {
    QString error;
    if (!registry.load(set, &error))
      errors << QString("%1: %2").arg(set, error);
  }
  return errors;
}
}
