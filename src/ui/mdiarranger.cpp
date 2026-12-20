// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/mdiarranger.h"

#include <QApplication>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QRubberBand>
#include <QScrollBar>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace
{
constexpr int kGap = 6;              // between windows and at the edges
constexpr double kAspect = 1.75;     // width/height an instrument face looks right at
constexpr double kMaxFrontShare = 0.6;   // of the height, for all rows of fronts with controls above a graph
constexpr double kMaxWantedShare = 0.9;  // the same when the person unfolded them
constexpr int kTableMinWidth = 260;
constexpr int kGrip = 4;             // a divider can be taken this far into the windows

using Node = MdiArranger::Node;

Node leafNode(int leaf)
{
  Node n;
  n.leaf = leaf;
  return n;
}

Node splitNode(Qt::Orientation orient, std::vector<Node> kids, std::vector<double> ratios = {})
{
  if (kids.size() == 1)
    return kids.front();
  Node n;
  n.orient = orient;
  n.kids = std::move(kids);
  n.ratios = ratios.empty() ? std::vector<double>(n.kids.size(), 1.0 / n.kids.size()) : std::move(ratios);
  return n;
}

// the same splits with the same leaves, whatever the ratios
bool sameShape(const Node &a, const Node &b)
{
  return a.leaf == b.leaf && a.kids.size() == b.kids.size() && (a.isLeaf() || a.orient == b.orient)
         && std::equal(a.kids.cbegin(), a.kids.cend(), b.kids.cbegin(), sameShape);
}

// leaf i becomes map[i]
void remapLeaves(Node &n, const QList<int> &map)
{
  if (n.isLeaf())
    n.leaf = map.value(n.leaf, -1);
  for (Node &k : n.kids)
    remapLeaves(k, map);
}

// the window at index @p removed is gone: the ones after it move up
void shiftLeaves(Node &n, int removed)
{
  if (n.leaf > removed)
    --n.leaf;
  for (Node &k : n.kids)
    shiftLeaves(k, removed);
}

// the split that holds @p child directly; nullptr: it is the root
Node *parentOf(Node &n, const Node *child)
{
  for (Node &k : n.kids)
  {
    if (&k == child)
      return &n;
    if (Node *p = parentOf(k, child))
      return p;
  }
  return nullptr;
}

// Keeps the leaves @p map has a window for, under its index; the others'
// neighbours share their room. False: nothing of @p n stays.
bool keepLeaves(Node &n, const QList<int> &map)
{
  if (n.isLeaf())
  {
    n.leaf = map.value(n.leaf, -1);
    return n.leaf >= 0;
  }
  std::vector<Node> kids;
  std::vector<double> ratios;
  double sum = 0;
  for (size_t i = 0; i < n.kids.size(); ++i)
    if (keepLeaves(n.kids[i], map))
    {
      kids.push_back(n.kids[i]);
      ratios.push_back(n.ratios[i]);
      sum += n.ratios[i];
    }
  if (kids.empty())
    return false;
  for (double &r : ratios)
    r /= sum;
  n = splitNode(n.orient, std::move(kids), std::move(ratios));
  return true;
}

// @p kid of @p split gets @p leaf beside it, with @p share of the split
void insertBeside(Node &split, const Node *kid, int leaf, bool before, double share)
{
  const long at = long(kid - split.kids.data()) + (before ? 0 : 1);
  for (double &x : split.ratios)
    x *= 1.0 - share;
  split.kids.insert(split.kids.begin() + at, leafNode(leaf));
  split.ratios.insert(split.ratios.begin() + at, share);
}

void applyNode(const Node &n, const QRect &r, QList<QRect> &rects, std::vector<MdiArranger::Divider> *dividers,
               std::vector<int> &path, const MdiArranger::MinOf &minOf)
{
  if (n.isLeaf())
  {
    if (n.leaf >= 0)
    {
      if (rects.size() <= n.leaf)
        rects.resize(n.leaf + 1);
      rects[n.leaf] = r;
    }
    return;
  }
  const bool vert = n.orient == Qt::Vertical;
  const int k = int(n.kids.size());
  const int extent = vert ? r.height() : r.width();
  const int avail = extent - kGap * (k - 1);
  // by the ratios; the last takes what is left
  std::vector<int> lens(static_cast<size_t>(k), 0);
  int used = 0;
  for (int i = 0; i < k; ++i)
  {
    lens[size_t(i)] = i == k - 1 ? avail - used : int(std::lround(avail * n.ratios[size_t(i)]));
    used += lens[size_t(i)];
  }
  // none below its windows' minimum: what they lack comes from the others'
  // room above theirs; when that is not enough the cells go beyond the
  // area, which then scrolls
  if (minOf)
  {
    std::vector<int> mins(static_cast<size_t>(k));
    int lack = 0;
    int room = 0;
    for (int i = 0; i < k; ++i)
    {
      mins[size_t(i)] = minOf(n.kids[size_t(i)], n.orient, lens[size_t(i)]);
      lack += qMax(0, mins[size_t(i)] - lens[size_t(i)]);
      room += qMax(0, lens[size_t(i)] - mins[size_t(i)]);
    }
    if (lack > 0)
    {
      const double share = room > 0 ? qMin(1.0, double(lack) / room) : 0.0;
      for (int i = 0; i < k; ++i)
      {
        int &len = lens[size_t(i)];
        len = len < mins[size_t(i)] ? mins[size_t(i)] : len - int(std::lround((len - mins[size_t(i)]) * share));
      }
    }
  }
  int pos = vert ? r.top() : r.left();
  for (int i = 0; i < k; ++i)
  {
    const int len = lens[size_t(i)];
    const QRect cell = vert ? QRect(r.left(), pos, r.width(), len) : QRect(pos, r.top(), len, r.height());
    path.push_back(i);
    applyNode(n.kids[i], cell, rects, dividers, path, minOf);
    path.pop_back();
    pos += len;
    if (i < k - 1)
    {
      if (dividers)
        dividers->push_back({ path, i, vert ? QRect(r.left(), pos, r.width(), kGap) : QRect(pos, r.top(), kGap, r.height()),
                              avail, n.orient });
      pos += kGap;
    }
  }
}

struct Item
{
  int leaf;
  QRectF r;
};

Node derive(std::vector<Item> items, double tol)
{
  if (items.size() == 1)
    return leafNode(items.front().leaf);
  for (Qt::Orientation o : { Qt::Vertical, Qt::Horizontal })
  {
    const bool vert = o == Qt::Vertical;
    auto lo = [&](const Item &i) { return vert ? i.r.top() : i.r.left(); };
    auto hi = [&](const Item &i) { return vert ? i.r.bottom() : i.r.right(); };
    std::sort(items.begin(), items.end(), [&](const Item &a, const Item &b) { return lo(a) < lo(b); });
    std::vector<std::vector<Item>> groups;
    std::vector<double> starts, ends;
    for (const Item &it : items)
    {
      if (groups.empty() || lo(it) > ends.back() - tol)
      {
        groups.push_back({});
        starts.push_back(lo(it));
        ends.push_back(hi(it));
      }
      groups.back().push_back(it);
      ends.back() = qMax(ends.back(), hi(it));
    }
    if (groups.size() < 2)
      continue;
    // the outer edges of the span, the cuts in the middle of the gaps
    std::vector<double> b { starts.front() };
    for (size_t g = 0; g + 1 < groups.size(); ++g)
      b.push_back((ends[g] + starts[g + 1]) / 2);
    b.push_back(ends.back());
    const double total = b.back() - b.front();
    std::vector<Node> kids;
    std::vector<double> ratios;
    for (size_t g = 0; g < groups.size(); ++g)
    {
      kids.push_back(derive(groups[g], tol));
      ratios.push_back((b[g + 1] - b[g]) / total);
    }
    return splitNode(o, std::move(kids), std::move(ratios));
  }
  // overlapping beyond the tolerance: split by the centres along the longer side
  QRectF all;
  for (const Item &i : items)
    all |= i.r;
  const bool vert = all.height() > all.width();
  std::sort(items.begin(), items.end(), [&](const Item &a, const Item &b)
  {
    return vert ? a.r.center().y() < b.r.center().y() : a.r.center().x() < b.r.center().x();
  });
  const auto half = items.begin() + long(items.size() / 2);
  return splitNode(vert ? Qt::Vertical : Qt::Horizontal,
                   { derive({ items.begin(), half }, tol), derive({ half, items.end() }, tol) });
}

// ---- text form: name | H(r:node,r:node,...) | V(...)

struct Parser
{
  const QString &s;
  const QStringList &names;
  int pos = 0;
  QList<int> seen;
  int depth = 0;

  bool node(Node &out)
  {
    // a bench file may come from anyone: no deeper than any real layout
    constexpr int kMaxDepth = 64;
    if (depth >= kMaxDepth)
      return false;
    ++depth;
    const bool ok = nodeAt(out);
    --depth;
    return ok;
  }

  bool nodeAt(Node &out)
  {
    if (pos + 1 < s.size() && (s[pos] == 'H' || s[pos] == 'V') && s[pos + 1] == '(')
    {
      out = Node();
      out.orient = s[pos] == 'H' ? Qt::Horizontal : Qt::Vertical;
      pos += 2;
      for (;;)
      {
        const int colon = s.indexOf(':', pos);
        if (colon < 0)
          return false;
        bool ok = false;
        const double r = s.mid(pos, colon - pos).toDouble(&ok);
        if (!ok || r <= 0)
          return false;
        pos = colon + 1;
        Node kid;
        if (!node(kid))
          return false;
        out.kids.push_back(kid);
        out.ratios.push_back(r);
        if (pos >= s.size())
          return false;
        if (s[pos] == ')')
        {
          ++pos;
          break;
        }
        if (s[pos] != ',')
          return false;
        ++pos;
      }
      if (out.kids.size() < 2)
        return false;
      double sum = 0;
      for (double r : out.ratios)
        sum += r;
      for (double &r : out.ratios)
        r /= sum;
      return true;
    }
    int end = pos;
    while (end < s.size() && (s[end].isLetterOrNumber() || s[end] == '_' || s[end] == '-'))
      ++end;
    const int leaf = names.indexOf(s.mid(pos, end - pos));
    if (end == pos || leaf < 0 || seen.contains(leaf))
      return false;
    seen << leaf;
    out = leafNode(leaf);
    pos = end;
    return true;
  }
};

// the cells a fixed layout is about to get, over the free windows
class Preview : public QWidget
{
public:
  using QWidget::QWidget;
  QList<QRect> cells;

protected:
  void paintEvent(QPaintEvent *) override
  {
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0, 60));
    const QColor accent = palette().color(QPalette::Highlight);
    for (const QRect &c : cells)
    {
      p.fillRect(c, QColor(accent.red(), accent.green(), accent.blue(), 45));
      p.setPen(QPen(accent.lighter(130), 2.5, Qt::DashLine));
      p.drawRect(QRectF(c).adjusted(1, 1, -1, -1));
    }
  }
};
}

