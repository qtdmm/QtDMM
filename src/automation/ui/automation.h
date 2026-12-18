// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>

class BlockRegistry;
class QObject;

/// What a program needs to host the automation editor (library
/// qtdmm_automation_ui): its resources, its translations, the block sets.
/// The editor's own main() uses it, and QtDMM will.
namespace Automation
{
/// Registers the block sets, samples, pictures and translations of the
/// static library; call once before anything else from it.
void initResources();

/// Installs the editor's translations (blocks and windows) for the
/// user's language, owned by \a parent. Qt's own are the host's job.
void installTranslator(QObject *parent);

/// The block sets shipped with the editor, loaded into \a registry.
/// Returns one "set: error" line per set that did not load.
QStringList loadBlockSets(BlockRegistry &registry);
}
