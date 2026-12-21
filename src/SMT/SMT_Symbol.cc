/*

    This file is part of the Maude 3 interpreter.

    Copyright 2014 SRI International, Menlo Park, CA 94025, USA.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307, USA.

*/

//
//      Implementation for class SMT_Symbol.
//

//      utility stuff
#include "macros.hh"
#include "vector.hh"
#include <cerrno>
#include <climits>
#include <cstdlib>

//      forward declarations
#include "interface.hh"
#include "core.hh"
#include "freeTheory.hh"
#include "variable.hh"
#include "SMT.hh"

//      interface class definitions
#include "term.hh"

//      core class definitions
#include "rewritingContext.hh"
#include "symbolMap.hh"
#include "module.hh"

//      variable class definitions
#include "variableSymbol.hh"
#include "variableDagNode.hh"

//      free theory class definitions
#include "freeDagNode.hh"

//	SMT stuff
#include "SMT_Info.hh"
#include "SMT_Symbol.hh"
#include "SMT_NumberSymbol.hh"
#include "SMT_NumberDagNode.hh"

const char* SMT_Symbol::operatorNames[] =
  {
    //
    //	Boolean stuff.
    //
    "true",
    "false",
    "not",
    "and",
    "or",
    "xor",
    "implies",
    //
    //	Polymorphic Boolean stuff.
    //
    "===",
    "=/==",
    "ite",
    //
    //	Integer stuff.
    //
    "-",
    "-",
    "+",
    "*",
    "div",
    "mod",
    //
    //	Integer tests.
    //
    "<",
    "<=",
    ">",
    ">=",
    "divisible",
    //
    //	Stuff that is extra to reals.
    //
    "/",
    "toReal",
    "toInteger",
    "isInteger",
    //
    //	Set stuff.
    //
    "setMembership",
    "setUnion",
    "setIntersection",
    "setDifference",
    "setSubset",
    "setEmpty",
    "setCardinality",
    "setSingleton",
    "setInsert",
    "setRemove",
    "setComplement",
    "setUniverse",
    //
    // 	Array stuff.
    //
    "arrayConst",
    "arrayStore",
    "arraySelect",
    "equalRange",
    //
    //	Sequence stuff.
    //
    "seqEmpty",
    "seqUnit",
    "seqLength",
    "seqNth",
    "seqUpdate",
    "seqExtract",
    "seqConcat",
    "seqAt",
    "seqContains",
    "seqIndexOf",
    "seqReplace",
    "seqReplaceAll",
    "seqReverse",
    "seqPrefix",
    "seqSuffix",
    "datatypeConstructor",
    "datatypeSelector",
    "datatypeUpdater",
    "datatypeTester",
    0
  };

SMT_Symbol::SMT_Symbol(int id, int arity)
  : FreeSymbol(id, arity)
{
  op = NONE;
  datatypeConstructor = 0;
  datatypeSelector = 0;
  datatypeFieldIndex = NONE;
}

bool
SMT_Symbol::attachData(const Vector<Sort*>& opDeclaration,
		       const char* purpose,
		       const Vector<const char*>& data)
{
  if (strcmp(purpose, "SMT_Symbol") != 0 || data.length() == 0)
    return FreeSymbol::attachData(opDeclaration, purpose, data);
  const char* opName = data[0];
  if (strcmp(opName, "datatypeConstructor") == 0)
    {
      if (data.length() > 2 ||
          (data.length() == 2 && strcmp(data[1], "coinductive") != 0))
        return false;
      op = DATATYPE_CONSTRUCTOR;
      datatypeData = data.length() == 2 ? data[1] : "";
      return true;
    }
  if (strcmp(opName, "datatypeSelector") == 0)
    {
      if (arity() != 1 || data.length() > 2)
        return false;
      if (data.length() == 2)
        {
          char* end;
          errno = 0;
          long index = strtol(data[1], &end, 10);
          if (end == data[1] || *end != '\0' || errno == ERANGE || index < 0 || index > INT_MAX)
            return false;
          datatypeFieldIndex = index;
          datatypeData = data[1];
        }
      op = DATATYPE_SELECTOR;
      return true;
    }
  if (strcmp(opName, "datatypeUpdater") == 0)
    {
      if (arity() != 2 || data.length() != 1)
        return false;
      op = DATATYPE_UPDATER;
      return true;
    }
  if (strcmp(opName, "datatypeTester") == 0)
    {
      if (arity() != 1 || data.length() != 1)
        return false;
      op = DATATYPE_TESTER;
      return true;
    }
  if (strcmp(opName, "-") == 0)
    {
      op = (arity() == 1) ? UNARY_MINUS : MINUS;
      return true;
    }
  for (const char** p =  operatorNames; *p; ++p)
    {
      if (strcmp(*p, opName) == 0)
	{
	  op = p - operatorNames;
	  return true;
	}
    }
  return FreeSymbol::attachData(opDeclaration, purpose, data);
}