MdiArranger::MdiArranger(QMdiArea *area, QObject *parent)
  : QObject(parent)
  , m_area(area)
{
  // mouse events of the windows' children (Ctrl+drag, dividers) and the
  // viewport's resize go through one application-wide filter; it only looks
  // at them while they concern our area
  qApp->installEventFilter(this);
}

void MdiArranger::addWindow(QMdiSubWindow *window, Role role)
{
  m_order << window;
  m_roles << role;
  m_fits << Fit();
  setTitleBarHidden(window, m_titleBarsHidden);
  connect(window, &QObject::destroyed, this, [this, window]
  {
    const int i = m_order.indexOf(window);
    if (i >= 0)
    {
      // Fixed keeps its tree, a window that comes back finds its place
      const bool keep = m_mode == Fixed && m_hasTree;
      if (keep && findLeaf(m_root, i))
        leaveTree(i);
      m_order.removeAt(i);
      m_roles.removeAt(i);
      m_fits.removeAt(i);
      // the leaves are indices: moved up, or start over
      if (keep && m_hasTree)
        shiftLeaves(m_root, i);
      else
        m_hasTree = false;
      m_treeFor.clear();
    }
  });
  arrange();
}

void MdiArranger::setMode(Mode mode)
{
  const Mode before = m_mode;
  m_mode = mode;
  if (before != mode)
    m_savedValid = false;
  if (mode == DisplaysOnTop || mode == DisplaysOnLeft)
  {
    // the rule of the new mode
    if (before != mode)
      m_custom = false;
  }
  else if (mode == Fixed && before == Free)
  {
    // from the positions: show the cells, then snap
    const QList<int> visible = visibleWindows();
    if (!visible.isEmpty())
    {
      QList<QRect> rects;
      for (int i : visible)
        rects << m_order[i]->geometry();
      const QRect area = m_area->viewport()->rect();
      const double tol = qMax(40.0, 0.04 * qMin(area.width(), area.height()));
      m_root = deriveTree(rects, tol);
      remapLeaves(m_root, visible);
      m_hasTree = true;
      m_treeFor = visible;
      QList<QRect> cells;
      applyTree(m_root, cellArea(), cells);
      QList<QRect> shown;
      for (int i : visible)
        shown << cells.value(i);
      showPreview(shown);
      m_pending = true;   // no layout while the preview shows
      QTimer::singleShot(m_previewMs, this, [this]
      {
        if (m_preview)
          m_preview->hide();
        m_pending = false;
        if (m_mode == Fixed)
        {
          setTitleBarsHidden(true);
          doArrange();
        }
      });
      Q_EMIT changed();
      return;
    }
  }
  if (mode == Free)
  {
    m_dividers.clear();
    showDividerHint(nullptr);
  }
  setTitleBarsHidden(mode != Free);
  arrange();
  Q_EMIT changed();
}

void MdiArranger::setLocked(bool locked)
{
  if (locked == m_locked)
    return;
  if (locked)
  {
    // a drag going on ends here
    m_divDragging = false;
    showDividerHint(nullptr);
    m_pressed = nullptr;
    m_drag = nullptr;
    m_titleDrag = nullptr;
    if (m_band)
      m_band->hide();
    m_titleBarsBeforeLock = m_titleBarsHidden;
    m_titlesBeforeLock.clear();
    for (const QMdiSubWindow *w : std::as_const(m_order))
      m_titlesBeforeLock.insert(w, titleBarHidden(w));
    m_locked = true;
    // frameless: no title bar to drag, no border to resize, no system menu
    m_titleBarsHidden = true;
    for (QMdiSubWindow *w : std::as_const(m_order))
      setTitleBarHidden(w, true);
  }
  else
  {
    m_locked = false;
    m_titleBarsHidden = m_titleBarsBeforeLock;
    // a window shown while locked gets what all had
    for (QMdiSubWindow *w : std::as_const(m_order))
      setTitleBarHidden(w, m_titlesBeforeLock.value(w, m_titleBarsBeforeLock));
    m_titlesBeforeLock.clear();
  }
  arrange();
  Q_EMIT changed();
}

