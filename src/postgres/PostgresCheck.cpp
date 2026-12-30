#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Analysis/CFG.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Lex/Lexer.h"
#include "clang-tidy/ClangTidyCheck.h"
#include "clang-tidy/ClangTidy.h"
#include "clang-tidy/ClangTidyModule.h"
#include "clang-tidy/ClangTidyModuleRegistry.h"

#include "NullableResult.h"

#include <set>
#include <vector>

using namespace clang;
using namespace clang::tidy;
using namespace clang::ast_matchers;

namespace PostgresCheck {

class BitmapsetReturnValueUsed: public ClangTidyCheck {
public:
  BitmapsetReturnValueUsed(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(callExpr().bind("bitmapset_return_value_used"), this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    if (const CallExpr *callExpr = Result.Nodes.getNodeAs<CallExpr>("bitmapset_return_value_used"))
    {
      const FunctionDecl *funcDecl = callExpr->getDirectCallee();
      if (!funcDecl)
        return;

      std::string functionName = funcDecl->getNameInfo().getAsString();

      if (
        functionName == "bms_add_member" ||
        functionName == "bms_add_members" ||
        functionName == "bms_add_range" ||
        functionName == "bms_del_member"  ||
        functionName == "bms_del_members" ||
        functionName == "bms_difference" ||
        functionName == "bms_intersect" ||
        functionName == "bms_int_members" ||
        functionName == "bms_join" ||
        functionName == "bms_make_singleton" ||
        functionName == "bms_union"
        ) {
        this->verify_return_value_used(Result, callExpr);
      }

    }
  }
private:
  void verify_return_value_used(const MatchFinder::MatchResult &Result, const CallExpr *callExpr)
  {
    if (!isReturnValueUsed(*Result.Context, callExpr)) {
      diag(callExpr->getBeginLoc(), "function return value not used", DiagnosticIDs::Error);
    }
  }

  bool isReturnValueUsed(ASTContext &Context, const CallExpr *Call) {
    const auto &Parents = Context.getParents(*Call);
    if (Parents.empty()) {
      return false; // No parent, likely top-level expression statement.
    }

    // Check the first parent.
    const auto *ParentStmt = Parents[0].get<Stmt>();
    if (!ParentStmt) {
      // Parent is not a statement (could be a Decl, etc.).
      // For simplicity, we'll consider this 'used' to avoid false positives.
      return true;
    }

    // If the direct parent is just the expression statement wrapper, it's unused.
    // e.g., foo(); <-- CallExpr parent is CompoundStmt, grandparent is FunctionDecl
    // but the *immediate* wrapper in the AST is often an implicit ExprWithCleanups
    // or similar, whose parent *is* the CompoundStmt. We need to check if the
    // CallExpr is the *entire* statement.
    if (isa<ExprWithCleanups>(ParentStmt)) {
       ParentStmt = Context.getParents(*ParentStmt)[0].get<Stmt>();
       if (!ParentStmt) return true;
    }

    // If the parent is a CompoundStmt, it means the call is a standalone statement.
    if (isa<CompoundStmt>(ParentStmt)) {
        return false;
    }

    // If the parent is a CastExpression, check the parent of the cast.
    // e.g., (void)foo();
    if (const auto *Cast = dyn_cast<CastExpr>(ParentStmt)) {
        // Check if the cast itself is used. Recurse upwards.
        // We need a way to check the cast's usage. Let's reuse the parent logic.
        // This simple check assumes casting to void means unused.
        if (Cast->getCastKind() == CK_ToVoid) {
            return false;
        }
        // Otherwise, assume the casted value *is* used somewhere else.
         return true;
    }

    // If the parent is a BinaryOperator (like assignment) or used in a variable
    // declaration, or returned, it's used.
    if (isa<BinaryOperator>(ParentStmt) || isa<DeclStmt>(ParentStmt) ||
        isa<ReturnStmt>(ParentStmt) || isa<ConditionalOperator>(ParentStmt)) {
        return true;
    }

    // Default assumption: If it's part of a larger expression/statement, it's used.
    // This avoids false positives in complex cases.
    return true;
  }

};

class BitmapsetMemberType: public ClangTidyCheck {
public:
  BitmapsetMemberType(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(callExpr().bind("bitmapset_member_type"), this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    if (const CallExpr *callExpr = Result.Nodes.getNodeAs<CallExpr>("bitmapset_member_type"))
    {
      SourceLocation loc = callExpr->getBeginLoc();

      const FunctionDecl *funcDecl = callExpr->getDirectCallee();
      if (!funcDecl)
        return;

      std::string functionName = funcDecl->getNameInfo().getAsString();

      if (functionName == "bms_add_member" || functionName == "bms_del_member") {
        this->verify_bitmapset_member(loc, functionName, callExpr->getArg(1));
      }
      if (functionName == "bms_make_singleton") {
        this->verify_bitmapset_member(loc, functionName, callExpr->getArg(0));
      }
      if (functionName == "bms_add_range") {
        this->verify_bitmapset_member(loc, functionName, callExpr->getArg(1));
        this->verify_bitmapset_member(loc, functionName, callExpr->getArg(2));
      }
    }
  }

private:
  /*
   * Adding anything but small ints to a bitmapset is usally a mistake and an Index was
   * meant to be added instead. e.g. RelOptInfo->relid (Index) was meant to be added but the code
   * is adding RangeTblEntry->relid (Oid).
   */
  // A value taken modulo an int fits into an int, whatever the type of the dividend.
  static bool isModuloByInt(const Expr *expr)
  {
    const auto *op = dyn_cast<BinaryOperator>(expr->IgnoreParens());
    if (!op || op->getOpcode() != BO_Rem)
      return false;

    QualType divisorType = op->getRHS()->IgnoreParenImpCasts()->getType().getCanonicalType();
    return divisorType->isSpecificBuiltinType(BuiltinType::Int);
  }

  void verify_bitmapset_member(SourceLocation loc, const std::string functionName, const Expr *arg)
  {
    QualType argType = arg->getType();

    if (const ImplicitCastExpr *implicitCast = dyn_cast<ImplicitCastExpr>(arg)) {
      QualType sourceType = implicitCast->getSubExpr()->getType();
      if (sourceType != argType && !isModuloByInt(implicitCast->getSubExpr()))
      {
        std::string typeName = sourceType.getAsString();

        if (
          typeName != "AttrNumber" &&
          typeName != "CommandTag" &&
          typeName != "CompareType" &&
          typeName != "Index" &&
          typeName != "int16" &&
          typeName != "uint16"
        )
        {
          diag(loc, "potential wrong function argument. %0 called with datatype %1", DiagnosticIDs::Error) << functionName << typeName;
        }

      }
    }
  }

  void verify_return_value_used(const MatchFinder::MatchResult &Result, const CallExpr *callExpr)
  {
    if (!isReturnValueUsed(*Result.Context, callExpr)) {
      diag(callExpr->getBeginLoc(), "function return value not used", DiagnosticIDs::Error);
    }
  }

  bool isReturnValueUsed(ASTContext &Context, const CallExpr *Call) {
    const auto &Parents = Context.getParents(*Call);
    if (Parents.empty()) {
      return false; // No parent, likely top-level expression statement.
    }

    // Check the first parent.
    const auto *ParentStmt = Parents[0].get<Stmt>();
    if (!ParentStmt) {
      // Parent is not a statement (could be a Decl, etc.).
      // For simplicity, we'll consider this 'used' to avoid false positives.
      return true;
    }

    // If the direct parent is just the expression statement wrapper, it's unused.
    // e.g., foo(); <-- CallExpr parent is CompoundStmt, grandparent is FunctionDecl
    // but the *immediate* wrapper in the AST is often an implicit ExprWithCleanups
    // or similar, whose parent *is* the CompoundStmt. We need to check if the
    // CallExpr is the *entire* statement.
    if (isa<ExprWithCleanups>(ParentStmt)) {
       ParentStmt = Context.getParents(*ParentStmt)[0].get<Stmt>();
       if (!ParentStmt) return true;
    }

    // If the parent is a CompoundStmt, it means the call is a standalone statement.
    if (isa<CompoundStmt>(ParentStmt)) {
        return false;
    }

    // If the parent is a CastExpression, check the parent of the cast.
    // e.g., (void)foo();
    if (const auto *Cast = dyn_cast<CastExpr>(ParentStmt)) {
        // Check if the cast itself is used. Recurse upwards.
        // We need a way to check the cast's usage. Let's reuse the parent logic.
        // This simple check assumes casting to void means unused.
        if (Cast->getCastKind() == CK_ToVoid) {
            return false;
        }
        // Otherwise, assume the casted value *is* used somewhere else.
         return true;
    }

    // If the parent is a BinaryOperator (like assignment) or used in a variable
    // declaration, or returned, it's used.
    if (isa<BinaryOperator>(ParentStmt) || isa<DeclStmt>(ParentStmt) ||
        isa<ReturnStmt>(ParentStmt) || isa<ConditionalOperator>(ParentStmt)) {
        return true;
    }

    // Default assumption: If it's part of a larger expression/statement, it's used.
    // This avoids false positives in complex cases.
    return true;
  }

};

// Functions for which NULL is a normal result must have their result checked
// before it is dereferenced.
class NullableResult : public NullableCheck::NullableResult {
public:
  NullableResult(StringRef Name, ClangTidyContext *Context)
      : NullableCheck::NullableResult(Name, Context,
                                      {"BackendPidGetProc", "BackendPidGetProcWithLock",
                                       "try_relation_open", "try_table_open"}) {}
};

// A snapshot from PushActiveSnapshot() must be popped before the transaction
// commits, or the commit warns that the snapshot is still active.
class ActiveSnapshot : public ClangTidyCheck {
public:
  ActiveSnapshot(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        functionDecl(isDefinition(), hasBody(hasDescendant(callExpr(callee(functionDecl(
                                         hasAnyName("PushActiveSnapshot", "PushCopiedSnapshot")))))))
            .bind("func"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>("func");
    ASTContext &Ctx = *Result.Context;

    CFG::BuildOptions Options;
    Options.setAllAlwaysAdd();
    std::unique_ptr<CFG> Graph =
        CFG::buildCFG(Func, const_cast<Stmt *>(Func->getBody()), &Ctx, Options);
    if (!Graph)
      return;

    for (const CFGBlock *Block : *Graph)
      for (size_t I = 0; I < Block->size(); I++)
        if (const CallExpr *Call = callAt(Block, I);
            Call && (isCall(Call, "PushActiveSnapshot") || isCall(Call, "PushCopiedSnapshot")))
          walk(Block, I + 1);
  }

private:
  std::set<const CallExpr *> Reported;

  static const CallExpr *callAt(const CFGBlock *Block, size_t I) {
    auto Elem = (*Block)[I].getAs<CFGStmt>();
    return Elem ? dyn_cast<CallExpr>(Elem->getStmt()) : nullptr;
  }

  static bool isCall(const CallExpr *Call, StringRef Name) {
    const FunctionDecl *Callee = Call->getDirectCallee();
    return Callee && Callee->getIdentifier() && Callee->getName() == Name;
  }

  static bool callsActiveSnapshotSet(const Stmt *S) {
    if (!S)
      return false;
    if (const auto *Call = dyn_cast<CallExpr>(S); Call && isCall(Call, "ActiveSnapshotSet"))
      return true;
    for (const Stmt *Child : S->children())
      if (callsActiveSnapshotSet(Child))
        return true;
    return false;
  }

  static bool refersToAny(const Stmt *S, const std::set<const VarDecl *> &Vars) {
    if (!S)
      return false;
    if (const auto *Ref = dyn_cast<DeclRefExpr>(S))
      if (const auto *Var = dyn_cast<VarDecl>(Ref->getDecl()); Var && Vars.count(Var))
        return true;
    for (const Stmt *Child : S->children())
      if (refersToAny(Child, Vars))
        return true;
    return false;
  }

  // Report commits on paths from the push that do not pop the snapshot
  void walk(const CFGBlock *Start, size_t First) {
    std::vector<std::pair<const CFGBlock *, size_t>> Work{{Start, First}};
    std::set<const CFGBlock *> Visited;
    // Variables assigned after the push, such as a flag that says to pop
    std::set<const VarDecl *> Assigned;
    while (!Work.empty()) {
      auto [Block, Index] = Work.back();
      Work.pop_back();
      bool Ended = false;
      for (size_t I = Index; I < Block->size() && !Ended; I++) {
        if (auto Elem = (*Block)[I].getAs<CFGStmt>()) {
          const auto *Op = dyn_cast<BinaryOperator>(Elem->getStmt());
          const auto *Lhs = Op && Op->isAssignmentOp() ? dyn_cast<DeclRefExpr>(Op->getLHS()->IgnoreParenImpCasts())
                                                       : nullptr;
          if (const auto *Var = Lhs ? dyn_cast<VarDecl>(Lhs->getDecl()) : nullptr)
            Assigned.insert(Var);
        }
        const CallExpr *Call = callAt(Block, I);
        if (!Call)
          continue;
        if (isCall(Call, "PopActiveSnapshot")) {
          Ended = true;
        } else if (isCall(Call, "CommitTransactionCommand")) {
          if (Reported.insert(Call).second)
            diag(Call->getBeginLoc(),
                 "CommitTransactionCommand() while the snapshot from PushActiveSnapshot() is "
                 "still active on this path",
                 DiagnosticIDs::Error);
          Ended = true;
        }
      }
      if (Ended)
        continue;

      // Code that checks ActiveSnapshotSet() or a variable set after the
      // push handles the snapshot itself
      const Stmt *Cond = Block->getTerminatorCondition();
      if (callsActiveSnapshotSet(Cond) || refersToAny(Cond, Assigned))
        continue;

      for (const auto &Succ : Block->succs())
        if (Succ && Visited.insert(Succ).second)
          Work.push_back({Succ, 0});
    }
  }
};

// A ReScanCustomScan function that rescans a child must pass on the changed
// parameters, since ExecReScan does not do it for the children of a custom scan.
class CustomScanRescan : public ClangTidyCheck {
public:
  CustomScanRescan(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        initListExpr(hasType(hasUnqualifiedDesugaredType(
                         recordType(hasDeclaration(recordDecl(hasName("CustomExecMethods")))))))
            .bind("methods"),
        this);
    Finder->addMatcher(
        binaryOperator(hasOperatorName("="),
                       hasLHS(ignoringParenImpCasts(
                           memberExpr(member(fieldDecl(hasName("ReScanCustomScan")))))),
                       hasRHS(expr().bind("assigned"))),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    if (const auto *Init = Result.Nodes.getNodeAs<InitListExpr>("methods")) {
      if (!Init->isSemanticForm() && Init->getSemanticForm())
        Init = Init->getSemanticForm();
      const RecordDecl *Record = Init->getType()->getAsRecordDecl();
      if (!Record)
        return;
      for (const FieldDecl *Field : Record->fields())
        if (Field->getName() == "ReScanCustomScan" &&
            Field->getFieldIndex() < Init->getNumInits())
          checkFunction(Init->getInit(Field->getFieldIndex()), *Result.Context);
    }
    if (const auto *Assigned = Result.Nodes.getNodeAs<Expr>("assigned"))
      checkFunction(Assigned, *Result.Context);
  }

private:
  std::set<const FunctionDecl *> Checked;