void
SMT_Symbol::copyAttachments(Symbol* original, SymbolMap* map)
{
  SMT_Symbol* orig = safeCast(SMT_Symbol*, original);
  op = orig->op;
  datatypeData = orig->datatypeData;
  datatypeFieldIndex = orig->getDatatypeFieldIndex();
  if (op == DATATYPE_SELECTOR && datatypeFieldIndex != NONE)
    datatypeData = std::to_string(datatypeFieldIndex);
  datatypeConstructor = orig->datatypeConstructor == 0 ? 0 : (map == 0 ? orig->datatypeConstructor : map->translate(orig->datatypeConstructor));
  datatypeSelector = orig->datatypeSelector == 0 ? 0 : (map == 0 ? orig->datatypeSelector : map->translate(orig->datatypeSelector));
  FreeSymbol::copyAttachments(original, map);
}

bool
SMT_Symbol::attachSymbol(const char* purpose, Symbol* symbol)
{
  if (strcmp(purpose, "datatypeConstructor") == 0)
    {
      if (datatypeConstructor != 0 && datatypeConstructor != symbol)
        return false;
      datatypeConstructor = symbol;
      return true;
    }
  if (strcmp(purpose, "datatypeSelector") == 0)
    {
      if (datatypeSelector != 0 && datatypeSelector != symbol)
        return false;
      datatypeSelector = symbol;
      return true;
    }
  return FreeSymbol::attachSymbol(purpose, symbol);
}

void
SMT_Symbol::getSymbolAttachments(Vector<const char*>& purposes, Vector<Symbol*>& symbols)
{
  if (datatypeConstructor != 0)
    {
      purposes.append("datatypeConstructor");
      symbols.append(datatypeConstructor);
    }
  if (datatypeSelector != 0)
    {
      purposes.append("datatypeSelector");
      symbols.append(datatypeSelector);
    }
  FreeSymbol::getSymbolAttachments(purposes, symbols);
}

void
SMT_Symbol::getDataAttachments(const Vector<Sort*>& opDeclaration,
			       Vector<const char*>& purposes,
			       Vector<Vector<const char*> >& data)
{
  // Preserve legacy field positions when metalevel export reorders declarations.
  if (op == DATATYPE_SELECTOR && datatypeData.empty())
    {
      int index = getDatatypeFieldIndex();
      if (index != NONE)
        datatypeData = std::to_string(index);
    }
  if (op != NONE)
    {
      int nrDataAttachments = purposes.length();
      purposes.resize(nrDataAttachments + 1);
      purposes[nrDataAttachments] = "SMT_Symbol";
      data.resize(nrDataAttachments + 1);
      data[nrDataAttachments].resize(datatypeData.empty() ? 1 : 2);
      data[nrDataAttachments][0] = operatorNames[op];
      if (!datatypeData.empty())
        data[nrDataAttachments][1] = datatypeData.c_str();
    }
  FreeSymbol::getDataAttachments(opDeclaration, purposes, data);
}