void MdiArranger::setTitleBarsHidden(bool hidden)
{
  if (m_locked)
  {
    // a workspace loaded while locked: its title bars come when unlocked
    m_titleBarsBeforeLock = hidden;
    m_titlesBeforeLock.clear();
    return;
  }
  m_titleBarsHidden = hidden;
  for (QMdiSubWindow *w : m_order)
    setTitleBarHidden(w, hidden);
  arrange();
  Q_EMIT changed();
}

void MdiArranger::setTitleBarHidden(QMdiSubWindow *window, bool hidden)
{
  if (titleBarHidden(window) == hidden && window->property("titleBarKnown").toBool())
    return;
  const QRect g = window->geometry();
  const bool visible = window->isVisible();
  // a frameless sub-window has neither title bar nor border
  window->setWindowFlags(hidden ? Qt::FramelessWindowHint : Qt::SubWindow);
  window->setProperty("titleBarHidden", hidden);
  window->setProperty("titleBarKnown", true);
  window->setGeometry(g);
  if (visible)
  {
    window->show();
    if (!hidden)
    {
      // a window that was activated while frameless draws an empty title
      // bar until it is activated again
      QMdiSubWindow *active = m_area->activeSubWindow();
      m_area->setActiveSubWindow(window);
      if (active && active != window)
        m_area->setActiveSubWindow(active);
    }
  }
  arrange();
}

bool MdiArranger::titleBarHidden(const QMdiSubWindow *window)
{
  return window->property("titleBarHidden").toBool();
}

void MdiArranger::setOrder(const QList<QMdiSubWindow *> &windows)
{
  QList<int> places;
  for (QMdiSubWindow *w : windows)
    if (const int i = int(m_order.indexOf(w)); i >= 0)
      places << i;
  if (places.size() < 2)
    return;
  QList<int> sorted = places;
  std::sort(sorted.begin(), sorted.end());
  if (sorted == places)
    return;
  const QList<QMdiSubWindow *> order = m_order;
  const QList<Role> roles = m_roles;
  const QList<Fit> fits = m_fits;
  for (int k = 0; k < places.size(); ++k)
  {
    m_order[sorted[k]] = order[places[k]];
    m_roles[sorted[k]] = roles[places[k]];
    m_fits[sorted[k]] = fits[places[k]];
  }
  // the leaves are indices: the tree starts over
  m_hasTree = false;
}

void MdiArranger::setContentAspect(QMdiSubWindow *window, double minAspect, double maxAspect, int extraHeight,
                                   int minHeight, int foldHeight, bool front)
{
  const int i = int(m_order.indexOf(window));
  if (i < 0)
    return;
  Fit &f = m_fits[i];
  if (f.minAspect == minAspect && f.maxAspect == maxAspect && f.extraHeight == extraHeight
      && f.minHeight == minHeight && f.foldHeight == foldHeight && f.front == front)
    return;
  f.minAspect = minAspect;
  f.maxAspect = maxAspect;
  f.extraHeight = extraHeight;
  f.minHeight = minHeight;
  f.foldHeight = foldHeight;
  f.front = front;
  f.wanted = f.wanted && minHeight > 0;
  arrange();
}

void MdiArranger::makeRoom(QMdiSubWindow *window)
{
  const int leaf = int(m_order.indexOf(window));
  if (leaf < 0 || m_mode == Free || m_locked || m_held || !m_hasTree || m_fits[leaf].minHeight <= 0)
    return;
  m_fits[leaf].wanted = true;
  if (m_mode != Fixed && !m_custom)
  {
    arrange();   // the rule does it
    return;
  }
  // the innermost split on the way to the window that stacks its kids
  std::vector<int> path, found;
  int at = -1;
  for (const Node *n = &m_root; !n->isLeaf();)
  {
    const auto kid = std::find_if(n->kids.cbegin(), n->kids.cend(), [leaf](const Node &k) { return leaves(k).contains(leaf); });
    if (kid == n->kids.cend())
      return;
    const int i = int(kid - n->kids.cbegin());
    if (n->orient == Qt::Vertical)
    {
      found = path;
      at = i;
    }
    path.push_back(i);
    n = &*kid;
  }
  const auto divider = std::find_if(m_dividers.cbegin(), m_dividers.cend(), [&found](const Divider &d) { return d.path == found; });
  if (at < 0 || divider == m_dividers.cend() || divider->avail <= 0)
    return;
  Node *split = nodeAt(found);
  const double avail = divider->avail;
  const int frame = window->widget() ? qMax(0, window->height() - window->widget()->height()) : 0;
  const double had = split->ratios[size_t(at)];
  // the others below their minimum: the area scrolls (doArrange())
  const double gets = qMin((m_fits[leaf].minHeight + frame) / avail, kMaxWantedShare);
  if (gets <= had || had >= 1)
    return;
  for (double &r : split->ratios)
    r *= (1 - gets) / (1 - had);
  split->ratios[size_t(at)] = gets;
  m_savedValid = false;   // as a divider dragged
  arrange();
}

void MdiArranger::setTableWidth(int width)
{
  if (width == m_tableWidth)
    return;
  m_tableWidth = width;
  arrange();
}

void MdiArranger::setHeld(bool held)
{
  if (held == m_held)
    return;
  m_held = held;
  arrange();
}

QString MdiArranger::layoutText() const
{
  if (!m_hasTree || m_mode == Free || ((m_mode == DisplaysOnTop || m_mode == DisplaysOnLeft) && !m_custom))
    return QString();
  QStringList names;
  for (QMdiSubWindow *w : m_order)
    names << w->objectName();
  return toText(m_root, names);
}

bool MdiArranger::setLayoutText(const QString &text)
{
  if (text.trimmed().isEmpty())
  {
    // back to the rule (Fixed: the rule's tree, kept from then on)
    m_savedValid = false;
    m_custom = false;
    m_hasTree = false;
    arrange();
    return true;
  }
  QStringList names;
  for (QMdiSubWindow *w : m_order)
    names << w->objectName();
  Node tree;
  if (!fromText(text, names, tree))
    return false;
  m_savedValid = false;
  m_root = tree;
  m_hasTree = true;
  m_treeFor = leaves(tree);
  std::sort(m_treeFor.begin(), m_treeFor.end());
  m_custom = true;
  arrange();
  return true;
}

void MdiArranger::arrange()
{
  if (m_mode == Free || m_pending)
    return;
  m_pending = true;
  QTimer::singleShot(0, this, [this]
  {
    m_pending = false;
    doArrange();
  });
}

void MdiArranger::arrangeNow()
{
  const QList<int> visible = visibleWindows();
  QList<Role> roles;
  for (int i : visible)
    roles << m_roles[i];
  const QList<QRect> rects = layout(m_area->viewport()->rect(), roles, headerHeight(), tableMinWidth(visible), false, {},
                                    graphMinWidth(visible));
  for (int k = 0; k < visible.size(); ++k)
    m_order[visible[k]]->setGeometry(rects[k]);
}

// ---------------------------------------------------------------- the tree

