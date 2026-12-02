/*

    This file is part of the Maude 3 interpreter.

    Copyright 1997-2017 SRI International, Menlo Park, CA 94025, USA.
    Copyright 2025 Universidad Complutense de Madrid, 28040 Madrid, Spain.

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
//      Implementation for class VariableGenerator (cvc5 version)
//

//      utility stuff
#include "macros.hh"
#include <functional>
#include <set>

//      forward declarations
#include "interface.hh"
#include "core.hh"
#include "variable.hh"
#include "mixfix.hh"
#include "SMT.hh"

//      interface class definitions
#include "symbol.hh"
#include "term.hh"

//	variable class definitions
#include "variableDagNode.hh"
#include "variableTerm.hh"

#include "freeDagNode.hh"

//	SMT class defintions
#include "SMT_Symbol.hh"
#include "SMT_NumberSymbol.hh"
#include "SMT_NumberDagNode.hh"

//	front end class definitions
#include "token.hh"
#include "variableGenerator.hh"

using kind = cvc5::Kind;

namespace
{
bool needsExperimentalArrays(DagNode* dag)
{
  // Inspect the Maude operators: some cvc5 versions expose EQ_RANGE as INTERNAL_KIND.
  if (SMT_Symbol* symbol = dynamic_cast<SMT_Symbol*>(dag->symbol()))
    {
      if (symbol->getOperator() == SMT_Symbol::ARRAY_CONST ||
          symbol->getOperator() == SMT_Symbol::EQUAL_RANGE)
        return true;
      FreeDagNode* node = safeCast(FreeDagNode*, dag);
      for (int i = 0; i < symbol->arity(); ++i)
        if (needsExperimentalArrays(node->getArgument(i)))
          return true;
    }
  return false;
}
}

VariableGenerator::VariableGenerator(const SMT_Info& smtInfo)
  : smtInfo(smtInfo), smtSolver(termManager)
{
  smtSolver.setOption("sets-exp", "true");
  smtSolver.setOption("arrays-exp", "true");
  smtSolver.push();  // make a new context so we have a clean context to pop() back to
  pushCount = 0;
  hasAssertions = false;
}

VariableGenerator::~VariableGenerator()
{
  variableMap.clear();  // need to get rid of cvc5::Term objects before the attribute termManager is destroyed
  datatypeConstructorTerms.clear();
  datatypeTesterTerms.clear();
  datatypeSelectorTerms.clear();
  datatypeUpdaterTerms.clear();
  datatypeSortMap.clear();  // cvc5::Sort instances likewise belong to termManager
}

VariableGenerator::Result
VariableGenerator::assertDag(DagNode* dag)
{
  cvc5::Term e = makeBooleanExpr(dag);
  if (e.isNull())
    return BAD_DAG;

  try
    {
      smtSolver.assertFormula(e);
      hasAssertions = true;
    }
  catch (const cvc5::CVC5ApiException&)
    {
      IssueWarning("Caught cvc5::CVC5ApiException - giving up.");
      //
      //	An expression outside of the supported logic - e.g. nonlinear.
      //
      return SAT_UNKNOWN;
    }
  //
  //	While assertFormula() returns a Result, it may be unknown since
  //	it doesn't do a full sat solve.
  //
  cvc5::Result result;
  try
    {
      result = smtSolver.checkSat();
      DebugAdvisory("cvc5 checkSat() returned " << result);
    }
  catch (const cvc5::CVC5ApiException&)
    {
      IssueWarning("Caught cvc5::CVC5ApiException - giving up.");
      //
      //	An expression outside of the supported logic - e.g. nonlinear.
      //
      return SAT_UNKNOWN;
    }

  if (result.isUnknown())
    {
      IssueWarning("CVC5 not able to determine satisfiability  - giving up.");
      return SAT_UNKNOWN;
    }
  return result.isUnsat() ? UNSAT : SAT;
}

VariableGenerator::Result
VariableGenerator::checkDag(DagNode* dag)
{
  cvc5::Term e = makeBooleanExpr(dag);
  if (e.isNull())
    return BAD_DAG;

  cvc5::Result result;
  try
    {
      // Use non-incremental solving for standalone set-cardinality checks.
      // SMT rewriting keeps the main solver's assertions and scopes.
      if (!hasAssertions && pushCount == 0)
        {
          cvc5::Solver oneShotSolver(termManager);
          oneShotSolver.setOption("sets-exp", "true");
          // Enabling arrays-exp for set-only queries makes cardinality incomplete.
          if (needsExperimentalArrays(dag))
            oneShotSolver.setOption("arrays-exp", "true");
          oneShotSolver.assertFormula(e);
          result = oneShotSolver.checkSat();
        }
      else
        result = smtSolver.checkSatAssuming(e);
      DebugAdvisory("cvc5 checkSat() returned " << result);
    }
  catch (const cvc5::CVC5ApiException& e)
    {
      cout << e.what() << endl;
      IssueWarning("Caught cvc5::CVC5ApiException - giving up.");
      //
      //	An expression outside of the supported logic - e.g. nonlinear.
      //
      return SAT_UNKNOWN;
    }

  if (result.isUnknown())
    {
      IssueWarning("cvc5 not able to determine satisfiability  - giving up.");
      return SAT_UNKNOWN;
    }
  return result.isUnsat() ? UNSAT : SAT;
}

inline void
VariableGenerator::clearAssertions()
{
  while (pushCount > 0)
    {
      smtSolver.pop();
      --pushCount;
    }
  smtSolver.pop();  // get back to original clean context
  smtSolver.push();  // make a new context so we don't pollute the context we want to pop back to
  hasAssertions = false;
}

inline void
VariableGenerator::push()
{
  smtSolver.push();
  ++pushCount;
}

inline void
VariableGenerator::pop()
{
  Assert(pushCount > 0, "bad pop");
  smtSolver.pop();
  --pushCount;
}

cvc5::Term
VariableGenerator::makeVariable(VariableDagNode* v)
{
  //
  //	We first compute the <index of sort within module, name> pair that
  //	we use to index variables.
  //
  Symbol* s = v->symbol();
  Sort* sort = s->getRangeSort();
  int sortIndexWithinModule = sort->getIndexWithinModule();
  int id = v->id();
  SortIndexVariableNamePair p(sortIndexWithinModule, id);
  //
  //	If we have already converted this variable, we return the cached
  //	expression, to avoid cvc5 making a distinct variable of the same name
  //	and type.
  //
  VariableMap::const_iterator i = variableMap.find(p);
  if (i != variableMap.end())
    return i->second;
  //
  //	Haven't seen this variable before - need to corresponding cvc5 sort.
  //
  cvc5::Sort type;
  switch (smtInfo.getType(sort))
    {
    case SMT_Info::NOT_SMT:
      {
	IssueWarning("Variable " << QUOTE(static_cast<DagNode*>(v)) << " does not belong to an SMT sort.");
	return cvc5::Term();
      }
    case SMT_Info::BOOLEAN:
      {
	DebugAdvisory("made Boolean variable " << static_cast<DagNode*>(v));
	type = termManager.getBooleanSort();
	break;
      }
    case SMT_Info::INTEGER:
      {
	DebugAdvisory("made Integer variable " << static_cast<DagNode*>(v));
	type = termManager.getIntegerSort();
	break;
      }
    case SMT_Info::REAL:
      {
	type = termManager.getRealSort();
	DebugAdvisory("made Real variable " << static_cast<DagNode*>(v));
	break;
      }
    case SMT_Info::SET:
    case SMT_Info::ARRAY:
    case SMT_Info::SEQUENCE:
    case SMT_Info::DATATYPE:
      {
	type = getSmtSort(sort);
	if (type.isNull())
	  {
            IssueWarning("Unable to determine the SMT sort of variable " <<
			 QUOTE(static_cast<DagNode*>(v)) << '.');
	    return cvc5::Term();
	  }
        DebugAdvisory("made SMT collection variable " << static_cast<DagNode*>(v));
	break;
      }
    }
  //
  //	Get the name as a C string, make the new variable and cache it under the pair.
  //
  const char* name = Token::name(id);
  //
  // We do not use mkVar but mkConst because the former is for bound variables
  //
  cvc5::Term newVariable = termManager.mkConst(type, name);
  variableMap.insert(VariableMap::value_type(p, newVariable));
  return newVariable;
}

cvc5::Term
VariableGenerator::makeBooleanExpr(DagNode* dag)
{
  cvc5::Term e;
  //
  //	Term construction itself can throw. cvc5 rejects a
  //	set.member whose element sort disagrees with the set's element
  //	sort... If not caught, we exit the interpreter, so we flag
  //	it as a warning and a null term (a bad dag)
  //
  try
    {
      if (SMT_Symbol* s = dynamic_cast<SMT_Symbol*>(dag->symbol()))
	{
	  Sort* rangeSort = s->getRangeSort();
	  if (smtInfo.getType(rangeSort) == SMT_Info::BOOLEAN)
	    {
	      e = dagToCvc5(dag);
	      DebugAdvisory("Maude: " << dag << "  cvc5: " << e);
	    }
	}
      else if (VariableDagNode* v = dynamic_cast<VariableDagNode*>(dag))
	{
	  Sort* rangeSort = v->symbol()->getRangeSort();
	  if (smtInfo.getType(rangeSort) == SMT_Info::BOOLEAN)
	    e = makeVariable(v);
	}
    }
  catch (const cvc5::CVC5ApiException& x)
    {
      IssueWarning("cvc5 rejected a subterm of " << QUOTE(dag) << ": " << x.what());
      return cvc5::Term();
    }

  WarningCheck(!e.isNull(), "Expecting an SMT Boolean expression but saw but saw " << dag);
  return e;
}

cvc5::Sort
VariableGenerator::getSmtSort(const Sort* sort)
{
  switch (smtInfo.getType(sort))
    {
    case SMT_Info::BOOLEAN:
      return termManager.getBooleanSort();
    case SMT_Info::INTEGER:
      return termManager.getIntegerSort();
    case SMT_Info::REAL:
      return termManager.getRealSort();
    case SMT_Info::SET:
      {
	//
	//	The element sort is recorded when the module's SMT_Info was
	//	filled out from the dec of the ops that
	//	mention a set AND its elements. Recursing means sets of
	//	sets would work if we want via a view!
	//
	const Sort* elementSort = smtInfo.getSetElementSort(sort);
	if (elementSort == 0)
	  return cvc5::Sort();
	cvc5::Sort e = getSmtSort(elementSort);
	if (e.isNull())
	  return cvc5::Sort();
	return termManager.mkSetSort(e);
      }
    case SMT_Info::ARRAY:
      {
	const Sort* indexSort = smtInfo.getArrayIndexSort(sort);
	const Sort* valueSort = smtInfo.getArrayValueSort(sort);
	if (indexSort == 0 || valueSort == 0)
	  return cvc5::Sort();
	cvc5::Sort i = getSmtSort(indexSort);
	cvc5::Sort v = getSmtSort(valueSort);
	if (i.isNull() || v.isNull())
	  return cvc5::Sort();
	return termManager.mkArraySort(i, v);
      }
    case SMT_Info::SEQUENCE:
      {
	const Sort* elementSort = smtInfo.getSeqElementSort(sort);
	if (elementSort == 0)
	  return cvc5::Sort();
	cvc5::Sort e = getSmtSort(elementSort);
	if (e.isNull())
	  return cvc5::Sort();
	return termManager.mkSequenceSort(e);
      }
    case SMT_Info::DATATYPE:
      return makeDatatypeSort(sort);
    default:
      return cvc5::Sort();
    }
}

cvc5::Sort
VariableGenerator::makeDatatypeSort(const Sort* sort)
{
  int index = sort->getIndexWithinModule();
  auto cached = datatypeSortMap.find(index);
  if (cached != datatypeSortMap.end())
    return cached->second;

  // Resolve mutually recursive sorts together, including collection-valued fields.
  std::vector<const Sort*> sorts;
  std::set<const Sort*> visited;
  std::function<void(const Sort*)> collect = [&](const Sort* candidate)
    {
      if (candidate == 0 || !visited.insert(candidate).second)
        return;
      switch (smtInfo.getType(candidate))
        {
        case SMT_Info::DATATYPE:
          if (datatypeSortMap.find(candidate->getIndexWithinModule()) == datatypeSortMap.end())
            sorts.push_back(candidate);
          break;
        case SMT_Info::SET:
          collect(smtInfo.getSetElementSort(candidate));
          break;
        case SMT_Info::ARRAY:
          collect(smtInfo.getArrayIndexSort(candidate));
          collect(smtInfo.getArrayValueSort(candidate));
          break;
        case SMT_Info::SEQUENCE:
          collect(smtInfo.getSeqElementSort(candidate));
          break;
        default:
          break;
        }
    };
  collect(sort);
  for (size_t i = 0; i < sorts.size(); ++i)
    {
      for (Symbol* constructor : smtInfo.getDatatypeConstructors(sorts[i]))
        {
          if (constructor->getOpDeclarations().length() != 1)
            {
              IssueWarning("SMT datatype constructors require one unambiguous operator declaration.");
              return cvc5::Sort();
            }
          const Vector<Sort*>& signature = constructor->getOpDeclarations()[0].getDomainAndRange();
          for (int j = 0; j < constructor->arity(); ++j)
            collect(signature[j]);
        }
    }

  auto datatypeName = [](const Sort* s)
    { return std::string("maude_dt_") + std::to_string(s->getIndexWithinModule()); };
  std::map<const Sort*, cvc5::Sort> unresolved;
  for (const Sort* s : sorts)
    unresolved[s] = termManager.mkUnresolvedDatatypeSort(datatypeName(s));
  std::function<cvc5::Sort(const Sort*)> fieldSort = [&](const Sort* s) -> cvc5::Sort
    {
      if (s == 0)
        return cvc5::Sort();
      auto pending = unresolved.find(s);
      if (pending != unresolved.end())
        return pending->second;
      switch (smtInfo.getType(s))
        {
        case SMT_Info::SET:
          {
            cvc5::Sort element = fieldSort(smtInfo.getSetElementSort(s));
            return element.isNull() ? cvc5::Sort() : termManager.mkSetSort(element);
          }
        case SMT_Info::ARRAY:
          {
            cvc5::Sort key = fieldSort(smtInfo.getArrayIndexSort(s));
            cvc5::Sort value = fieldSort(smtInfo.getArrayValueSort(s));
            return key.isNull() || value.isNull() ? cvc5::Sort() : termManager.mkArraySort(key, value);
          }
        case SMT_Info::SEQUENCE:
          {
            cvc5::Sort element = fieldSort(smtInfo.getSeqElementSort(s));
            return element.isNull() ? cvc5::Sort() : termManager.mkSequenceSort(element);
          }
        default:
          return getSmtSort(s);
        }
    };

  // Several Maude selectors may name the same native field.
  typedef std::vector<std::vector<Symbol*> > FieldSelectors;
  std::map<Symbol*, FieldSelectors> fields;
  std::vector<cvc5::DatatypeDecl> declarations;
  for (const Sort* s : sorts)
    {
      const auto& constructors = smtInfo.getDatatypeConstructors(s);
      if (constructors.empty())
        {
          IssueWarning("SMT datatype " << QUOTE(Token::name(s->id())) << " has no constructor.");
          return cvc5::Sort();
        }
      bool coinductive = safeCast(SMT_Symbol*, constructors[0])->isCoDatatypeConstructor();
      for (Symbol* constructor : constructors)
        {
          if (safeCast(SMT_Symbol*, constructor)->isCoDatatypeConstructor() != coinductive)
            {
              IssueWarning("All constructors of an SMT datatype must agree on coinductive semantics.");
              return cvc5::Sort();
            }
          fields[constructor].resize(constructor->arity());
        }
      for (Symbol* symbol : smtInfo.getDatatypeSelectors(s))
        {
          SMT_Symbol* selector = safeCast(SMT_Symbol*, symbol);
          Symbol* owner = selector->getDatatypeConstructorTarget();
          if (owner == 0 && constructors.size() == 1)
            owner = constructors[0];
          if (owner == 0 || fields.find(owner) == fields.end() || owner->getRangeSort() != s ||
              selector->getOpDeclarations().length() != 1)
            {
              IssueWarning("SMT selector " << QUOTE(Token::name(selector->id())) <<
                           " requires a datatypeConstructor op-hook identifying its constructor.");
              return cvc5::Sort();
            }
          int slot = selector->getDatatypeFieldIndex();
          FieldSelectors& slots = fields[owner];
          if (slot == NONE)
            {
              slot = 0;
              while (slot < owner->arity() && !slots[slot].empty())
                ++slot;
            }
          const Vector<Sort*>& signature = selector->getOpDeclarations()[0].getDomainAndRange();
          const Vector<Sort*>& ctorSignature = owner->getOpDeclarations()[0].getDomainAndRange();
          if (slot < 0 || slot >= owner->arity() || signature[1] != ctorSignature[slot])
            {
              IssueWarning("SMT selector " << QUOTE(Token::name(selector->id())) <<
                           " has an invalid constructor field index or result sort.");
              return cvc5::Sort();
            }
          slots[slot].push_back(selector);
        }
      cvc5::DatatypeDecl declaration = termManager.mkDatatypeDecl(datatypeName(s), coinductive);
      for (size_t j = 0; j < constructors.size(); ++j)
        {
          Symbol* constructor = constructors[j];
          cvc5::DatatypeConstructorDecl ctor = termManager.mkDatatypeConstructorDecl(
            std::string(Token::name(constructor->id())) + "_" + std::to_string(j));
          const Vector<Sort*>& signature = constructor->getOpDeclarations()[0].getDomainAndRange();
          for (int k = 0; k < constructor->arity(); ++k)
            {
              cvc5::Sort field = fieldSort(signature[k]);
              if (field.isNull())
                {
                  IssueWarning("Unsupported SMT field sort in constructor " << QUOTE(Token::name(constructor->id())) << '.');
                  return cvc5::Sort();
                }
              ctor.addSelector("field_" + std::to_string(j) + "_" + std::to_string(k), field);
            }
          declaration.addConstructor(ctor);
        }
      declarations.push_back(declaration);
    }

  std::vector<cvc5::Sort> built = termManager.mkDatatypeSorts(declarations);
  for (size_t i = 0; i < sorts.size(); ++i)
    {
      datatypeSortMap[sorts[i]->getIndexWithinModule()] = built[i];
      cvc5::Datatype datatype = built[i].getDatatype();
      const auto& constructors = smtInfo.getDatatypeConstructors(sorts[i]);
      for (size_t j = 0; j < constructors.size(); ++j)
        {
          Symbol* constructor = constructors[j];
          datatypeConstructorTerms[constructor] = datatype[j].getTerm();
          datatypeTesterTerms[constructor] = datatype[j].getTesterTerm();
          for (int k = 0; k < constructor->arity(); ++k)
            for (Symbol* selector : fields[constructor][k])
              {
                datatypeSelectorTerms[selector] = datatype[j][k].getTerm();
                datatypeUpdaterTerms[selector] = datatype[j][k].getUpdaterTerm();
              }
        }
    }
  return datatypeSortMap[index];
}

cvc5::Term
VariableGenerator::makeNumberConstant(const mpq_class& rational, bool asInteger)
{
  //
  //	We would like to do:
  //	  return em.mkReal(rational);
  //	but cvc5 makes the required constructor private thus we have this ugliness.
  //
  if (asInteger)
    return termManager.mkInteger(rational.get_str());
  else
    return termManager.mkReal(rational.get_str());
}

cvc5::Term
VariableGenerator::dagToCvc5(DagNode* dag)
{
  //
  //	Deal with number constants (cvc5 distinguishes between integers and reals)
  //
  if (SMT_NumberDagNode* n = dynamic_cast<SMT_NumberDagNode*>(dag))
    {
      Sort* sort = n->symbol()->getRangeSort();
      return makeNumberConstant(n->getValue(), smtInfo.getType(sort) == SMT_Info::INTEGER);
     }
  //
  //	Deal with variables.
  //
  if (VariableDagNode* v = dynamic_cast<VariableDagNode*>(dag))
    return makeVariable(v);
  //
  //	Otherwise we expect an SMT_Symbol on top of 0 or more arguments.
  //
  if (SMT_Symbol* s = dynamic_cast<SMT_Symbol*>(dag->symbol()))
    {
      int nrArgs = s->arity();
      std::vector<cvc5::Term> exprs(nrArgs);
      FreeDagNode* f = safeCast(FreeDagNode*, dag);

      for (int i = 0; i < nrArgs; ++i)
	{
	  cvc5::Term expr = dagToCvc5(f->getArgument(i));
	  if (expr.isNull())
	    return expr;
	  exprs[i] = expr;
	}

      switch (s->getOperator())
	{
	  //
	  //	Boolean stuff.
	  //
	case SMT_Symbol::CONST_TRUE:
	  {
	    return termManager.mkTrue();
	  }
	case SMT_Symbol::CONST_FALSE:
	  {
	    return termManager.mkFalse();
	  }
	case SMT_Symbol::NOT:
	  {
	    return termManager.mkTerm(kind::NOT, exprs);
	  }
	case SMT_Symbol::AND:
	  {
	    return termManager.mkTerm(kind::AND, exprs);
	  }
	case SMT_Symbol::OR:
	  {
	    return termManager.mkTerm(kind::OR, exprs);
	  }
	case SMT_Symbol::XOR:
	  {
	    return termManager.mkTerm(kind::XOR, exprs);
	  }
	case SMT_Symbol::IMPLIES:
	  {
	    return termManager.mkTerm(kind::IMPLIES, exprs);
	  }
	  //
	  //	Polymorphic Boolean stuff.
	  //
	case SMT_Symbol::EQUALS:
	  {
	    return termManager.mkTerm(kind::EQUAL, exprs);
	  }
	case SMT_Symbol::NOT_EQUALS:
	  {
	    return termManager.mkTerm(kind::DISTINCT, exprs);
	  }
	case SMT_Symbol::ITE:
	  {
	    return termManager.mkTerm(kind::ITE, exprs);
	  }
	  //
	  //	Integer stuff.
	  //
	case SMT_Symbol::UNARY_MINUS:
	  {
	    return termManager.mkTerm(kind::NEG, exprs);
	  }
	case SMT_Symbol::MINUS:
	  {
	    return termManager.mkTerm(kind::SUB, exprs);
	  }
	case SMT_Symbol::PLUS:
	  {
	    return termManager.mkTerm(kind::ADD, exprs);
	  }
	case SMT_Symbol::MULT:
	  {
	    return termManager.mkTerm(kind::MULT, exprs);
	  }
	case SMT_Symbol::DIV:
	  {
	    return termManager.mkTerm(kind::INTS_DIVISION, exprs);
	  }
	case SMT_Symbol::MOD:
	  {
	    return termManager.mkTerm(kind::INTS_MODULUS, exprs);
	  }
	  //
	  //	Integer tests.
	  //
	case SMT_Symbol::LT:
	  {
	    return termManager.mkTerm(kind::LT, exprs);
	  }
	case SMT_Symbol::LEQ:
	  {
	    return termManager.mkTerm(kind::LEQ, exprs);
	  }
	case SMT_Symbol::GT:
	  {
	    return termManager.mkTerm(kind::GT, exprs);
	  }
	case SMT_Symbol::GEQ:
	  {
	    return termManager.mkTerm(kind::GEQ, exprs);
	  }
	case SMT_Symbol::DIVISIBLE:
	  {
	    //
	    //	Second argument must be a positive constant.
	    //	Typing ensures it is an integer.
	    //
	    DagNode* a = f->getArgument(1);
	    if (SMT_NumberDagNode* n = dynamic_cast<SMT_NumberDagNode*>(a))
	      {
		const mpq_class& rat = n->getValue();
		if (rat > 0)
		  {
		    cvc5::Op divOp = termManager.mkOp(kind::DIVISIBLE, rat.get_str());
		    exprs.resize(1);
		    return termManager.mkTerm(divOp, exprs);
		  }
	      }
	    IssueWarning("bad divisor in " << QUOTE(dag) << ".");
	    goto fail;
	  }
	  //
	  //	Stuff that is extra to reals.
	  //
	case SMT_Symbol::REAL_DIVISION:
	  {
	    return termManager.mkTerm(kind::DIVISION, exprs);
	  }
	case SMT_Symbol::TO_REAL:
	  {
	    return termManager.mkTerm(kind::TO_REAL, exprs);
	  }
	case SMT_Symbol::TO_INTEGER:
	  {
	    return termManager.mkTerm(kind::TO_INTEGER, exprs);
	  }
	case SMT_Symbol::IS_INTEGER:
	  {
	    return termManager.mkTerm(kind::IS_INTEGER, exprs);
	  }
	  //
	  //	Set stuff.
	  //
	case SMT_Symbol::SET_MEMBERSHIP:
	  {
	    return termManager.mkTerm(kind::SET_MEMBER, exprs);
	  }
	case SMT_Symbol::SET_UNION:
	  {
	    return termManager.mkTerm(kind::SET_UNION, exprs);
	  }
	case SMT_Symbol::SET_INTERSECTION:
	  {
	    return termManager.mkTerm(kind::SET_INTER, exprs);
	  }
	case SMT_Symbol::SET_DIFFERENCE:
	  {
	    return termManager.mkTerm(kind::SET_MINUS, exprs);
	  }
	case SMT_Symbol::SET_SUBSET:
	  {
	    return termManager.mkTerm(kind::SET_SUBSET, exprs);
	  }
	case SMT_Symbol::SET_INSERT:
	  {
	    //
	    //	cvc5 has set.insert but it is variadic sugar for union with
	    //	a singleton so we do that instead
	    //
	    cvc5::Term singleton = termManager.mkTerm(kind::SET_SINGLETON, {exprs[0]});
	    return termManager.mkTerm(kind::SET_UNION, {singleton, exprs[1]});
	  }
	case SMT_Symbol::SET_REMOVE:
	  {
	    //
	    //	No cvc5 kind for this - removing an element is set difference
	    //	with a singleton and this is a no-op when the element is
	    //	absent
	    //
	    cvc5::Term singleton = termManager.mkTerm(kind::SET_SINGLETON, {exprs[0]});
	    return termManager.mkTerm(kind::SET_MINUS, {exprs[1], singleton});
	  }
	case SMT_Symbol::SET_COMPLEMENT:
	  {
	    cvc5::Term set = exprs[0];
	    cvc5::Term universe = termManager.mkUniverseSet(set.getSort());
	    return termManager.mkTerm(kind::SET_MINUS, {universe, set});
	  }
	case SMT_Symbol::SET_EMPTY:
	case SMT_Symbol::SET_UNIVERSE:
	  {
	    //
	    //	Nullary constant: the cvc5 sort comes from our range sort
	    //	via the element sort recorded in SMT_Info, rather than from
	    //	a dummy argument used only for its sort
	    //
	    cvc5::Sort setSort = getSmtSort(s->getRangeSort());
	    if (setSort.isNull())
	      {
		IssueWarning("Unable to determine the element sort of " << QUOTE(dag) << '.');
		goto fail;
	      }
	    return (s->getOperator() == SMT_Symbol::SET_EMPTY) ?
	      termManager.mkEmptySet(setSort) : termManager.mkUniverseSet(setSort);
	  }
	case SMT_Symbol::SET_SINGLETON:
	  {
	    return termManager.mkTerm(kind::SET_SINGLETON, exprs);
	  }
	case SMT_Symbol::SET_CARDINALITY:
	  {
	    return termManager.mkTerm(kind::SET_CARD, exprs);
	  }

	case SMT_Symbol::ARRAY_CONST:
	  {
	    cvc5::Sort arraySort = getSmtSort(s->getRangeSort());
	    if (arraySort.isNull())
	      {
		IssueWarning("Unable to determine the array sort of " << QUOTE(dag) << '.');
		goto fail;
	      }
	    // cvc5 accepts a value, rather than an arbitrary symbolic term, here.
	    return termManager.mkConstArray(arraySort, exprs[0]);
	  }
	case SMT_Symbol::ARRAY_STORE:
	  {
	    return termManager.mkTerm(kind::STORE, exprs);
	  }
	case SMT_Symbol::ARRAY_SELECT:
	  {
	    return termManager.mkTerm(kind::SELECT, exprs);
	  }
	case SMT_Symbol::EQUAL_RANGE:
	  {
	    return termManager.mkTerm(kind::EQ_RANGE, exprs);
	  }
	case SMT_Symbol::SEQ_EMPTY:
	  {
	    const Sort* elementSort = smtInfo.getSeqElementSort(s->getRangeSort());
	    if (elementSort == 0)
	      {
	        IssueWarning("Unable to determine the sequence sort of " << QUOTE(dag) << '.');
	        goto fail;
	      }
	    cvc5::Sort element = getSmtSort(elementSort);
	    if (element.isNull())
	      {
	        IssueWarning("Unable to determine the sequence element sort of " << QUOTE(dag) << '.');
	        goto fail;
	      }
	    return termManager.mkEmptySequence(element);
	  }
	case SMT_Symbol::SEQ_UNIT:
	  {
	    return termManager.mkTerm(kind::SEQ_UNIT, exprs);
	  }
	case SMT_Symbol::SEQ_LENGTH:
	  {
	    return termManager.mkTerm(kind::SEQ_LENGTH, exprs);
	  }
	case SMT_Symbol::SEQ_NTH:
	  {
	    return termManager.mkTerm(kind::SEQ_NTH, exprs);
	  }
	case SMT_Symbol::SEQ_AT:
	  {
	    return termManager.mkTerm(kind::SEQ_AT, exprs);
	  }
	case SMT_Symbol::SEQ_UPDATE:
	  {
	    return termManager.mkTerm(kind::SEQ_UPDATE, exprs);
	  }
	case SMT_Symbol::SEQ_EXTRACT:
	  {
	    return termManager.mkTerm(kind::SEQ_EXTRACT, exprs);
	  }
	case SMT_Symbol::SEQ_CONCAT:
	  {
	    return termManager.mkTerm(kind::SEQ_CONCAT, exprs);
	  }
	case SMT_Symbol::SEQ_CONTAINS:
	  {
	    return termManager.mkTerm(kind::SEQ_CONTAINS, exprs);
	  }
	case SMT_Symbol::SEQ_INDEX_OF:
	  {
	    return termManager.mkTerm(kind::SEQ_INDEXOF, exprs);
	  }
	case SMT_Symbol::SEQ_REPLACE:
	  {
	    return termManager.mkTerm(kind::SEQ_REPLACE, exprs);
	  }
	case SMT_Symbol::SEQ_REPLACE_ALL:
	  {
	    return termManager.mkTerm(kind::SEQ_REPLACE_ALL, exprs);
	  }
	case SMT_Symbol::SEQ_REVERSE:
	  {
	    return termManager.mkTerm(kind::SEQ_REV, exprs);
	  }
	case SMT_Symbol::SEQ_PREFIX:
	  {
	    return termManager.mkTerm(kind::SEQ_PREFIX, exprs);
	  }
	case SMT_Symbol::SEQ_SUFFIX:
	  {
	    return termManager.mkTerm(kind::SEQ_SUFFIX, exprs);
	  }
	case SMT_Symbol::DATATYPE_CONSTRUCTOR:
          {
            if (getSmtSort(s->getRangeSort()).isNull()) goto fail;
            auto constructor = datatypeConstructorTerms.find(s);
            if (constructor == datatypeConstructorTerms.end()) goto fail;
            exprs.insert(exprs.begin(), constructor->second);
            return termManager.mkTerm(kind::APPLY_CONSTRUCTOR, exprs);
          }
        case SMT_Symbol::DATATYPE_SELECTOR:
          {
            if (getSmtSort(s->getOpDeclarations()[0].getDomainAndRange()[0]).isNull()) goto fail;
            auto selector = datatypeSelectorTerms.find(s);
            if (selector == datatypeSelectorTerms.end()) goto fail;
            return termManager.mkTerm(kind::APPLY_SELECTOR, {selector->second, exprs[0]});
          }
        case SMT_Symbol::DATATYPE_TESTER:
          {
            if (s->getOpDeclarations().length() != 1 ||
                smtInfo.getType(s->getRangeSort()) != SMT_Info::BOOLEAN)
              {
                IssueWarning("SMT datatype testers must have an unambiguous Boolean result signature.");
                goto fail;
              }
            const Sort* domain = s->getOpDeclarations()[0].getDomainAndRange()[0];
            if (getSmtSort(domain).isNull()) goto fail;
            Symbol* target = s->getDatatypeConstructorTarget();
            auto tester = datatypeTesterTerms.find(target);
            if (target == 0 || target->getRangeSort() != domain || tester == datatypeTesterTerms.end())
              {
                IssueWarning("SMT datatype tester requires a datatypeConstructor op-hook for its input sort.");
                goto fail;
              }
            return termManager.mkTerm(kind::APPLY_TESTER, {tester->second, exprs[0]});
          }
        case SMT_Symbol::DATATYPE_UPDATER:
          {
            if (s->getOpDeclarations().length() != 1)
              goto fail;
            const Sort* domain = s->getOpDeclarations()[0].getDomainAndRange()[0];
            if (getSmtSort(domain).isNull()) goto fail;
            Symbol* target = s->getDatatypeSelectorTarget();
            if (target == 0)
              {
                // Compatibility for the original single-record hook interface.
                std::string name(Token::name(s->id()));
                if (name.rfind("update-", 0) != 0) goto fail;
                name.replace(0, 7, "sel-");
                for (Symbol* selector : smtInfo.getDatatypeSelectors(domain))
                  if (name == Token::name(selector->id()))
                    {
                      if (target != 0)
                        {
                          IssueWarning("Ambiguous SMT updater selector; use a datatypeSelector op-hook.");
                          goto fail;
                        }
                      target = selector;
                    }
              }
            auto updater = datatypeUpdaterTerms.find(target);
            if (target == 0 || target->getOpDeclarations()[0].getDomainAndRange()[0] != domain ||
                updater == datatypeUpdaterTerms.end() || s->getRangeSort() != domain ||
                s->getOpDeclarations()[0].getDomainAndRange()[1] != target->getRangeSort())
              {
                IssueWarning("SMT datatype updater requires a datatypeSelector op-hook for its input sort.");
                goto fail;
              }
            return termManager.mkTerm(kind::APPLY_UPDATER, {updater->second, exprs[0], exprs[1]});
          }

	}
    }
  IssueWarning("term " << QUOTE(dag) << " is not a valid SMT term.");
 fail:
  return cvc5::Term();
}
