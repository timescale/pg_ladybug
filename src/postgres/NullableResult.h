#pragma once

#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Analysis/CFG.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Lex/Lexer.h"
#include "clang-tidy/ClangTidyCheck.h"

#include <set>
#include <vector>

namespace NullableCheck {

using namespace clang;
using namespace clang::tidy;
using namespace clang::ast_matchers;

// Results of functions for which NULL is a normal result must be checked
// before they are dereferenced.
class NullableResult : public ClangTidyCheck {
public:
  NullableResult(StringRef Name, ClangTidyContext *Context, std::vector<StringRef> Functions)
      : ClangTidyCheck(Name, Context), Functions(std::move(Functions)) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(callExpr(callee(functionDecl(hasAnyName(Functions))),
                                hasAncestor(functionDecl(isDefinition()).bind("func")))
                           .bind("lookup"),
                       this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Lookup = Result.Nodes.getNodeAs<CallExpr>("lookup");
    const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>("func");
    ASTContext &Ctx = *Result.Context;
    SM = Result.SourceManager;
    LO = &Ctx.getLangOpts();

    if (!canReturnNull(Lookup, Ctx) || inMacro(Lookup->getBeginLoc(), "Assert"))
      return;

    // Find how the result is used, skipping parentheses and casts
    DynTypedNode Node = DynTypedNode::create(*Lookup);
    const Expr *Value = Lookup;
    while (true) {
      auto Parents = Ctx.getParents(Node);
      if (Parents.empty())
        return;
      const auto *Parent = Parents[0].get<Expr>();
      if (Parent && (isa<ParenExpr>(Parent) || isa<ImplicitCastExpr>(Parent) || isa<CStyleCastExpr>(Parent))) {
        Node = Parents[0];
        Value = Parent;
        continue;
      }

      if (Parent && isDereference(Parent, Value)) {
        report(Parent, Lookup);
        return;
      }

      // Track a local variable that gets the result
      if (const auto *Decl = Parents[0].get<VarDecl>(); Decl && Decl->hasLocalStorage()) {
        track(Func, Ctx, Decl, nullptr, Lookup);
      } else if (const auto *Op = dyn_cast_or_null<BinaryOperator>(Parent);
                 Op && Op->getOpcode() == BO_Assign && Op->getRHS() == Value) {
        const auto *Lhs = dyn_cast<DeclRefExpr>(Op->getLHS()->IgnoreParenImpCasts());
        if (const auto *Local = Lhs ? dyn_cast<VarDecl>(Lhs->getDecl()) : nullptr;
            Local && Local->hasLocalStorage())
          track(Func, Ctx, Local, Op, Lookup);
      }
      return;
    }
  }

protected:
  // Whether the call can return NULL with the arguments it gets
  virtual bool canReturnNull(const CallExpr *Call, ASTContext &Ctx) const { return true; }

private:
  std::vector<StringRef> Functions;
  const SourceManager *SM = nullptr;
  const LangOptions *LO = nullptr;
  std::set<SourceLocation> Reported;

  static bool isDereference(const Expr *Parent, const Expr *Value) {
    if (const auto *Member = dyn_cast<MemberExpr>(Parent))
      return Member->isArrow() && Member->getBase() == Value;
    if (const auto *Unary = dyn_cast<UnaryOperator>(Parent))
      return Unary->getOpcode() == UO_Deref;
    if (const auto *Subscript = dyn_cast<ArraySubscriptExpr>(Parent))
      return Subscript->getBase() == Value;
    return false;
  }

  // Whether the location comes from an expansion of the macro
  bool inMacro(SourceLocation Loc, StringRef Macro) const {
    while (Loc.isMacroID()) {
      if (Lexer::getImmediateMacroName(Loc, *SM, *LO) == Macro)
        return true;
      Loc = SM->getImmediateMacroCallerLoc(Loc);
    }
    return false;
  }

