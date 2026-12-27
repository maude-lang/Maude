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
//      Class for symbols representing SMT operators.
//
#ifndef _SMT_Symbol_hh_
#define _SMT_Symbol_hh_
#include "freeSymbol.hh"
#include "SMT_Base.hh"
#include <string>

class SMT_Symbol : public FreeSymbol, public SMT_Base
{
public:
  enum OPERATORS
    {
      //
      //	Boolean stuff.
      //
      CONST_TRUE,
      CONST_FALSE,
      NOT,
      AND,
      OR,
      XOR,
      IMPLIES,
      //
      //	Polymorphic Boolean stuff.
      //
      EQUALS,
      NOT_EQUALS,
      ITE,
      //
      //	Integer stuff.
      //
      UNARY_MINUS,
      MINUS,
      PLUS,
      MULT,
      DIV,
      MOD,
      //
      //	Integer tests.
      //
      LT,
      LEQ,
      GT,
      GEQ,
      DIVISIBLE,
      //
      //	Stuff that is extra to reals.
      //
      REAL_DIVISION,
      TO_REAL,
      TO_INTEGER,
      IS_INTEGER,
      //
      //	Set stuff.
      //
      SET_MEMBERSHIP,
      SET_UNION,
      SET_INTERSECTION,
      SET_DIFFERENCE,
      SET_SUBSET,
      SET_EMPTY,
      SET_CARDINALITY,
      SET_SINGLETON,
      SET_INSERT,
      SET_REMOVE,
      SET_COMPLEMENT,
      SET_UNIVERSE,
      //
      //	Array stuff
      //
      ARRAY_CONST,
      ARRAY_STORE,
      ARRAY_SELECT,
      EQUAL_RANGE,
      //
      //	Sequence stuff
      //
      SEQ_EMPTY,
      SEQ_UNIT,
      SEQ_LENGTH,
      SEQ_NTH,
      SEQ_UPDATE,
      SEQ_EXTRACT,
      SEQ_CONCAT,
      SEQ_AT,
      SEQ_CONTAINS,
      SEQ_INDEX_OF,
      SEQ_REPLACE,
      SEQ_REPLACE_ALL,
      SEQ_REVERSE,
      SEQ_PREFIX,
      SEQ_SUFFIX,
      // Algebraic datatype operators. Symbol hooks identify constructors and
      // selectors, so ownership survives module instantiation and renaming.
      DATATYPE_CONSTRUCTOR,
      DATATYPE_SELECTOR,
      DATATYPE_UPDATER,
      DATATYPE_TESTER,
    };

  SMT_Symbol(int id, int arity);
  //
  //	Standard functionality for managing hooks.
  //
  bool attachData(const Vector<Sort*>& opDeclaration,
		  const char* purpose,
		  const Vector<const char*>& data);
  void copyAttachments(Symbol* original, SymbolMap* map);
  bool attachSymbol(const char* purpose, Symbol* symbol);
  void getDataAttachments(const Vector<Sort*>& opDeclaration,
			  Vector<const char*>& purposes,
			  Vector<Vector<const char*> >& data);
  void getSymbolAttachments(Vector<const char*>& purposes, Vector<Symbol*>& symbols);
  //
  //	For SMT_Base.
  //
  void fillOutSMT_Info(SMT_Info& info);
  //
  //	Our main added functionality.
  //
  int getOperator() const;
  Symbol* getDatatypeConstructorTarget() const { return datatypeConstructor; }
  Symbol* getDatatypeSelectorTarget() const { return datatypeSelector; }
  int getDatatypeFieldIndex() const;
  bool isCoDatatypeConstructor() const { return datatypeData == "coinductive"; }

private:
  static const char* operatorNames[];

  int op;
  Symbol* datatypeConstructor;
  Symbol* datatypeSelector;
  int datatypeFieldIndex;
  std::string datatypeData;
};

inline int
SMT_Symbol::getOperator() const
{
  return op;
}

#endif
