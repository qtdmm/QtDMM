// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reads and presses what a program shows on a Mac, through the
// accessibility interface. For mac_update.sh:
//
//   osascript -l JavaScript mac_ui.js list <pid>
//   osascript -l JavaScript mac_ui.js press <pid> <button>
function run(argv) {
  const [what, pid, button] = argv;
  const found = Application("System Events").processes.whose({ unixId: Number(pid) });
  if (!found.length)
    throw new Error("no process " + pid);
  const read = (element, name) => {
    try { return String(element[name]() || ""); } catch (e) { return ""; }
  };
  const lines = [];
  for (const window of found[0].windows()) {
    lines.push("window: " + read(window, "name"));
    for (const element of window.entireContents()) {
      const role = read(element, "role");
      if (role !== "AXButton" && role !== "AXStaticText")
        continue;
      const texts = ["name", "title", "description", "value"].map(n => read(element, n)).filter(t => t);
      if (what === "press" && role === "AXButton" && texts.includes(button)) {
        element.actions.byName("AXPress").perform();
        return "pressed";
      }
      if (texts.length)
        lines.push(role + ": " + [...new Set(texts)].join(" | "));
    }
  }
  if (what === "press")
    throw new Error("no button " + button);
  return lines.join("\n");
}
