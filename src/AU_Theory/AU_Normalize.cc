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
//	Normalization for AU_DagNodes.
//

bool
AU_DagNode::disappear(AU_Symbol* s, ArgVec<DagNode*>::const_iterator i)
{
  return (s->rightId() && i != argArray.begin()) ||
    (s->leftId() && i + 1 != argArray.end());
}

AU_DagNode::NormalizationResult
AU_DagNode::normalizeAtTop(bool dumb)
{
  AU_Symbol* s = symbol();
  Term* identity = s->getIdentity();
  int expansion = 0;
  int nrIdentities = 0;
  int maxDeque = 0;
  ArgVec<DagNode*>::const_iterator maxDequeIter;  // gcc gives uninitialized warning
  //
  //	First examine the argument list looking for either our top symbol
  //	or our identity.
  //
  for (ArgVec<DagNode*>::const_iterator i = argArray.begin(), e = argArray.end(); i != e; ++i)
    {
      DagNode* d = *i;
      if (d->symbol() == s)
	{
	  //
	  //	Argument is in our theory - we will need to flatten.
	  //
	  if (safeCastNonNull<AU_BaseDagNode*>(d)->isDeque())
	    {
	      //
	      //	Since we have at least one deque we won't use
	      //	expansion and therefore don't waste time
	      //	updating it. We never use deques if s has a
	      //	one-sided identity
	      //
	      int nrArgs = safeCastNonNull<AU_DequeDagNode*>(d)->nrArgs();
	      if (nrArgs > maxDeque)
		{
		  maxDeque = nrArgs;
		  maxDequeIter = i;
		}
	    }
	  else if (maxDeque == 0)
	    {
	      ArgVec<DagNode*>& argArray2 = safeCastNonNull<AU_DagNode*>(d)->argArray;
	      expansion += argArray2.length() - 1;
	      if (s->oneSidedId())
		{
		  //
		  //	We could have a one-sided identity remaining in the arugment,
		  //	that could disappear.
		  //
		  if (s->leftId())
		    {
		      //
		      //	We have a left identity. If we're not at the rightmost
		      //	end of our argument list, our argument could have an
		      //	identity remaining at its rightmost end that will disappear
		      //	after flatttening.
		      //
		      if (i != e - 1 && identity->equal(*(argArray2.end() - 1)))
			++nrIdentities;
		    }
		  else
		    {
		      //
		      //	We have a right identity. If we're not at the leftmost
		      //	end of our argument list, our argument could have an
		      //	identity remaining at its leftmost end that will disappear
		      //	after flatttening.
		      //
		      if (i != argArray.begin() && identity->equal(*(argArray2.begin())))
			++nrIdentities;
		    }
		}
	    }
	}
      else if (identity != nullptr && identity->equal(d) && disappear(s, i))
	++nrIdentities;
  }
  //
  //	Now deal efficiently with all the special cases.
  //
  if (maxDeque > 0)
    {
      //
      //	We had at least 1 deque in argument list. We push
      //	all the remaining arguments onto the largest such
      //	deque. We never deal with one sided identities in this
      //	case.
      //
      AU_Deque flat(safeCastNonNull<AU_DequeDagNode*>(*maxDequeIter)->getDeque());
      {
	//
	//	Push stuff on the left of the largest deque.
	//
	const ArgVec<DagNode*>::const_iterator b = argArray.begin();
	for (ArgVec<DagNode*>::const_iterator i = maxDequeIter; i != b;)
	  {
	    --i;
	    DagNode* d = *i;
	    if (d->symbol() == s)
	      {
		if (safeCastNonNull<AU_BaseDagNode*>(d)->isDeque())
		  flat.pushLeft(safeCastNonNull<AU_DequeDagNode*>(d)->getDeque());
		else
		  flat.pushLeft(safeCastNonNull<AU_DagNode*>(d)->argArray);
	      }
	    else if (!(nrIdentities > 0 && identity->equal(d)))
	      flat.pushLeft(d);
	  }
      }
      {
	//
	//	Push stuff on the right of the largest deque.
	//
	const ArgVec<DagNode*>::const_iterator e = argArray.end();
	for (ArgVec<DagNode*>::const_iterator i = maxDequeIter + 1; i != e; ++i)
	  {
	    DagNode* d = *i;
	    if (d->symbol() == s)
	      {
		if (safeCastNonNull<AU_BaseDagNode*>(d)->isDeque())
		  flat.pushRight(safeCastNonNull<AU_DequeDagNode*>(d)->getDeque());
		else
		  flat.pushRight(safeCastNonNull<AU_DagNode*>(d)->argArray);
	      }
	    else if (!(nrIdentities > 0 && identity->equal(d)))
	      flat.pushRight(d);
	  }
      }
      (void) new (this) AU_DequeDagNode(symbol(), flat);
      Assert(!dumb, "shouldn't be here if we're in dumb mode");
      MemoryCell::okToCollectGarbage();  // needed because of pathological nesting
      return DEQUED;
    }
  if (expansion == 0)
    {
      //
      //	No flattening.
      //
      if (nrIdentities != 0)
	{
	  //
	  //	But have to remove identities.
	  //
	  int p = 0;
	  for (ArgVec<DagNode*>::const_iterator i = argArray.begin(), e = argArray.end(); i != e; ++i)
	    {
	      DagNode* d = *i;
	      if (!(identity->equal(d) && disappear(s, i)))
		argArray[p++] = d;
	    }
	  if (p < 2)
	    {
	      //
	      //	Eliminating identity causes AU dag node to collapse to its
	      //	remaining argument or 1st argument of all arguments were
	      //	identity.
	      //
	      DagNode* remaining = (s->getPermuteStrategy() == BinarySymbol::EAGER) ?
		argArray[0] : argArray[0]->copyReducible();
	      remaining->overwriteWithClone(this);
	      return COLLAPSED;
	    }
	  argArray.contractTo(p);
	}
      return NORMAL;
    }
  //
  //	We need to flatten.
  //
  int nrArgs = argArray.length();
  if (nrIdentities == 0)
    {
      //
      //	No identities: in-place flattening.
      //
      argArray.expandBy(expansion);
      int p = nrArgs + expansion - 1;
      for (int i = nrArgs - 1; i >= 0; i--)
	{
	  Assert(p >= i, "loop invarient failed");
	  DagNode* d = argArray[i];
	  if (d->symbol() == s)
	    {
	      ArgVec<DagNode*>& argArray2 = safeCastNonNull<AU_DagNode*>(d)->argArray;
	      for (int j = argArray2.length() - 1; j >= 0; j--)
		argArray[p--] = argArray2[j];
	    }
	  else
	    argArray[p--] = argArray[i];
	}
      Assert(p == -1, "bad argArray length");
    }
  else
    {
      //
      //	We have to deal with both flattening and identities.
      //
      //	We can't do this in-place because of examples like:
      //	  f(id, d, f(b, c))
      //	Here if we worked from the right end in-place, b would overwrite
      //	d before it was read. We have to do the flattening by copying
      //	into a fresh array and then swapping with the original array.
      //
      ArgVec<DagNode*> buffer(nrArgs + expansion - nrIdentities);
      int p = 0;
      for (ArgVec<DagNode*>::const_iterator i = argArray.begin(), e = argArray.end(); i != e; ++i)
	{
	  DagNode* d = *i;
	  if (d->symbol() == s)
	    {
	      //
	      //	Span to be copied.
	      //
	      ArgVec<DagNode*>& argArray2 = safeCastNonNull<AU_DagNode*>(d)->argArray;
	      ArgVec<DagNode*>::const_iterator jEnd = argArray2.end();
	      ArgVec<DagNode*>::const_iterator j = argArray2.begin();
	      if (s->oneSidedId())
		{
		  //
		  //	One-sided identity so we may have to adjust the span.
		  //
		  if (s->leftId())
		    {
		      if (i != e - 1 && identity->equal(*(jEnd - 1)))
			--jEnd;
		    }
		  else  // right identity
		    {
		      if (i != argArray.begin() && identity->equal(*j))
			++j;
		    }
		}
	      for (; j != jEnd; ++j)
		buffer[p++] = *j;
	    }
	  else if (!(identity->equal(d) && disappear(s, i)))
	    buffer[p++] = d;
	}
      //
      //	We can't collapse to a single element even with a one-sided
      //	identity below; for example with a left identity
      //	  f(f(b, id), <something>)
      //	<something> must exist to allow the identity from f(b, id)
      //	to disappear, and if <something> itself is an identity it
      //	can't disappear because its at the right end of the arugment
      //	list.
      //
      Assert(p == nrArgs + expansion - nrIdentities, "bad buffer size");
      argArray.swap(buffer);
    }
  //
  //	If we're in dumb mode then there may be a lot of partially built
  //	instantiated dags lying around that are vunerable to garbage collection.
  //
  if (!dumb)
    MemoryCell::okToCollectGarbage();  // needed because of pathological nesting
  //
  //	This is the one place where deques can come into existence.
  //
  if (!dumb && s->useDeque())
    {
      AU_Deque flat(argArray);
      (void) new (this) AU_DequeDagNode(symbol(), flat);
      return DEQUED;
    }
  return FLATTENED;
}