// The instruments in a strip on top (or on the left) - as many lines as make
// them biggest, at most 45 % of the height (40 % of the width) when there is
// anything else - and the graph in the rest, with a table in a column on the
// right, or below it when that is too narrow for both.
MdiArranger::Node MdiArranger::ruleTree(const QRect &area, const QList<Role> &roles, bool left, int headerHeight,
                                        int tableMinWidth, const QList<Fit> &fits, int graphMinWidth)
{
  const QRect all = area.adjusted(kGap, kGap, -kGap, -kGap);
  QList<int> inst, graphs, tables;
  for (int i = 0; i < roles.size(); ++i)
    (roles[i] == Instrument ? inst : roles[i] == Graph ? graphs : tables) << i;

  auto line = [](Qt::Orientation o, const QList<int> &ids)
  {
    std::vector<Node> kids;
    for (int id : ids)
      kids.push_back(leafNode(id));
    return splitNode(o, std::move(kids));
  };
  auto least = [&fits](const QList<int> &ids)
  {
    int width = 0;
    for (int id : ids)
      width = qMax(width, fits.value(id).leastWidth);
    return width;
  };
  // whether the tables have no room beside the graph in @p width
  const int tableLeast = least(tables);
  auto tablesBelow = [&](int width)
  { return !graphs.isEmpty() && tableLeast > 0 && graphMinWidth + kGap + tableLeast > width; };
  auto rest = [&](const QRect &r)
  {
    if (graphs.isEmpty())
      return line(Qt::Vertical, tables);
    if (tables.isEmpty())
      return line(Qt::Vertical, graphs);
    if (tablesBelow(r.width()))
    {
      // as many beside each other as have their width
      std::vector<Node> lines { line(Qt::Vertical, graphs) };
      QList<int> beside;
      int width = 0;
      for (int id : tables)
      {
        const int w = fits.value(id).leastWidth;
        if (!beside.isEmpty() && width + kGap + w > r.width())
        {
          lines.push_back(line(Qt::Horizontal, beside));
          beside.clear();
        }
        width = beside.isEmpty() ? w : width + kGap + w;
        beside << id;
      }
      lines.push_back(line(Qt::Horizontal, beside));
      return splitNode(Qt::Vertical, std::move(lines));
    }
    // the table's footer (buttons, statistics) must not be squeezed, but the
    // graph keeps at least half, and its own minimum (its row of buttons)
    const int tw = qMax(qMin(qMin(qMax(tableMinWidth, int(r.width() * 0.3)), r.width() / 2),
                             r.width() - kGap - graphMinWidth), qMin(120, r.width() / 2));
    const double avail = r.width() - kGap;
    return splitNode(Qt::Horizontal, { line(Qt::Vertical, graphs), line(Qt::Vertical, tables) },
                     { (avail - tw) / avail, tw / avail });
  };

  const int n = inst.size();
  if (n == 0)
    return rest(all);
  const bool onlyInst = graphs.isEmpty() && tables.isEmpty();
  const double maxShare = onlyInst ? 1.0 : left ? 0.4 : 0.45;
  // whether instruments side by side have their minimum widths, with @p per in a line
  auto fitsBeside = [&](int per)
  {
    for (int first = 0; first < n; first += per)
    {
      int width = -kGap;
      for (int id : inst.mid(first, per))
        width += fits.value(id).leastWidth + kGap;
      if (width > all.width())
        return false;
    }
    return true;
  };
  // another row on top takes its height from the graph: only for displays
  // clearly bigger, not for a few per cent
  const double worth = left || onlyInst ? 1.05 : 1.2;
  int bestLines = 1;
  double bestSize = 0, bestExtent = 0;
  for (int lines = 1; lines <= n; ++lines)
  {
    const int per = (n + lines - 1) / lines;
    // rather another line than one that goes beyond the area
    if (!left && lines < n && !fitsBeside(per))
      continue;
    double size, extent;
    if (!left)
    {
      const double cw = double(all.width() - kGap * (per - 1)) / per;
      const double ch = qMin(cw / kAspect + headerHeight, (all.height() * maxShare - kGap * (lines - 1)) / lines);
      size = qMin(cw, (ch - headerHeight) * kAspect);
      extent = ch * lines + kGap * (lines - 1);
    }
    else
    {
      const double ch = double(all.height() - kGap * (per - 1)) / per;
      const double cw = qMin((ch - headerHeight) * kAspect, (all.width() * maxShare - kGap * (lines - 1)) / lines);
      size = qMin(cw, (ch - headerHeight) * kAspect);
      extent = cw * lines + kGap * (lines - 1);
    }
    if (size > bestSize * worth)
    {
      bestSize = size;
      bestLines = lines;
      bestExtent = extent;
    }
  }
  // instruments on the left leave the graphs their minimum width (the row of
  // buttons above), as far as the instruments keep a useful size
  const int per = (n + bestLines - 1) / bestLines;
  if (left && !graphs.isEmpty() && graphMinWidth > 0)
  {
    int own = -kGap;   // the columns' own minimum
    for (int first = 0; first < n; first += per)
      own += least(inst.mid(first, per)) + kGap;
    const bool below = tablesBelow(all.width() - kGap - own);
    const int beside = below ? qMax(graphMinWidth, tableLeast) : graphMinWidth + (tables.isEmpty() ? 0 : tableMinWidth + kGap);
    const double room = all.width() - kGap - beside;
    bestExtent = qMax(qMin(bestExtent, room), qMax(qMin(bestExtent, 120.0 * bestLines), double(own)));
  }
  // the fronts with controls (a supply, a load) that get the height to be read:
  // all, as long as the graph keeps its share; else they fold them, but for
  // those the person unfolded
  auto needs = [&](bool all)
  {
    std::vector<double> need(size_t(bestLines), 0.0);
    for (int i = 0; i < n; ++i)
    {
      const Fit f = fits.value(inst[i]);
      const double h = qMax(f.leastHeight, all || f.wanted ? f.minHeight : 0);
      double &line = need[size_t(i / per)];
      line = left ? line + h + (i % per ? kGap : 0) : qMax(line, h);
    }
    return need;
  };
  const double limit = all.height() * (left || onlyInst ? 1.0 : kMaxFrontShare);
  std::vector<double> need = needs(true);
  const double together = left ? *std::max_element(need.begin(), need.end())
                               : std::accumulate(need.begin(), need.end(), kGap * (bestLines - 1.0));
  const bool readable = together <= limit;
  if (!readable)
    need = needs(false);
  // how much each line gets: alike, but what its windows need. The graph gives
  // way, it keeps its share; then the lines with more than they need do
  const double gaps = kGap * (bestLines - 1);
  const double room = onlyInst ? (left ? all.width() : all.height()) : bestExtent;
  const double alike = (room - gaps) / bestLines;
  std::vector<double> cross(size_t(bestLines), alike);
  if (!left)
  {
    const bool wanted = std::any_of(inst.cbegin(), inst.cend(), [&fits](int id) { return fits.value(id).wanted; });
    const double needed = std::accumulate(need.begin(), need.end(), gaps);
    const double top = !readable && wanted ? qMax(limit, qMin(needed, all.height() * kMaxWantedShare)) : limit;
    double sum = 0;
    double spare = 0;
    for (size_t l = 0; l < cross.size(); ++l)
    {
      cross[l] = qMax(alike, need[l]);
      sum += cross[l];
      spare += cross[l] - need[l];
    }
    const double most = onlyInst ? room - gaps : qMax(room - gaps, qMin(sum, top - gaps));
    if (sum > most)
    {
      const double gives = spare > 0 ? qMin(1.0, (sum - most) / spare) : 0.0;
      for (size_t l = 0; l < cross.size(); ++l)
        cross[l] -= (cross[l] - need[l]) * gives;
      sum -= spare * gives;
    }
    for (double &c : cross)
      c *= qMin(1.0, most / sum);
    if (!onlyInst)
      bestExtent = qMin(sum, most) + gaps;
  }
  // a line of instruments: no cell bigger than its content can fill (an LCD
  // in a tall cell leaves a hole), the rest shared by the others
  const double extent = left ? all.height() : all.width();
  auto fittedLine = [&](const QList<int> &ids, double cross)
  {
    Node node = line(left ? Qt::Vertical : Qt::Horizontal, ids);
    if (node.isLeaf() || fits.isEmpty())
      return node;
    // beside a supply, generator or load all alike: a display that may be wider
    // (a setpoint) would be twice as big as what it belongs to
    if (!left && std::any_of(ids.cbegin(), ids.cend(), [&fits](int id) { return fits.value(id).front || fits.value(id).minHeight > 0; }))
      return node;
    const size_t n = size_t(ids.size());
    const double avail = extent - kGap * double(n - 1);
    std::vector<double> cap;
    for (int id : ids)
    {
      const Fit f = fits.value(id);
      // its controls folded for want of height take none
      const bool shown = readable || f.wanted;
      const int extra = f.extraHeight - (shown ? 0 : f.foldHeight);
      double c = std::numeric_limits<double>::infinity();
      if (left && f.minAspect > 0)
        c = (cross - f.extraWidth) / f.minAspect + extra;
      else if (!left && f.maxAspect > 0)
        c = (cross - extra) * f.maxAspect + f.extraWidth;
      cap.push_back(qMax(c, left ? 1.0 : qMax(1.0, double(f.leastWidth))));
    }
    // water filling: an equal share, capped; what a capped cell leaves goes
    // to the others
    std::vector<double> size(n, 0);
    std::vector<bool> fixed(n, false);
    double rest = avail;
    int open = int(n);
    for (bool changed = true; changed && open > 0;)
    {
      changed = false;
      const double share = rest / open;
      for (size_t i = 0; i < n; ++i)
        if (!fixed[i] && cap[i] < share)
        {
          size[i] = cap[i];
          fixed[i] = true;
          rest -= cap[i];
          --open;
          changed = true;
        }
    }
    for (size_t i = 0; i < n; ++i)
      if (!fixed[i])
        size[i] = rest / open;
    if (open == 0 && rest > 0 && !left)
    {
      // all full: a little room beside each rather than a hole beside one
      for (double &s : size)
        s += rest / double(n);
    }
    else if (open == 0 && rest > 0)
    {
      // all full: the rest to the one that minds least - the content that
      // may be tallest, e.g. the analog meter rather than the LCD
      size_t best = 0;
      for (size_t i = 1; i < n; ++i)
        if (cap[i] > cap[best])
          best = i;
      size[best] += rest;
    }
    for (size_t i = 0; i < n; ++i)
      node.ratios[i] = size[i] / avail;
    return node;
  };
  std::vector<Node> lines;
  for (int l = 0; l < bestLines; ++l)
    lines.push_back(fittedLine(inst.mid(qsizetype(l) * per, per), cross[size_t(l)]));
  const Qt::Orientation outer = left ? Qt::Horizontal : Qt::Vertical;
  const double sumCross = std::accumulate(cross.begin(), cross.end(), 0.0);
  std::vector<double> shares;
  for (const double c : cross)
    shares.push_back(sumCross > 0 ? c / sumCross : 1.0 / bestLines);
  Node strip = splitNode(outer, std::move(lines), shares);
  if (onlyInst)
    return strip;
  const int full = left ? all.width() : all.height();
  const int stripExtent = int(bestExtent);
  const QRect restRect = left ? all.adjusted(stripExtent + kGap, 0, 0, 0) : all.adjusted(0, stripExtent + kGap, 0, 0);
  const double avail = full - kGap;
  return splitNode(outer, { strip, rest(restRect) }, { stripExtent / avail, (avail - stripExtent) / avail });
}