  void checkFunction(const Expr *Value, ASTContext &Ctx) {
    const auto *Ref = dyn_cast<DeclRefExpr>(Value->IgnoreParenCasts());
    if (!Ref)
      return;
    const auto *Func = dyn_cast<FunctionDecl>(Ref->getDecl());
    const FunctionDecl *Def = nullptr;
    if (!Func || !Func->hasBody(Def) || !Checked.insert(Def).second)
      return;

    auto callTo = [&](StringRef Name) {
      return match(findAll(callExpr(callee(functionDecl(hasName(Name)))).bind("call")),
                   *Def->getBody(), Ctx);
    };
    auto Rescans = callTo("ExecReScan");
    if (Rescans.empty() || !callTo("UpdateChangedParamSet").empty())
      return;

    diag(Rescans.front().getNodeAs<CallExpr>("call")->getBeginLoc(),
         "%0 rescans a child without passing the changed parameters to it with "
         "UpdateChangedParamSet()",
         DiagnosticIDs::Error)
        << Def;
  }
};

} // namespace PostgresCheck

namespace {

class PostgresCheckModule : public ClangTidyModule {
public:
  void addCheckFactories(ClangTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<PostgresCheck::ActiveSnapshot>("postgres-active-snapshot");
    CheckFactories.registerCheck<PostgresCheck::BitmapsetReturnValueUsed>("postgres-bitmapset-return");
    CheckFactories.registerCheck<PostgresCheck::BitmapsetMemberType>("postgres-bitmapset-member");
    CheckFactories.registerCheck<PostgresCheck::CustomScanRescan>("postgres-custom-scan-rescan");
    CheckFactories.registerCheck<PostgresCheck::NullableResult>("postgres-nullable-result");
  }
};

} // namespace

namespace clang::tidy {

// Register the module using this statically initialized variable.
static ClangTidyModuleRegistry::Add<::PostgresCheckModule>
    X("postgres-check-module", "Adds 'postgres-check' checks.");

// This anchor is used to force the linker to link in the generated object file
// and thus register the module.
volatile int postgresCheckAnchorSource = 0;

} // namespace clang::tidy
