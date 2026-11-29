// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// GraphAutofill: what a new graph starts with ticked - the values no graph
// shows yet, two units at most, six series at most, else the active meter's
// main value.

#include "testutil.h"
#include "ui/views/graphautofill.h"

using GraphAutofill::Candidate;

namespace
{
Candidate c(int id, const QString &src, const QString &unit) { return Candidate{ ValueRef(id, src), unit }; }
QString str(const QList<ValueRef> &l)
{
  QStringList out;
  for (const ValueRef &r : l)
    out << r.toString();
  return out.join(' ');
}
}

int main()
{
  const ValueRef fallback(0, "a");
  // TFA: three channels, two units
  const QList<Candidate> tfa{ c(0, "a", "°C"), c(1, "a", "%"), c(2, "a", "°C") };
  check(str(GraphAutofill::pick(tfa, {}, fallback)) == "0@a 1@a 2@a", "all free channels, two units");
  // already in a graph: left out
  check(str(GraphAutofill::pick(tfa, { ValueRef(0, "a"), ValueRef(2, "a") }, fallback)) == "1@a", "taken left out");
  // all taken: the active meter's main value, never empty
  check(str(GraphAutofill::pick(tfa, { ValueRef(0, "a"), ValueRef(1, "a"), ValueRef(2, "a") }, ValueRef(0, "b"))) == "0@b",
        "all taken: fallback");
  // a third unit stays for the next graph
  const QList<Candidate> three{ c(0, "a", "V"), c(0, "b", "A"), c(0, "c", "Hz"), c(1, "a", "V") };
  check(str(GraphAutofill::pick(three, {}, fallback)) == "0@a 0@b 1@a", "third unit left over");
  check(str(GraphAutofill::pick(three, { ValueRef(0, "a"), ValueRef(0, "b"), ValueRef(1, "a") }, fallback)) == "0@c",
        "next graph gets the third unit");
  // six series at most
  QList<Candidate> many;
  for (int i = 0; i < 8; ++i)
    many << c(0, QString::number(i), "V");
  check(GraphAutofill::pick(many, {}, fallback).size() == GraphAutofill::kMaxSeries, "six at most");
  check(str(GraphAutofill::pick(many, GraphAutofill::pick(many, {}, fallback), fallback)) == "0@6 0@7", "rest for the next");
  // nothing at all, no meter: empty
  check(GraphAutofill::pick({}, {}, ValueRef()).isEmpty(), "no meter: empty");
  return failed == 0 ? 0 : 1;
}