void MdiArranger::applyTree(const Node &node, const QRect &area, QList<QRect> &rects, std::vector<Divider> *dividers,
                            const MinOf &minOf)
{
  std::vector<int> path;
  applyNode(node, area, rects, dividers, path, minOf);
}

QList<QRect> MdiArranger::layout(const QRect &area, const QList<Role> &roles, int headerHeight, int tableMinWidth,
                                 bool left, const QList<Fit> &fits, int graphMinWidth)
{
  QList<QRect> rects(roles.size());
  if (!roles.isEmpty())
    applyTree(ruleTree(area, roles, left, headerHeight, tableMinWidth, fits, graphMinWidth),
              area.adjusted(kGap, kGap, -kGap, -kGap), rects);
  return rects;
}

MdiArranger::Node MdiArranger::deriveTree(const QList<QRect> &rects, double tolerance)
{
  std::vector<Item> items;
  for (int i = 0; i < rects.size(); ++i)
    items.push_back({ i, QRectF(rects[i]) });
  return items.empty() ? Node() : derive(items, tolerance);
}

bool MdiArranger::removeLeaf(Node &node, int leaf)
{
  for (size_t i = 0; i < node.kids.size(); ++i)
  {
    if (node.kids[i].isLeaf() && node.kids[i].leaf == leaf)
    {
      const double r = node.ratios[i];
      node.kids.erase(node.kids.begin() + long(i));
      node.ratios.erase(node.ratios.begin() + long(i));
      for (double &x : node.ratios)
        x /= (1.0 - r);   // the neighbours share the space
      if (node.kids.size() == 1)
      {
        const Node only = node.kids.front();
        node = only;
      }
      return true;
    }
    if (removeLeaf(node.kids[i], leaf))
      return true;
  }
  return false;
}

void MdiArranger::addAtEdge(Node &root, int leaf, bool wide, bool first)
{
  const Qt::Orientation o = wide ? Qt::Horizontal : Qt::Vertical;
  if (root.isLeaf() || root.orient != o)
  {
    root = first ? splitNode(o, { leafNode(leaf), root }, { 0.25, 0.75 })
                 : splitNode(o, { root, leafNode(leaf) }, { 0.75, 0.25 });
  }
  else
  {
    const Node *edge = first ? &root.kids.front() : &root.kids.back();
    insertBeside(root, edge, leaf, first, 1.0 / double(root.kids.size() + 1));
  }
}

// Leaf @p leaf leaves the tree, its neighbours share the room. The first to
// go saves the tree: all who left come back to it, whatever their order.
void MdiArranger::leaveTree(int leaf)
{
  if (!m_savedValid)
  {
    m_saved = m_root;
    m_savedNames.clear();
    // only the leaves of the saved tree: a window away already (hidden
    // before a new one came) has no place in it and comes back as new
    const QList<int> inSaved = leaves(m_root);
    for (int i = 0; i < m_order.size(); ++i)
      m_savedNames << (inSaved.contains(i) ? m_order[i]->objectName() : QString());
    m_savedValid = true;
  }
  if (m_root.isLeaf())
    m_hasTree = false;
  else
    removeLeaf(m_root, leaf);
}

// The saved tree with the windows @p present in it; those no longer there
// leave their room to their neighbours.
void MdiArranger::restoreSaved(const QList<int> &present)
{
  QList<int> map(m_savedNames.size(), -1);
  for (int i : present)
    if (const qsizetype at = m_savedNames.indexOf(m_order[i]->objectName()); at >= 0)
      map[at] = i;
  Node tree = m_saved;
  if (keepLeaves(tree, map))
  {
    m_root = tree;
    m_hasTree = true;
  }
}