  // Report the first dereference of each lookup
  void report(const Stmt *Use, const CallExpr *Lookup) {
    SourceLocation Loc = Use->getBeginLoc();
    if (inMacro(Loc, "Assert") || !Reported.insert(Lookup->getBeginLoc()).second)
      return;
    diag(Loc, "%0() can return NULL here and the result is dereferenced without a NULL check",
         DiagnosticIDs::Error)
        << Lookup->getDirectCallee()->getName();
  }

  static bool refersTo(const Stmt *S, const VarDecl *Var) {
    if (!S)
      return false;
    if (const auto *Ref = dyn_cast<DeclRefExpr>(S))
      return Ref->getDecl() == Var;
    for (const Stmt *Child : S->children())
      if (refersTo(Child, Var))
        return true;
    return false;
  }

  // Report dereferences of the variable on paths from the assignment, until
  // a condition checks the variable or it gets a new value
  void track(const FunctionDecl *Func, ASTContext &Ctx, const VarDecl *Var, const Stmt *Assign,
             const CallExpr *Lookup) {
    CFG::BuildOptions Options;
    Options.setAllAlwaysAdd();
    std::unique_ptr<CFG> Graph =
        CFG::buildCFG(Func, const_cast<Stmt *>(Func->getBody()), &Ctx, Options);
    if (!Graph)
      return;

    std::vector<std::pair<const CFGBlock *, size_t>> Work;
    for (const CFGBlock *Block : *Graph) {
      for (size_t I = 0; I < Block->size(); I++) {
        auto Elem = (*Block)[I].getAs<CFGStmt>();
        if (!Elem)
          continue;
        const Stmt *S = Elem->getStmt();
        const auto *Decl = dyn_cast<DeclStmt>(S);
        if (Assign ? S == Assign
                   : Decl && Decl->isSingleDecl() && Decl->getSingleDecl() == Var &&
                         Var->getInit() && Var->getInit()->IgnoreParenCasts() == Lookup)
          Work.push_back({Block, I + 1});
      }
    }

    std::set<const CFGBlock *> Visited;
    while (!Work.empty()) {
      auto [Block, Index] = Work.back();
      Work.pop_back();
      bool Ended = false;
      for (size_t I = Index; I < Block->size() && !Ended; I++) {
        auto Elem = (*Block)[I].getAs<CFGStmt>();
        if (!Elem)
          continue;
        const Stmt *S = Elem->getStmt();
        if (const auto *Decl = dyn_cast<DeclStmt>(S)) {
          for (const auto *D : Decl->decls())
            Ended |= D == Var;
        } else if (const auto *Op = dyn_cast<BinaryOperator>(S); Op && Op->isAssignmentOp()) {
          const auto *Lhs = dyn_cast<DeclRefExpr>(Op->getLHS()->IgnoreParenImpCasts());
          Ended = Lhs && Lhs->getDecl() == Var;
        } else if (const auto *Unary = dyn_cast<UnaryOperator>(S); Unary && Unary->getOpcode() == UO_AddrOf) {
          // Something else may set or check the variable through its address
          Ended = refersTo(Unary->getSubExpr(), Var);
        } else if (const auto *Parent = dyn_cast<Expr>(S)) {
          for (const Stmt *Child : Parent->children()) {
            const auto *Value = dyn_cast_or_null<Expr>(Child);
            const auto *Ref = Value ? dyn_cast<DeclRefExpr>(Value->IgnoreParenCasts()) : nullptr;
            if (Ref && Ref->getDecl() == Var && isDereference(Parent, Value))
              report(Parent, Lookup);
          }
        }
      }
      if (Ended)
        continue;

      // A condition on the variable checks it, unless it is an Assert
      const Stmt *Terminator = Block->getTerminatorStmt();
      if (Terminator && !inMacro(Terminator->getBeginLoc(), "Assert") &&
          refersTo(Block->getTerminatorCondition(), Var))
        continue;

      for (const auto &Succ : Block->succs())
        if (Succ && Visited.insert(Succ).second)
          Work.push_back({Succ, 0});
    }
  }
};

} // namespace NullableCheck
