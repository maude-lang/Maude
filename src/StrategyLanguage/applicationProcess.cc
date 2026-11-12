/*

    This file is part of the Maude 3 interpreter.

    Copyright 1997-2024 SRI International, Menlo Park, CA 94025, USA.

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
//      Implementation for abstract class Strategy.
//

//	utility stuff
#include "macros.hh"
#include "vector.hh"

//      forward declarations
#include "interface.hh"
#include "core.hh"
#include "higher.hh"
#include "strategyLanguage.hh"

//	interface class definitions
#include "term.hh"
#include "subproblem.hh"

//	core class definitions
#include "cachedDag.hh"
#include "rule.hh"
#include "rewritingContext.hh"

//	higher class definitions
#include "assignmentConditionFragment.hh"
#include "rewriteConditionFragment.hh"
#include "strategyTransitionGraph.hh"

//	strategy language class definitions
#include "strategicSearch.hh"
#include "strategyExpression.hh"
#include "applicationStrategy.hh"
#include "decompositionProcess.hh"
#include "matchProcess.hh"
#include "rewriteTask.hh"
#include "applicationProcess.hh"

ApplicationProcess::ApplicationProcess(StrategicSearch& searchObject,
				       int startIndex,
				       ApplicationStrategy* strategy,
				       StrategyStackManager::StackId pending,
				       StrategicExecution* taskSibling,
				       StrategicProcess* insertionPoint)


  : StrategicProcess(taskSibling, insertionPoint),
    //
    //	If we have no label, we use all executable rules and set and respect unrewritable and unstackable flags.
    //	If we have a label, we use rules with that label without worrying about the condition or whether they
    //	are nonexec and we neither set nor respect unrewritable or unstackable flags.
    //	In both cases we respect frozen arguments.
    //
    rewriteState(new RewriteSearchState(searchObject.getContext()->makeSubcontext(searchObject.getCanonical(startIndex)),
					strategy->getLabel(),
					SearchState::GC_CONTEXT
					| (strategy->getLabel() == UNDEFINED ?
					   RewriteSearchState::SET_UNREWRITABLE | RewriteSearchState::RESPECT_UNREWRITABLE |
					   PositionState::SET_UNSTACKABLE | PositionState::RESPECT_UNSTACKABLE | PositionState::RESPECT_FROZEN :
					   RewriteSearchState::ALLOW_NONEXEC | SearchState::IGNORE_CONDITION | PositionState::RESPECT_FROZEN),
					0,
					strategy->getTop() ? NONE : UNBOUNDED)),
    pending(pending),
    strategy(strategy)
{
  Vector<CachedDag>& values = strategy->getValues();
  int nrValues = values.size();
  if (nrValues > 0)
    {
      VariableBindingsManager::ContextId ctx = getOwner()->getVarsContext();
      instedSubstitution.resize(nrValues);

      RewritingContext* context = searchObject.getContext();

      for (int i = 0; i < nrValues; ++i)
	{
	  DagNode* value = values[i].getDag();

	  // We reduce the substitution value
	  RewritingContext* instanceContext = context->makeSubcontext(
	    values[i].getTerm()->ground() ? value : searchObject.instantiate(ctx, value)
	  );
	  instanceContext->reduce();
	  context->transferCountFrom(*instanceContext);
	  instedSubstitution[i] = new DagRoot(instanceContext->root());
	  delete instanceContext;
	}

      //
      // Due to sharing, the reduction of the instantiated substitution values
      // may have reduced some ground subdags of the original values, which
      // would have lost their ground flags. Hence, we have to recalculate
      // these flags again, but only once, because the second time they are
      // already reduced.
      //
      if (strategy->areSubsDagsReduced())
	{
	  for (CachedDag& cdag : values)
	    cdag.getDag()->computeBaseSortForGroundSubterms(false);
	  strategy->setSubsDagsReduced();
	}

      Vector<Term*> tmpVariables(strategy->getVariables());
      Vector<DagRoot*> tmpValues(instedSubstitution);
      rewriteState->setInitialSubstitution(tmpVariables, tmpValues);
    }
}

ApplicationProcess::~ApplicationProcess()
{
  for (DagRoot* dagRoot : instedSubstitution)
    delete dagRoot;
}

StrategicExecution::Survival
ApplicationProcess::run(StrategicSearch& searchObject)
{
  bool found = rewriteState->findNextRewrite();
  searchObject.getContext()->transferCountFrom(*rewriteState->getContext());
  if (found)
    {
      Rule* rule = rewriteState->getRule();
      if (strategy->getLabel() != UNDEFINED && rule->hasCondition())
	{
	  //
	  //	Need to check that we have the correct number of substrategies for our rule.
	  //
	  int nrStrategies = strategy->getStrategies().size();
	  int nrRewriteFragments = 0;
	  for (ConditionFragment* cf : rule->getCondition())
	    {
	      if (dynamic_cast<RewriteConditionFragment*>(cf))
		++nrRewriteFragments;
	    }
	  if (nrStrategies != nrRewriteFragments)
	    return SURVIVE;  // might match a different rule on later runs
	  //
	  //	We need to check the condition in a fair way, given
	  //	that rewrite conditions may have to follow a given strategy
	  //	may not terminate. Also processing the condition may
	  //	bind substitution entries needed to build an instance of
	  //	the rhs of the rule.
	  //
	  if (resolveRemainingConditionFragments(searchObject,
						 rewriteState,
						 rewriteState->getPositionIndex(),
						 rewriteState->getExtensionInfo(),
						 rewriteState->getContext(),
						 rule,
						 0,
						 strategy->getStrategies(),
						 0,
						 pending,
						 this,
						 this) == SURVIVE)
	    return SURVIVE;
	}
      else
	{
	  if (strategy->getStrategies().size() > 0)
	    return SURVIVE;  // might match a different rule on later runs
	  int resultIndex = doRewrite(searchObject,
				      rewriteState,
				      rewriteState->getPositionIndex(),
				      rewriteState->getExtensionInfo(),
				      rewriteState->getContext(),
				      rule);
	  if (resultIndex != NONE)
	    {
	      StrategyTransitionGraph* graph = getOwner()->getTransitionGraph();

	      if (graph == nullptr)
	        (void) new DecompositionProcess(resultIndex, pending, this, this);

	      else
		// Announces to the model checker that a new state has been reached
		graph->commitState(resultIndex, pending, this, rule);

	      return SURVIVE;  // stick around to look for another rewrite
	    }
	}
    }
  finished(this);  // need to unlink ourself from slave list before we request deletion
  return DIE;  // request deletion
}

int
ApplicationProcess::doRewrite(StrategicSearch& searchObject,
			      shared_ptr<RewriteSearchState> rewriteState,
			      PositionState::PositionIndex redexIndex,
			      ExtensionInfo* extensionInfo,
			      Substitution* substitution,
			      Rule* rule)
{
  //
  //	The rule for using substitution is tricky:
  //	It does not belong to us and we should never bind variables that
  //	occur in the rule pattern or any fragment pattern in case we
  //	disrupt matching in other branches of the search. But it is fine
  //	to bind constructed entries, protected or not, since they will
  //	simply be overwritten in other branches.
  //
  RewritingContext* baseContext = rewriteState->getContext();
  bool trace = RewritingContext::getTraceStatus();
  if (trace)
    {
      //
      //	We have a problem: the whole term that is being rewritten is in the
      //	rewriting context rewriteState->getContext() while the substitution we
      //	will use is in context which may be a different rewriting context with
      //	a different whole term.
      //
      //	We resolve the issue by creating a special context containing the correct
      //	whole term and substitution just for tracing.
      //
      RewritingContext* tracingContext = baseContext->makeSubcontext(baseContext->root());
      //
      //	We use clone() rather than copy() because tracingContext will have copy size of 0.
      //
      tracingContext->clone(*substitution);
      tracingContext->tracePreRuleRewrite(rewriteState->getDagNode(redexIndex), rule);
      delete tracingContext;
      if (baseContext->traceAbort())
	return NONE;
    }
  //
  //	Instantiate the rhs of the rule with the substitution.
  //
  //cout << "ApplicationProcess::doRewrite() nrFragileBindings = " << substitution->nrFragileBindings() << endl;
  DagNode* replacement = rule->getRhsBuilder().construct(*substitution);
  //
  //	Rebuild the original term, using the replacement in place of the redex,
  //	also accounting for any extension info; count this a rule rewrite
  //
  RewriteSearchState::DagPair r = rewriteState->rebuildDag(replacement, extensionInfo, redexIndex);
  searchObject.getContext()->incrementRlCount();
  //
  //	Make a new subcontext to equationally reduce the new term.
  //
  RewritingContext* c = baseContext->makeSubcontext(r.first);
  if (trace)
    {
      c->tracePostRuleRewrite(r.second);
      if (c->traceAbort())
	{
	  delete c;
	  return NONE;
	}
    }
  c->reduce();
  if (c->traceAbort())
    {
      delete c;
      return NONE;
    }
  searchObject.getContext()->addInCount(*c);
  int dagIndex = searchObject.insert(c->root());
  delete c;
  return dagIndex;
}

StrategicExecution::Survival
ApplicationProcess::resolveRemainingConditionFragments(StrategicSearch& searchObject,
						       shared_ptr<RewriteSearchState> rewriteState,
						       PositionState::PositionIndex redexIndex,
						       ExtensionInfo* extensionInfo,
						       Substitution* substitutionSoFar,
						       Rule* rule,
						       int fragmentNr,
						       const Vector<StrategyExpression*>& strategies,
						       int strategyNr,
						       StrategyStackManager::StackId pending,
						       StrategicExecution* taskSibling,
						       StrategicProcess* other)
{
  const Vector<ConditionFragment*>& fragments = rule->getCondition();
  int nrFragments = fragments.size();
  for (; fragmentNr < nrFragments; ++fragmentNr)
    {
      ConditionFragment* fragment = fragments[fragmentNr];
      if (dynamic_cast<RewriteConditionFragment*>(fragment) != nullptr)
	{
	  (void) new RewriteTask(searchObject,
				 rewriteState,
				 redexIndex,
				 extensionInfo,
				 substitutionSoFar,
				 rule,
				 fragmentNr,
				 strategies,
				 strategyNr,
				 pending,
				 taskSibling,
				 other);
	  return SURVIVE;
	}
      else if (AssignmentConditionFragment* acf = dynamic_cast<AssignmentConditionFragment*>(fragment))
	{
	  //
	  //	Make a subcontext, construct and evalutate the instance of R.
	  //
	  RewritingContext* newContext = rewriteState->getContext()->
	    makeSubcontext(acf->makeRhsInstance(*substitutionSoFar), RewritingContext::CONDITION_EVAL);
	  newContext->reduce();
	  //
	  //	We transfer, rather than simply add in the rewrite count because MatchProcess may do
	  //	some more rewriting with newContext.
	  //
	  searchObject.getContext()->transferCountFrom(*newContext);
	  //
	  //	We use clone() rather than copy() because newContext will have the wrong copy size.
	  //
	  newContext->clone(*substitutionSoFar);  // BUG: this seems to be reducing substitution size!
	  Subproblem* subproblem;
	  if (acf->matchRoot(*newContext, subproblem))
	    {
	      (void) new MatchProcess(rewriteState,
				      redexIndex,
				      extensionInfo,
				      newContext,  // MatchProcess takes over ownership of newContext
				      subproblem,  // MatchProcess takes over ownership of subproblem
				      rule,
				      fragmentNr,
				      strategies,
				      strategyNr,
				      pending,
				      taskSibling,
				      other);
	    }
	  else
	    {
	      delete subproblem;
	      delete newContext;
	    }
	  return SURVIVE;
	}
      //
      //	Since we don't recognize the fragment as needing special treatment, assume it
      //	is branch free and solve it with a specially created context (to have the correct
      //	root and substitution) and dummy state stack.
      //
      RewritingContext* baseContext = rewriteState->getContext();
      RewritingContext* solveContext = baseContext->makeSubcontext(baseContext->root());
      //
      //	We use clone() rather than copy() because newContext will have copy size 0.
      //
      solveContext->clone(*substitutionSoFar);
      Stack<ConditionState*> dummy;
      bool success = fragment->solve(true, *solveContext, dummy);
      searchObject.getContext()->addInCount(*solveContext);
      if (!success)
	{
	  //
	  //	A fragment failed so this branch of the search is pruned. But the process
	  //	or task that called us should survive to generate other possibilities.
	  //
	  delete solveContext;
	  return SURVIVE;
	}
      //
      //	solve() may have bound some protected slots in solveContext as part of
      //	making instantiations; for example eager copies of variables. These
      //	must be copied back into substitutionSoFar.
      //
      substitutionSoFar->copy(*solveContext);
      delete solveContext;
    }
  //
  //	The condition succeeded so now we need to do the rewrite and resume the strategy.
  //
  int resultIndex = doRewrite(searchObject, rewriteState, redexIndex, extensionInfo, substitutionSoFar, rule);
  if (resultIndex != NONE)
    {
      StrategyTransitionGraph* graph = taskSibling->getOwner()->getTransitionGraph();

      if (graph == nullptr)
	(void) new DecompositionProcess(resultIndex, pending, taskSibling, other);

      else
	// Announces to the model checker that a new state has been reached
	graph->commitState(resultIndex, pending, taskSibling, rule);

      return SURVIVE;  // stick around to look for another rewrite
    }
  return DIE;  // only happens when we are aborting
}