// A window new to the tree: beside the last of its kind, along the longer
// side of that cell (a graph below the last graph). With none of its kind at the edge, an instrument at the
// start, as the rules have it.
void MdiArranger::addNew(int leaf)
{
  m_savedValid = false;   // the tree is another one now
  const Role role = m_roles[leaf];
  int same = -1;
  for (int id : leaves(m_root))
    if (m_roles[id] == role)
      same = id;
  if (same < 0)
  {
    // a table goes to the right as in the rule's layout, the others
    // along the longer side
    const QRect a = m_area->viewport()->rect();
    addAtEdge(m_root, leaf, role == Table || a.width() > a.height() * 2, role == Instrument);
    return;
  }
  QList<QRect> rects;
  applyTree(m_root, cellArea(), rects);
  const QRect cell = rects.value(same);
  // graphs stack, as the rules have it: their time axes want the width
  const Qt::Orientation o = role != Graph && cell.width() >= cell.height() ? Qt::Horizontal : Qt::Vertical;
  Node *node = findLeaf(m_root, same);
  Node *split = parentOf(m_root, node);
  if (split && split->orient == o)
    insertBeside(*split, node, leaf, false, 1.0 / double(split->kids.size() + 1));
  else
    *node = splitNode(o, { leafNode(same), leafNode(leaf) });
}

MdiArranger::Node *MdiArranger::findLeaf(Node &node, int leaf)
{
  if (node.isLeaf())
    return node.leaf == leaf ? &node : nullptr;
  for (Node &k : node.kids)
    if (Node *f = findLeaf(k, leaf))
      return f;
  return nullptr;
}

QList<int> MdiArranger::leaves(const Node &node)
{
  if (node.isLeaf())
    return node.leaf >= 0 ? QList<int> { node.leaf } : QList<int>();
  QList<int> out;
  for (const Node &k : node.kids)
    out << leaves(k);
  return out;
}

QString MdiArranger::toText(const Node &node, const QStringList &names)
{
  if (node.isLeaf())
    return names.value(node.leaf);
  QStringList kids;
  for (size_t i = 0; i < node.kids.size(); ++i)
    kids << QString::number(node.ratios[i], 'g', 4) + ':' + toText(node.kids[i], names);
  return QString(node.orient == Qt::Horizontal ? "H(" : "V(") + kids.join(',') + ')';
}

bool MdiArranger::fromText(const QString &text, const QStringList &names, Node &out)
{
  const QString s = QString(text).remove(' ');
  Parser p { s, names };
  Node n;
  if (s.isEmpty() || !p.node(n) || p.pos != s.size())
    return false;
  out = n;
  return true;
}

// ---------------------------------------------------------------- layout

QList<int> MdiArranger::visibleWindows() const
{
  // isHidden(), not isVisible(): a minimized main window hides the windows
  // without closing them
  QList<int> out;
  for (int i = 0; i < m_order.size(); ++i)
    if (!m_order[i]->isHidden() && !m_order[i]->isMinimized())
      out << i;
  return out;
}

int MdiArranger::headerHeight() const
{
  // a header line inside the window, plus the title bar when it is shown
  return m_titleBarsHidden ? 22 : 48;
}

int MdiArranger::tableMinWidth(const QList<int> &visible) const
{
  int w = qMax(kTableMinWidth, m_tableWidth);
  for (int i : visible)
    if (m_roles[i] == Table)
      w = qMax(w, m_order[i]->minimumSizeHint().width());
  return w;
}

int MdiArranger::minExtent(const Node &node, Qt::Orientation orient, Fronts fronts) const
{
  const bool vert = orient == Qt::Vertical;
  if (node.isLeaf())
  {
    if (node.leaf < 0 || node.leaf >= m_order.size() || !m_order[node.leaf])
      return 0;
    const QSize min = m_order[node.leaf]->minimumSizeHint().expandedTo(m_order[node.leaf]->minimumSize());
    const Fit &fit = m_fits[node.leaf];
    if (vert && fronts != NoFront && fit.minHeight > 0)
    {
      const QWidget *content = m_order[node.leaf]->widget();
      const int need = fit.minHeight + (content ? qMax(0, m_order[node.leaf]->height() - content->height()) : 0);
      if (fit.wanted || fronts == AllFronts || (fronts == LowFronts && need <= cellArea().height() * kMaxFrontShare))
        return qMax(min.height(), need);
    }
    if (vert && fronts != NoFront && m_roles[node.leaf] == Graph)
      return qMax(min.height(), m_graphLeast);
    return vert ? min.height() : min.width();
  }
  // along the split: all of them and the gaps; across it: the largest
  int sum = 0;
  int most = 0;
  for (const Node &kid : node.kids)
  {
    const int m = minExtent(kid, orient, fronts);
    sum += m;
    most = qMax(most, m);
  }
  return node.orient == orient ? sum + kGap * int(node.kids.size() - 1) : most;
}

int MdiArranger::frontsExtent(const Node &node) const
{
  if (node.isLeaf())
    return m_roles.value(node.leaf, Graph) == Instrument ? minExtent(node, Qt::Vertical, AllFronts) : 0;
  int sum = -kGap;
  int most = 0;
  for (const Node &kid : node.kids)
    if (const int h = frontsExtent(kid); h > 0)
    {
      sum += h + kGap;
      most = qMax(most, h);
    }
  return node.orient == Qt::Vertical ? qMax(0, sum) : most;
}

bool MdiArranger::tablesBelow(const Node &node) const
{
  auto holds = [this](const Node &n, Role role)
  {
    const QList<int> ids = leaves(n);
    return std::any_of(ids.cbegin(), ids.cend(), [this, role](int i) { return m_roles.value(i, Instrument) == role; });
  };
  return std::any_of(node.kids.cbegin(), node.kids.cend(), [&](const Node &kid)
  {
    return tablesBelow(kid) || (node.orient == Qt::Vertical && holds(kid, Table) && !holds(kid, Graph) && holds(node, Graph));
  });
}

int MdiArranger::graphMinWidth(const QList<int> &visible) const
{
  int w = 0;
  for (int i : visible)
    if (m_roles[i] == Graph)
      w = qMax(w, m_order[i]->minimumSizeHint().width());
  return w;
}

QRect MdiArranger::cellArea() const
{
  return m_area->viewport()->rect().adjusted(kGap, kGap, -kGap, -kGap);
}

MdiArranger::Node *MdiArranger::nodeAt(const std::vector<int> &path)
{
  Node *n = &m_root;
  for (int i : path)
  {
    if (i < 0 || i >= int(n->kids.size()))
      return nullptr;
    n = &n->kids[size_t(i)];
  }
  return n;
}