int
SMT_Symbol::getDatatypeFieldIndex() const
{
  if (datatypeFieldIndex != NONE || op != DATATYPE_SELECTOR || getOpDeclarations().length() != 1)
    return datatypeFieldIndex;
  const Sort* domain = getOpDeclarations()[0].getDomainAndRange()[0];
  Symbol* owner = datatypeConstructor;
  const Vector<Symbol*>& symbols = getModule()->getSymbols();
  if (owner == 0)
    for (Symbol* symbol : symbols)
      if (SMT_Symbol* candidate = dynamic_cast<SMT_Symbol*>(symbol))
        if (candidate->op == DATATYPE_CONSTRUCTOR && candidate->getRangeSort() == domain)
          {
            if (owner != 0)
              return NONE;  // Multiple constructors require explicit ownership.
            owner = candidate;
          }
  if (owner == 0)
    return NONE;
  std::vector<bool> used(owner->arity(), false);
  for (Symbol* symbol : symbols)
    if (SMT_Symbol* selector = dynamic_cast<SMT_Symbol*>(symbol))
      if (selector->op == DATATYPE_SELECTOR && selector->getOpDeclarations().length() == 1 &&
          selector->getOpDeclarations()[0].getDomainAndRange()[0] == domain &&
          (selector->datatypeConstructor == owner || selector->datatypeConstructor == 0) &&
          selector->datatypeFieldIndex >= 0 && selector->datatypeFieldIndex < owner->arity())
        used[selector->datatypeFieldIndex] = true;
  for (Symbol* symbol : symbols)
    if (SMT_Symbol* selector = dynamic_cast<SMT_Symbol*>(symbol))
      if (selector->op == DATATYPE_SELECTOR && selector->getOpDeclarations().length() == 1 &&
          selector->getOpDeclarations()[0].getDomainAndRange()[0] == domain &&
          (selector->datatypeConstructor == owner || selector->datatypeConstructor == 0) &&
          selector->datatypeFieldIndex == NONE)
        {
          int slot = 0;
          while (slot < owner->arity() && used[slot])
            ++slot;
          if (selector == this)
            return slot;
          if (slot < owner->arity())
            used[slot] = true;
        }
  return NONE;
}

