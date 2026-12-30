/*

    This file is part of the Maude 3 interpreter.

    Copyright 1997-2026 SRI International, Menlo Park, CA 94025, USA.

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
//      Class to hold interpreter state.
//
#ifndef _interpreter_hh_
#define _interpreter_hh_
#include <set>
#include "environment.hh"
#include "moduleDatabase.hh"
#include "moduleCache.hh"
#include "compiler.hh"
#include "viewDatabase.hh"
#include "viewCache.hh"
#include "parameterDatabase.hh"
#include "printSettings.hh"
#include "SMT.hh"

class Interpreter
  : public Environment,
    public ModuleDatabase,
    public ModuleCache,
#ifdef COMPILER
    public Compiler,
#endif
    public ViewDatabase,
    public ViewCache,
    public ParameterDatabase,
    public PrintSettings
{
  NO_COPYING(Interpreter);

public:
  enum SearchKind
    {
      SEARCH,
      NARROW,
      XG_NARROW,
      SMT_SEARCH,
      VU_NARROW,
      FVU_NARROW
    };

  enum Flags
  {
    //
    //	Show (information) flags.
    //
    SHOW_COMMAND = 0x1,
    SHOW_STATS = 0x2,
    SHOW_TIMING = 0x4,
    SHOW_BREAKDOWN = 0x8,
    //
    //	Loop mode flags.
    //
    SHOW_LOOP_STATS = 0x10,
    SHOW_LOOP_TIMING = 0x20,
    EREWRITE_LOOP_MODE = 0x40,
    //
    //	Memoization flags.
    //
    AUTO_CLEAR_MEMO = 0x100,
    //
    //	Profiler flags.
    //
    PROFILE = 0x200,
    AUTO_CLEAR_PROFILE = 0x400,
    //
    //	Debugger flags.
    //
    BREAK = 0x800,
    //
    //	Tracer flags.
    //
    TRACE = 0x1000,
    TRACE_CONDITION = 0x2000,
    TRACE_WHOLE = 0x4000,
    TRACE_SUBSTITUTION = 0x8000,
    TRACE_SELECT = 0x10000,
    TRACE_MB = 0x20000,
    TRACE_EQ = 0x40000,
    TRACE_RL = 0x80000,
    TRACE_SD = 0x100000,
    TRACE_REWRITE = 0x200000,
    TRACE_BODY = 0x400000,
    TRACE_BUILTIN = 0x800000,
    //
    //	Print attribute flags
    //
    PRINT_ATTRIBUTE = 0x1000000,
    PRINT_ATTRIBUTE_NEWLINE = 0x2000000,
    PRINT_ATTRIBUTE_SELECT = 0x4000000,
    //
    //	Cache flags.
    //
    AUTO_CLEAR_CACHES = 0x10000000,
    //
    //	Counter flags.
    //
    AUTO_CLEAR_RULES = 0x40000000,
    //
    //	Compiler flags.
    //
    COMPILE_COUNT = 0x80000000,
    //
    //	Flag groups.
    //
    EXCEPTION_FLAGS = TRACE | BREAK | PROFILE | PRINT_ATTRIBUTE,

    DEFAULT_FLAGS = SHOW_COMMAND | SHOW_STATS | SHOW_TIMING | SHOW_LOOP_TIMING |
    COMPILE_COUNT |
    TRACE_CONDITION | TRACE_SUBSTITUTION | TRACE_MB | TRACE_EQ | TRACE_RL | TRACE_SD |
    TRACE_REWRITE | TRACE_BODY | TRACE_BUILTIN |
    AUTO_CLEAR_PROFILE | AUTO_CLEAR_CACHES | AUTO_CLEAR_RULES | PRINT_ATTRIBUTE_NEWLINE
  };

  Interpreter();
  ~Interpreter();

  void outputBanner(const char* date, const char* time, time_t seconds);
  void quit();

  void beginXmlLog(const char* fileName);
  void endXmlLog();
  void beginLatexLog(const char* fileName);
  void endLatexLog();
  MaudemlBuffer* getXmlBuffer() const;

  void protectCaches();
  void unprotectCaches();
  void tryToCleanCaches();
  bool databasesLocked() const;

  void setFlag(Flags flag, bool polarity);
  bool getFlag(Flags flag) const;

  SyntacticPreModule* getCurrentModule() const;
  bool setCurrentModule(const Vector<Token>& moduleExpr, int start = 0);
  void setCurrentModule(SyntacticPreModule* module);
  void makeClean(int lineNumber);

  SyntacticView* getCurrentView() const;
  bool setCurrentView(const Vector<Token>& viewExpr);
  void setCurrentView(SyntacticView* view);

  void parse(const Vector<Token>& subject);
  void reduce(const Vector<Token>& subject, bool debug);
  void creduce(const Vector<Token>& subject);
  void sreduce(const Vector<Token>& subject);
  void rewrite(const Vector<Token>& subject, Int64 limit, bool debug);
  void fRewrite(const Vector<Token>& subject, Int64 limit, Int64 gas, bool debug);
  void eRewrite(const Vector<Token>& subject, Int64 limit, Int64 gas, bool debug);
  void sRewrite(const Vector<Token>& subjectAndStrategy, Int64 limit, bool debug,
		bool depthSearch = false);
  void cont(Int64 limit, bool debug);
  void check(const Vector<Token>& subject);
  //
  //	This is just a utility command for development.
  //
  void test(const Vector<Token>& subject);

  void match(const Vector<Token>& bubble, bool withExtension, Int64 limit);
  void unify(const Vector<Token>& bubble, Int64 limit, bool irredundant);
  void search(const Vector<Token>& bubble,
	      Int64 limit,
	      Int64 depth,
	      SearchKind searchKind,
	      bool debug,
	      int variantFlags = 0);
  void getVariants(const Vector<Token>& bubble, Int64 limit, bool irredundant, bool debug);
  void variantUnify(const Vector<Token>& bubble, Int64 limit, bool filtered, bool debug);
  void variantMatch(const Vector<Token>& bubble, Int64 limit, bool debug);
  void smtSearch(const Vector<Token>& subject, int limit, int depth);

  void showSearchPath(int stateNr, bool showRule);
  void showSearchPathLabels(int stateNr);
  void showSearchGraph();
  void showFrontierStates();
  void showMostGeneralStates();

  void showStrategySearchPath(StrategySequenceSearch* state, int stateNr, bool showRule);
  void showStrategySearchPathLabels(StrategySequenceSearch* state, int stateNr);
  void showStrategySearchGraph(StrategySequenceSearch* state);

  void loop(const Vector<Token>& subject);
  void contLoop(const Vector<Token>& input);

  void addSelected(const Vector<Token>& opName);
  void traceSelect(bool add);
  void breakSelect(bool add);
  void printAttributeSelect(bool add);
  void traceExclude(bool add);
  void printConceal(bool add);

  bool traceId(int id);
  bool breakId(int id);
  bool printAttributeId(int id);
  bool excludedModule(int id);

  void showProfile() const;
  void showKinds() const;
  void showSummary() const;
  void showSortsAndSubsorts() const;
  void showModule(bool all = true) const;
  void showPreModule() const;
  void showModules(bool all) const;
  void showView() const;
  void showProcessedView() const;
  void showViews(bool all) const;
  void showVars() const;
  void showOps(bool all = true) const;
  void showMbs(bool all = true) const;
  void showEqs(bool all = true) const;
  void showRls(bool all = true) const;
  void showStrats(bool all = true) const;
  void showSds(bool all = true) const;

  ImportModule* getModuleOrIssueWarning(int name, LineNumber lineNumber);
  ImportModule* makeModule(const ModuleExpression* expr, EnclosingObject* enclosingObject = nullptr);

private:
  typedef void (Interpreter::*ContinueFuncPtr)(Int64 limit, bool debug);
  typedef set<int> IdSet;

  static DagNode* makeDag(Term* subjectTerm);
  static void printTiming(Int64 nrRewrites, Int64 cpu, Int64 real);
  static void printBubble(ostream& s, const Vector<int>& bubble);

  Argument* handleArgument(const ViewExpression* expr,
		      EnclosingObject* enclosingObject,
		      ImportModule* requiredParameterTheory,
		      int argNr);
  bool makeInputViews(const Vector<ViewExpression*>& arguments,
		      EnclosingObject* enclosingObject,
		      LineNumber lineNumber,
		      Vector<View*>& inputViews);

  void clearContinueInfo();
  DagNode* makeDag(const Vector<Token>& subject);
  void startUsingModule(VisibleModule* module);
  void printModifiers(Int64 number, Int64 number2);
  void printStats(const Timer& timer, RewritingContext& context, bool showTiming);
  void printStats(RewritingContext& context,
		  int64_t cpuTime,
		  int64_t realTime,
		  bool timingFlag,
		  int64_t nrStates = NONE);
  void beginRewriting(bool debug);
  void endRewriting(Timer& timer,
		    CacheableRewritingContext* context,
		    VisibleModule* module,
		    ContinueFuncPtr cf = nullptr);
  void rewriteCont(Int64 limit, bool debug);
  void fRewriteCont(Int64 limit, bool debug);
  void eRewriteCont(Int64 limit, bool debug);
  bool contLoop2(const Vector<Token>& input);
  void doLoop(CacheableRewritingContext* context, VisibleModule* module);
  void searchCont(Int64 limit, bool debug);
  void strategySearchCont(Int64 limit, bool debug);
  void sRewriteCont(Int64 limit, bool debug);
  void dsRewriteCont(Int64 limit, bool debug);
  void doSearching(Timer& timer,
		   VisibleModule* module,
		   RewriteSequenceSearch* state,
		   Int64 solutionCount,
		   Int64 limit);
  void doStrategySearching(Timer& timer,
		   VisibleModule* module,
		   StrategySequenceSearch* state,
		   Int64 solutionCount,
		   Int64 limit);
  void doNarrowing(Timer& timer,
		   VisibleModule* module,
		   NarrowingSequenceSearch* state,
		   Int64 solutionCount,
		   Int64 limit);
  void narrowingCont(Int64 limit, bool debug);
  void doVuNarrowing(Timer& timer,
		     VisibleModule* module,
		     NarrowingSequenceSearch3* state,
		     Int64 solutionCount,
		     Int64 limit);
  void vuNarrowingCont(Int64 limit, bool debug);
  void doGetVariants(Timer& timer,
		     VisibleModule* module,
		     VariantSearch* state,
		     Int64 solutionCount,
		     Int64 limit);
  void getVariantsCont(Int64 limit, bool debug);
  void doVariantUnification(Timer& timer,
			    VisibleModule* module,
			    VariantSearch* state,
			    Int64 solutionCount,
			    Int64 limit);
  void variantUnifyCont(Int64 limit, bool debug);
  void doVariantMatching(VisibleModule* module,
			 VariantSearch* state,
			 Int64 solutionCount,
			 Int64 limit);
  void variantMatchCont(Int64 limit, bool debug);
  void doSmtSearch(Timer& timer,
		   VisibleModule* module,
		   SMT_RewriteSequenceSearch* state,
		   Int64 solutionCount,
		   Int64 limit);
  void smtSearchCont(Int64 limit, bool debug);

  void doStrategicSearch(Timer& timer,
			 VisibleModule* module,
			 StrategicSearch* state,
			 Int64 solutionCount,
			 Int64 limit,
			 bool depthSearch);
  void printDecisionTime(const Timer& timer);
  void doMatching(Timer& timer,
		  VisibleModule* module,
		  MatchSearchState* state,
		  int solutionCount,
		  int limit);

  void matchCont(Int64 limit, bool debug);
  void doUnification(Timer& timer,
		     VisibleModule* module,
		     UnificationProblem* problem,
		     int solutionCount,
		     int limit);
  void unifyCont(Int64 limit, bool debug);
  void updateSet(IdSet& target, bool add);
  bool checkSearchRestrictions(SearchKind searchKind,
			       const Vector<Term*>& initialTerms,
			       int searchType,
			       Term* target,				     
			       const Vector<ConditionFragment*>& condition,
			       StrategyExpression* strategy,
			       MixfixModule* module);
  void showNarrowingSearchPath(int stateNr, bool showRule, NarrowingSequenceSearch3* savedNarrowingSequence) const;
  static void findLargestVariableNumber(Term* term, mpz_class& largest);

  ofstream* xmlLog = nullptr;
  MaudemlBuffer* xmlBuffer = nullptr;
  MaudeLatexBuffer* latexBuffer = nullptr;

  int flags = DEFAULT_FLAGS;
  //
  //	Now that module expression evaluation can involve calls to the metalevel which
  //	also does module evaluation for metamodule expressions, we need to keep a count
  //	of how many levels are currently using the module and view caches so they are not
  //	inadvertently cleared while there are modules and views in the caches that are
  //	going to be used during module expression evaluation, but whose user has yet to be
  //	constructed.
  //
  int cacheUserCount = 0;
  SyntacticPreModule* currentModule = nullptr;
  SyntacticView* currentView = nullptr;
  //
  //	Continuation information.
  //
  CacheableState* savedState = nullptr;
  Int64 savedSolutionCount = 0;
  VisibleModule* savedModule = nullptr;
  ContinueFuncPtr continueFunc = nullptr;
  Vector<Token> savedLoopSubject;

  IdSet selected;		// temporary for building set of identifiers
  IdSet traceIds;		// names of symbols/labels selected for tracing
  IdSet breakIds;		// names of symbols/labels selected as break points
  IdSet printAttributeIds;	// names of labels selected to execute print attribute
  IdSet excludedModules;	// names of modules to be excluded from tracing
};

inline void
Interpreter::protectCaches()
{
  ++cacheUserCount;
}

inline void
Interpreter::unprotectCaches()
{
  --cacheUserCount;
  //
  //	Any code that was constructing modules and views may have resulted
  //	modules and views without any users.
  //	This can happen at any level if module expression evaluation fails
  //	but at the metalevel it can also arise from modules being displaced
  //	from a metamodule cache.
  //	We check if the cache user count is 0, in which case nothing is in the 
  //	process of evaluating a module expression, and all users of modules and
  //	views will have be recorded and we can do a garbage collection.
  //
  tryToCleanCaches();
}

inline bool
Interpreter::databasesLocked() const
{
  //
  //	If code is using the module and view caches, we don't want to allow
  //	the module and view databases to change underneath it or memory
  //	corruption make occur.
  //
  return cacheUserCount > 0;
}

inline void
Interpreter::traceSelect(bool add)
{
  updateSet(traceIds, add);
}

inline void
Interpreter::breakSelect(bool add)
{
  updateSet(breakIds, add);
}

inline void
Interpreter::printAttributeSelect(bool add)
{
  updateSet(printAttributeIds, add);
}

inline void
Interpreter::traceExclude(bool add)
{
  updateSet(excludedModules, add);
}

inline bool
Interpreter::traceId(int id)
{
  return traceIds.find(id) != traceIds.end();
}

inline bool
Interpreter::breakId(int id)
{
  return breakIds.find(id) != breakIds.end();
}

inline bool
Interpreter::printAttributeId(int id)
{
  return printAttributeIds.find(id) != printAttributeIds.end();
}

inline bool
Interpreter::excludedModule(int id)
{
  return excludedModules.find(id) != excludedModules.end();
}

inline MaudemlBuffer*
Interpreter::getXmlBuffer() const
{
  return xmlBuffer;
}

inline bool
Interpreter::getFlag(Flags flag) const
{
  return flags & flag;
}

inline SyntacticPreModule*
Interpreter::getCurrentModule() const
{
  return currentModule;
}

inline SyntacticView*
Interpreter::getCurrentView() const
{
  return currentView;
}

inline void
Interpreter::setCurrentView(SyntacticView* view)
{
  currentView = view;
}

#endif