void MdiArranger::doArrange()
{
  m_dividers.clear();
  if (m_divHint)
    m_divHint->hide();
  if (m_mode == Free || m_held)
    return;
  const QList<int> visible = visibleWindows();
  for (int i : visible)
    if (m_order[i]->isMaximized())
      m_order[i]->showNormal();
  if (visible.isEmpty())
    return;

  auto byRule = [&](bool left)
  {
    QList<Role> roles;
    QList<Fit> fits;
    for (int i : visible)
    {
      roles << m_roles[i];
      // the frame and title bar around the content, as they are now
      Fit f = m_fits[i];
      if (QWidget *content = m_order[i]->widget())
      {
        f.extraWidth += qMax(0, m_order[i]->width() - content->width());
        const int frame = qMax(0, m_order[i]->height() - content->height());
        f.extraHeight += frame;
        if (f.minHeight > 0)
          f.minHeight += frame;
      }
      f.leastWidth = minExtent(leafNode(i), Qt::Horizontal);
      f.leastHeight = minExtent(leafNode(i), Qt::Vertical);
      fits << f;
    }
    const int tableMin = tableMinWidth(visible);
    const int graphMin = graphMinWidth(visible);
    const QRect area = m_area->viewport()->rect();
    m_root = ruleTree(area, roles, left, headerHeight(), tableMin, fits, graphMin);
    // a scroll bar that comes makes the area narrower: not one arrangement
    // with it and another one without it, back and forth
    if (const QScrollBar *bar = m_area->verticalScrollBar();
        m_area->verticalScrollBarPolicy() == Qt::ScrollBarAsNeeded && !bar->isVisible())
      if (const Node narrow = ruleTree(area.adjusted(0, 0, -bar->sizeHint().width(), 0), roles, left, headerHeight(), tableMin,
                                       fits, graphMin);
          !sameShape(narrow, m_root))
        m_root = narrow;
    remapLeaves(m_root, visible);
    m_hasTree = true;
  };
  if (m_mode == Fixed)
  {
    // the user's tree: vanished windows leave, returning ones find their
    // place, new ones stand beside their kind
    if (!m_hasTree && !m_savedValid)
      byRule(false);
    else
    {
      if (m_hasTree)
        for (int i : leaves(m_root))
          if (!visible.contains(i))
            leaveTree(i);
      const QList<int> inTree = m_hasTree ? leaves(m_root) : QList<int>();
      QList<int> known, coming;
      for (int i : visible)
        if (!inTree.contains(i))
        {
          const QString name = m_order[i]->objectName();
          (m_savedValid && !name.isEmpty() && m_savedNames.contains(name) ? known : coming) << i;
        }
      if (!known.isEmpty())
        restoreSaved(inTree + known);
      if (!m_hasTree && !coming.isEmpty())
      {
        m_root = leafNode(coming.takeFirst());
        m_hasTree = true;
        m_savedValid = false;   // the tree is another one now, as in addNew()
      }
      for (int i : std::as_const(coming))
        addNew(i);
      // all back: nothing left to come
      if (m_savedValid && m_hasTree && leaves(m_root).size() == leaves(m_saved).size())
        m_savedValid = false;
    }
  }
  else if (!m_hasTree || !m_custom || visible != m_treeFor)
  {
    // the rule; a changed layout lasts until the windows change
    byRule(m_mode == DisplaysOnLeft);
    m_custom = false;
  }
  m_treeFor = visible;

  QList<QRect> rects;
  // no window below its minimum (a plot no stamp): the area scrolls instead.
  // Nor a front with its controls below what it needs to be read: by the rule
  // while all of them leave the graph its share (as in ruleTree()) or the
  // person unfolded it, in the user's own tree as far as that gives it
  const bool rule = m_mode != Fixed && !m_custom;
  const bool below = m_mode != DisplaysOnLeft
                     && std::any_of(visible.cbegin(), visible.cend(), [this](int i) { return m_roles[i] != Instrument; });
  // tables below the graph: the area scrolls anyway, so the graph keeps its
  // share instead of its minimum
  const auto graphs = std::count_if(visible.cbegin(), visible.cend(), [this](int i) { return m_roles[i] == Graph; });
  m_graphLeast = rule && tablesBelow(m_root) ? int(cellArea().height() * (1 - kMaxFrontShare) / double(graphs)) : 0;
  Fronts fronts = LowFronts;
  if (rule)
    fronts = frontsExtent(m_root) <= cellArea().height() * (below ? kMaxFrontShare : 1.0) ? AllFronts : WantedFronts;
  applyTree(m_root, cellArea(), rects, &m_dividers, [this, rule, fronts](const Node &node, Qt::Orientation orient, int given)
  {
    const int least = minExtent(node, orient);
    if (orient != Qt::Vertical)
      return least;
    const int readable = minExtent(node, orient, fronts);
    return qMax(least, rule ? readable : qMin(readable, given));
  });
  for (int i : visible)
    if (i < rects.size() && rects[i].isValid())
      m_order[i]->setGeometry(rects[i]);
}

// ---------------------------------------------------------------- drag to swap

QMdiSubWindow *MdiArranger::subWindowOf(QObject *object) const
{
  for (QObject *o = object; o; o = o->parent())
  {
    if (auto *w = qobject_cast<QMdiSubWindow *>(o))
      return m_order.contains(w) ? w : nullptr;
    // a dialog of a window (Preferences) has it as its parent, but is a
    // window of its own on top of the area: neither divider nor Ctrl+drag
    if (auto *widget = qobject_cast<QWidget *>(o); widget && widget->isWindow())
      return nullptr;
  }
  return nullptr;
}

QMdiSubWindow *MdiArranger::windowAt(const QPoint &global, const QMdiSubWindow *except) const
{
  const QPoint p = m_area->viewport()->mapFromGlobal(global);
  for (int i : visibleWindows())
    if (m_order[i] != except && m_order[i]->geometry().contains(p))
      return m_order[i];
  return nullptr;
}

void MdiArranger::dragMoving(QMdiSubWindow *window, const QPoint &global)
{
  if (m_mode == Free || m_held)
    return;
  if (!m_band)
    m_band = new QRubberBand(QRubberBand::Rectangle, m_area->viewport());
  if (QMdiSubWindow *target = windowAt(global, window))
  {
    m_band->setGeometry(target->geometry());
    m_band->show();
    m_band->raise();
  }
  else
    m_band->hide();
  window->raise();
}

void MdiArranger::dragDropped(QMdiSubWindow *window, const QPoint &global)
{
  if (m_band)
    m_band->hide();
  if (m_mode == Free || m_held)
    return;
  if (QMdiSubWindow *target = windowAt(global, window); target && m_hasTree)
  {
    Node *a = findLeaf(m_root, int(m_order.indexOf(window)));
    Node *b = findLeaf(m_root, int(m_order.indexOf(target)));
    if (a && b)
    {
      std::swap(a->leaf, b->leaf);
      m_custom = true;   // swapped in place: the ratios stay
      m_savedValid = false;
    }
  }
  doArrange();   // without a target: back to its cell
}

// ---------------------------------------------------------------- dividers

const MdiArranger::Divider *MdiArranger::dividerAt(const QPoint &viewportPos, int margin) const
{
  // in the gap itself first (where two dividers meet, the grip zone of one
  // reaches into the other), then the nearest one within the margin
  const Divider *best = nullptr;
  int bestDist = margin + 1;
  for (const Divider &d : m_dividers)
  {
    const QRect &r = d.rect;
    const int dx = qMax(0, qMax(r.left() - viewportPos.x(), viewportPos.x() - r.right()));
    const int dy = qMax(0, qMax(r.top() - viewportPos.y(), viewportPos.y() - r.bottom()));
    const int dist = qMax(dx, dy);
    if (dist < bestDist)
    {
      best = &d;
      bestDist = dist;
    }
  }
  return best;
}

void MdiArranger::showDividerHint(const Divider *divider)
{
  const bool want = divider != nullptr;
  if (want != m_divCursor)
  {
    if (want)
      QApplication::setOverrideCursor(divider->orient == Qt::Vertical ? Qt::SplitVCursor : Qt::SplitHCursor);
    else
      QApplication::restoreOverrideCursor();
    m_divCursor = want;
  }
  if (!divider)
  {
    if (m_divHint)
      m_divHint->hide();
    return;
  }
  if (!m_divHint)
  {
    m_divHint = new QWidget(m_area->viewport());
    m_divHint->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_divHint->setAutoFillBackground(true);
  }
  QPalette pal = m_divHint->palette();
  QColor c = m_area->palette().color(QPalette::Highlight);
  c.setAlpha(140);
  pal.setColor(QPalette::Window, c);
  m_divHint->setPalette(pal);
  // the gap, narrowed a little: it marks the line, it does not fill the gap
  const QRect r = divider->orient == Qt::Vertical ? divider->rect.adjusted(0, 1, 0, -1) : divider->rect.adjusted(1, 0, -1, 0);
  m_divHint->setGeometry(r);
  m_divHint->show();
  m_divHint->raise();
}