void
SMT_Symbol::fillOutSMT_Info(SMT_Info& info)
{
  //
  //	If we are the construction operator for some SMT type, fill out that information.
  //
  switch (op)
    {
    case CONST_TRUE:
      {
	info.setTrueSymbol(this);
	// fall thru
      }
    case CONST_FALSE:
      {
	info.setType(getRangeSort(), SMT_Info::BOOLEAN);
	break;
      }
    case AND:
      {
	info.setConjunctionOperator(this);
	break;
      }
    case EQUALS:
      {
	info.setEqualityOperator(this);
	break;
      }
    case SET_EMPTY:
    case SET_UNIVERSE:
    case SET_UNION:
    case SET_INTERSECTION:
    case SET_DIFFERENCE:
    case SET_COMPLEMENT:
      {
	info.setType(getRangeSort(), SMT_Info::SET);
	break;
      }
    case SET_SINGLETON:
    case SET_INSERT:
    case SET_REMOVE:
      {
	Sort* setSort = getRangeSort();
	info.setType(setSort, SMT_Info::SET);
	if (getOpDeclarations().length() > 0)
	  info.setSetElementSort(setSort, getOpDeclarations()[0].getDomainAndRange()[0]);
	break;
      }
    case SET_MEMBERSHIP:
      {
	if (getOpDeclarations().length() > 0)
	  {
	    const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
	    info.setType(domainAndRange[1], SMT_Info::SET);
	    info.setSetElementSort(domainAndRange[1], domainAndRange[0]);
	  }
	break;
      }
    case SET_SUBSET:
    case SET_CARDINALITY:
      {
	if (getOpDeclarations().length() > 0)
	  info.setType(getOpDeclarations()[0].getDomainAndRange()[0], SMT_Info::SET);
	break;
      }
    case ARRAY_CONST:
      {
        Sort* arraySort = getRangeSort();
        info.setType(arraySort, SMT_Info::ARRAY);
        if (getOpDeclarations().length() > 0)
          info.setArrayValueSort(arraySort, getOpDeclarations()[0].getDomainAndRange()[0]);
        break;
      }
    case ARRAY_STORE:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            Sort* arraySort = domainAndRange[0];
            Sort* indexSort = domainAndRange[1];
            Sort* valueSort = domainAndRange[2];
            info.setType(arraySort, SMT_Info::ARRAY);
            info.setArrayIndexSort(arraySort, indexSort);
            info.setArrayValueSort(arraySort, valueSort);
          }
        break;
      }
    case ARRAY_SELECT:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            Sort* arraySort = domainAndRange[0];
            Sort* indexSort = domainAndRange[1];
            Sort* valueSort = domainAndRange[2];
            info.setType(arraySort, SMT_Info::ARRAY);
            info.setArrayIndexSort(arraySort, indexSort);
            info.setArrayValueSort(arraySort, valueSort);
          }
        break;
      }
    case EQUAL_RANGE:
      {
        if (getOpDeclarations().length() > 0)
          info.setType(getOpDeclarations()[0].getDomainAndRange()[0], SMT_Info::ARRAY);
        break;
      }
    case SEQ_EMPTY:
      {
        info.setType(getRangeSort(), SMT_Info::SEQUENCE);
        break;
      }
    case SEQ_UNIT:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            Sort* elementSort = domainAndRange[0];
            Sort* seqSort = getRangeSort();
            info.setType(seqSort, SMT_Info::SEQUENCE);
            info.setSeqElementSort(seqSort, elementSort);
          }
        break;
      }
    case SEQ_LENGTH:
      {
        if (getOpDeclarations().length() > 0)
          info.setType(getOpDeclarations()[0].getDomainAndRange()[0], SMT_Info::SEQUENCE);
        break;
      }
    case SEQ_NTH:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            Sort* seqSort = domainAndRange[0];
            Sort* elementSort = domainAndRange[2];
            info.setType(seqSort, SMT_Info::SEQUENCE);
            info.setSeqElementSort(seqSort, elementSort);
          }
        break;
      }
    case SEQ_AT:
      {
        if (getOpDeclarations().length() > 0)
          info.setType(getOpDeclarations()[0].getDomainAndRange()[0], SMT_Info::SEQUENCE);
        break;
      }
    case SEQ_UPDATE:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            info.setType(domainAndRange[0], SMT_Info::SEQUENCE);
          }
        break;
      }
    case SEQ_EXTRACT:
    case SEQ_CONCAT:
    case SEQ_REVERSE:
    case SEQ_PREFIX:
    case SEQ_SUFFIX:
      {
        if (getOpDeclarations().length() > 0)
          info.setType(getOpDeclarations()[0].getDomainAndRange()[0], SMT_Info::SEQUENCE);
        break;
      }
    case SEQ_CONTAINS:
    case SEQ_INDEX_OF:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            info.setType(domainAndRange[0], SMT_Info::SEQUENCE);
          }
        break;
      }
    case SEQ_REPLACE:
    case SEQ_REPLACE_ALL:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            info.setType(domainAndRange[0], SMT_Info::SEQUENCE);
          }
        break;
      }
    case DATATYPE_CONSTRUCTOR:
      {
        info.setType(getRangeSort(), SMT_Info::DATATYPE);
        info.setDatatypeConstructor(getRangeSort(), this);
        break;
      }
    case DATATYPE_SELECTOR:
    case DATATYPE_UPDATER:
    case DATATYPE_TESTER:
      {
        if (getOpDeclarations().length() > 0)
          {
            const Vector<Sort*>& domainAndRange = getOpDeclarations()[0].getDomainAndRange();
            info.setType(domainAndRange[0], SMT_Info::DATATYPE);
            if (op == DATATYPE_SELECTOR)
              info.setDatatypeSelector(domainAndRange[0], this);
          }
        break;
      }

    default:
      break;
    }
}