// The gaps between the cells split their node; they can be taken a few
// pixels into the windows, too.
bool MdiArranger::dividerEvent(QObject *watched, QEvent *event)
{
  // locked: no hint, no cursor, no drag
  if (m_locked)
  {
    if (m_divCursor)
      showDividerHint(nullptr);
    return false;
  }
  auto *me = static_cast<QMouseEvent *>(event);
  const bool ours = watched == m_area->viewport() || subWindowOf(watched);
  if (m_divDragging)
  {
    const QPoint p = m_area->viewport()->mapFromGlobal(me->globalPosition().toPoint());
    if (event->type() == QEvent::MouseMove)
    {
      Node *n = nodeAt(m_divDrag.path);
      if (n && m_divDrag.index + 1 < int(n->ratios.size()) && m_divDrag.avail > 0)
      {
        const bool vert = m_divDrag.orient == Qt::Vertical;
        const double delta = double(vert ? p.y() - m_divLast.y() : p.x() - m_divLast.x()) / m_divDrag.avail;
        double &a = n->ratios[size_t(m_divDrag.index)];
        double &b = n->ratios[size_t(m_divDrag.index) + 1];
        // neither side below its windows' minimum (nor below a few lines)
        const int lines = 4 * QFontMetrics(m_area->font()).height();
        const double minA = double(qMax(lines, minExtent(n->kids[size_t(m_divDrag.index)], m_divDrag.orient))) / m_divDrag.avail;
        const double minB = double(qMax(lines, minExtent(n->kids[size_t(m_divDrag.index) + 1], m_divDrag.orient))) / m_divDrag.avail;
        const double d = qBound(qMin(0.0, minA - a), delta, qMax(0.0, b - minB));
        a += d;
        b -= d;
        m_divLast = p;
        m_custom = true;
        m_savedValid = false;
        doArrange();
        // keep dragging the same divider (doArrange() made them anew)
        for (const Divider &dv : m_dividers)
          if (dv.path == m_divDrag.path && dv.index == m_divDrag.index)
          {
            m_divDrag = dv;
            showDividerHint(&dv);
          }
      }
      return true;
    }
    if (event->type() == QEvent::MouseButtonRelease)
    {
      m_divDragging = false;
      showDividerHint(dividerAt(p, ours ? kGrip : -1000));
      return true;
    }
    return true;
  }
  if (m_mode == Free || (me->modifiers() & Qt::ControlModifier) || m_drag || m_titleDrag)
  {
    if (m_divCursor)
      showDividerHint(nullptr);
    return false;
  }
  const QPoint p = m_area->viewport()->mapFromGlobal(me->globalPosition().toPoint());
  const Divider *d = ours ? dividerAt(p, kGrip) : nullptr;
  if (event->type() == QEvent::MouseMove && !me->buttons())
    showDividerHint(d);
  else if (event->type() == QEvent::MouseButtonPress && me->button() == Qt::LeftButton && d)
  {
    m_divDrag = *d;
    m_divDragging = true;
    m_divLast = p;
    showDividerHint(d);
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- Fixed from Free

void MdiArranger::showPreview(const QList<QRect> &cells)
{
  if (m_previewMs <= 0)
    return;
  auto *preview = static_cast<Preview *>(m_preview);
  if (!preview)
  {
    preview = new Preview(m_area->viewport());
    preview->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_preview = preview;
  }
  preview->cells = cells;
  preview->setGeometry(m_area->viewport()->rect());
  preview->show();
  preview->raise();
  preview->update();
}

// ---------------------------------------------------------------- events

bool MdiArranger::eventFilter(QObject *watched, QEvent *event)
{
  switch (event->type())
  {
    case QEvent::Resize:
      if (watched == m_area->viewport())
        arrange();
      break;
    case QEvent::Show:
    case QEvent::Hide:
      if (auto *w = qobject_cast<QMdiSubWindow *>(watched); w && m_order.contains(w))
        arrange();
      break;
    case QEvent::Move:
      // a window dragged at its title bar in an arranged mode
      if (m_titleDrag && watched == m_titleDrag && m_titleDrag->size() == m_titleStart.size())
        dragMoving(m_titleDrag, QCursor::pos());
      break;
    case QEvent::MouseButtonPress:
    {
      if (dividerEvent(watched, event))
        return true;
      auto *me = static_cast<QMouseEvent *>(event);
      if (me->button() != Qt::LeftButton || m_locked)
        break;   // locked: no Ctrl+drag, no swapping
      // the title bar (or the frame) of a window in an arranged mode
      if (!(me->modifiers() & Qt::ControlModifier))
      {
        if (auto *w = qobject_cast<QMdiSubWindow *>(watched); w && m_order.contains(w) && m_mode != Free)
        {
          m_titleDrag = w;
          m_titleStart = w->geometry();
        }
        break;
      }
      // Ctrl+drag moves a window, also one without title bar. The press
      // itself goes through, so a Ctrl+click still reaches the widget
      // (multiple selection in the table); the move starts after the usual
      // drag distance.
      if (m_cancelling)
        break;
      if (QMdiSubWindow *w = subWindowOf(watched))
      {
        m_pressed = w;
        if (!m_pressWidget)   // the first delivery is to the widget under the cursor
          m_pressWidget = qobject_cast<QWidget *>(watched);
        m_pressPos = me->globalPosition().toPoint();
        m_dragOffset = m_pressPos - w->pos();
        w->raise();
      }
      break;
    }
    case QEvent::MouseMove:
    {
      if (dividerEvent(watched, event))
        return true;
      auto *me = static_cast<QMouseEvent *>(event);
      const QPoint global = me->globalPosition().toPoint();
      if (m_pressed && !m_drag && (global - m_pressPos).manhattanLength() >= QApplication::startDragDistance())
      {
        m_drag = m_pressed;
        // a drag is no click: the widget gets its release far outside, so a
        // button under the press does not fire (a meter key would send a
        // command to the meter)
        if (m_pressWidget)
        {
          const QPointF outside(-100000, -100000);
          QMouseEvent release(QEvent::MouseButtonRelease, outside, m_pressWidget->mapToGlobal(outside),
                              Qt::LeftButton, Qt::NoButton, me->modifiers());
          m_cancelling = true;
          QApplication::sendEvent(m_pressWidget, &release);
          m_cancelling = false;
        }
      }
      if (m_drag)
      {
        m_drag->move(global - m_dragOffset);
        dragMoving(m_drag, global);
        return true;
      }
      break;
    }
    case QEvent::MouseButtonRelease:
    {
      if (dividerEvent(watched, event))
        return true;
      // a plain Ctrl+click keeps its release; after a drag the widget had its
      // release already
      if (m_cancelling)
        break;
      auto *me = static_cast<QMouseEvent *>(event);
      if (m_titleDrag && watched == m_titleDrag)
      {
        QMdiSubWindow *w = m_titleDrag;
        m_titleDrag = nullptr;
        const QPoint global = me->globalPosition().toPoint();
        // after the window's own release: moved -> swap or back, resized -> back
        QTimer::singleShot(0, this, [this, w, global, start = m_titleStart]
        {
          if (w->geometry() == start)
            return;
          if (w->size() == start.size())
            dragDropped(w, global);
          else
            doArrange();
        });
        break;
      }
      QMdiSubWindow *dragged = m_drag;
      m_pressed = nullptr;
      m_pressWidget = nullptr;
      m_drag = nullptr;
      if (dragged)
      {
        dragDropped(dragged, me->globalPosition().toPoint());
        return true;
      }
      break;
    }
    default:
      break;
  }
  return QObject::eventFilter(watched, event);
}
