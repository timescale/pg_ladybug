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

#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace clang;
using namespace clang::tidy;
using namespace clang::ast_matchers;

namespace TimescaleDBCheck {

// Switching the current user must go through the allowed helper functions,
// and only the allowed functions may read the catalog owner.
class UserSwitch : public ClangTidyCheck {
public:
  UserSwitch(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        callExpr(callee(functionDecl(hasName("SetUserIdAndSecContext"))),
                 unless(hasAncestor(functionDecl(hasAnyName("ts_security_context_enter", "ts_security_context_exit")))))
            .bind("switch"),
        this);
    Finder->addMatcher(
        memberExpr(member(fieldDecl(hasName("owner_uid"),
                                    hasParent(recordDecl(hasName("CatalogDatabaseInfo"))))),
                   unless(hasAncestor(functionDecl(hasAnyName("ts_relation_define", "catalog_database_info_init")))))
            .bind("owner"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    if (const auto *Call = Result.Nodes.getNodeAs<CallExpr>("switch"))
      diag(Call->getBeginLoc(), "use ts_security_context_enter() to switch user",
           DiagnosticIDs::Error);
    if (const auto *Member = Result.Nodes.getNodeAs<MemberExpr>("owner"))
      diag(Member->getMemberLoc(),
           "only ts_relation_define() may switch to the catalog owner",
           DiagnosticIDs::Error);
  }
};

// Comparisons with InvalidOid must use OidIsValid() instead.
class OidIsValid : public ClangTidyCheck {
public:
  OidIsValid(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(binaryOperator(hasAnyOperatorName("==", "!=")).bind("cmp"), this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Cmp = Result.Nodes.getNodeAs<BinaryOperator>("cmp");
    const SourceManager &SM = *Result.SourceManager;
    const LangOptions &LO = Result.Context->getLangOpts();

    // Skip comparisons written inside a macro, such as OidIsValid() itself
    if (Cmp->getOperatorLoc().isMacroID())
      return;

    if (isInvalidOid(Cmp->getLHS(), SM, LO) || isInvalidOid(Cmp->getRHS(), SM, LO))
      diag(Cmp->getOperatorLoc(),
           "use OidIsValid() instead of comparing with InvalidOid",
           DiagnosticIDs::Error);
  }

private:
  // Whether the expression comes from an expansion of the InvalidOid macro.
  static bool isInvalidOid(const Expr *E, const SourceManager &SM, const LangOptions &LO) {
    SourceLocation Loc = E->IgnoreParenImpCasts()->getBeginLoc();
    while (Loc.isMacroID()) {
      if (Lexer::getImmediateMacroName(Loc, SM, LO) == "InvalidOid")
        return true;
      Loc = SM.getImmediateMacroCallerLoc(Loc);
    }
    return false;
  }
};

// Indexing Datum and bool arrays with an attribute number must use
// AttrNumberGetAttrOffset() instead of subtracting 1.
class AttrNumberGetAttrOffset : public ClangTidyCheck {
public:
  AttrNumberGetAttrOffset(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(arraySubscriptExpr().bind("subscript"), this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Subscript = Result.Nodes.getNodeAs<ArraySubscriptExpr>("subscript");

    // Only real arrays, not pointers
    const Type *BaseType = Subscript->getBase()->IgnoreParenImpCasts()->getType().getTypePtr();
    const ArrayType *Array = BaseType->getAsArrayTypeUnsafe();
    if (!Array)
      return;

    QualType Element = Array->getElementType().getUnqualifiedType();
    if (Element.getAsString() != "Datum" && !Element->isBooleanType())
      return;

    const auto *Sub = dyn_cast<BinaryOperator>(Subscript->getIdx()->IgnoreParens());
    if (!Sub || Sub->getOpcode() != BO_Sub)
      return;

    // Skip a subtraction written inside a macro, such as AttrNumberGetAttrOffset() itself
    if (Sub->getOperatorLoc().isMacroID())
      return;

    const auto *One = dyn_cast<IntegerLiteral>(Sub->getRHS()->IgnoreParenImpCasts());
    if (!One || One->getValue() != 1)
      return;

    diag(Sub->getOperatorLoc(),
         "use AttrNumberGetAttrOffset() to index Datum and bool arrays",
         DiagnosticIDs::Error);
  }
};

// hash_create must get HASH_CONTEXT, so the hash table does not end up in
// TopMemoryContext by accident.
class HashCreateContext : public ClangTidyCheck {
public:
  HashCreateContext(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        callExpr(callee(functionDecl(hasName("hash_create"))), argumentCountIs(4)).bind("call"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Call = Result.Nodes.getNodeAs<CallExpr>("call");
    ASTContext &Ctx = *Result.Context;
    const Expr *Flags = Call->getArg(3);

    Expr::EvalResult Value;
    if (Flags->EvaluateAsInt(Value, Ctx)) {
      if ((Value.Val.getInt().getZExtValue() & HashContext) != 0)
        return;
    } else if (assertedBefore(Call, Flags, Result)) {
      return;
    }

    diag(Call->getBeginLoc(), "hash_create without HASH_CONTEXT flag", DiagnosticIDs::Error);
  }

private:
  // Value of HASH_CONTEXT in utils/hsearch.h
  static constexpr uint64_t HashContext = 0x0400;

  // Whether the statement before the call is Assert(<flags> & HASH_CONTEXT).
  static bool assertedBefore(const CallExpr *Call, const Expr *Flags,
                             const MatchFinder::MatchResult &Result) {
    ASTContext &Ctx = *Result.Context;
    const SourceManager &SM = *Result.SourceManager;
    const LangOptions &LO = Ctx.getLangOpts();

    // Find the statement in the enclosing block that holds the call
    DynTypedNode Node = DynTypedNode::create(*Call);
    const CompoundStmt *Block = nullptr;
    const Stmt *Holder = nullptr;
    while (true) {
      auto Parents = Ctx.getParents(Node);
      if (Parents.empty())
        return false;
      if (const auto *Compound = Parents[0].get<CompoundStmt>()) {
        Block = Compound;
        Holder = Node.get<Stmt>();
        break;
      }
      Node = Parents[0];
    }
    if (!Holder)
      return false;

    const Stmt *Prev = nullptr;
    for (const Stmt *Child : Block->body()) {
      if (Child == Holder)
        break;
      Prev = Child;
    }
    if (!Prev || !Prev->getBeginLoc().isMacroID())
      return false;
    if (Lexer::getImmediateMacroName(Prev->getBeginLoc(), SM, LO) != "Assert")
      return false;

    StringRef AssertText = Lexer::getSourceText(
        SM.getExpansionRange(Prev->getSourceRange()), SM, LO);
    StringRef FlagsText = Lexer::getSourceText(
        CharSourceRange::getTokenRange(Flags->getSourceRange()), SM, LO);
    if (FlagsText.empty())
      return false;

    std::string Condition = withoutSpaces(AssertText);
    std::string FlagsName = withoutSpaces(FlagsText);
    return Condition.find("(" + FlagsName + "&HASH_CONTEXT)") != std::string::npos ||
           Condition.find("(HASH_CONTEXT&" + FlagsName + ")") != std::string::npos;
  }

  static std::string withoutSpaces(StringRef Text) {
    std::string Out;
    for (char C : Text)
      if (!isspace(static_cast<unsigned char>(C)))
        Out += C;
    return Out;
  }
};

// Saving the old memory context from MemoryContextSwitchTo() in a local
// variable must be followed by switching back to it.
class MemoryContextSwitchBack : public ClangTidyCheck {
public:
  MemoryContextSwitchBack(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    auto Switch = ignoringParenImpCasts(
        callExpr(callee(functionDecl(hasName("MemoryContextSwitchTo")))).bind("switch"));
    auto Function = hasAncestor(functionDecl(hasBody(compoundStmt().bind("body"))));

    Finder->addMatcher(
        binaryOperator(isAssignmentOperator(),
                       hasLHS(ignoringParenImpCasts(
                           declRefExpr(to(varDecl(hasLocalStorage()).bind("var"))))),
                       hasRHS(Switch), Function),
        this);
    Finder->addMatcher(varDecl(hasLocalStorage(), hasInitializer(Switch), Function).bind("var"),
                       this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Var = Result.Nodes.getNodeAs<VarDecl>("var");
    const auto *Switch = Result.Nodes.getNodeAs<CallExpr>("switch");
    const auto *Body = Result.Nodes.getNodeAs<CompoundStmt>("body");
    const SourceManager &SM = *Result.SourceManager;

    auto Back = match(
        findAll(callExpr(callee(functionDecl(hasName("MemoryContextSwitchTo"))),
                         hasArgument(0, ignoringParenImpCasts(
                                            declRefExpr(to(varDecl(equalsNode(Var)))))))
                    .bind("back")),
        *Body, *Result.Context);
    for (const auto &Node : Back) {
      const auto *Call = Node.getNodeAs<CallExpr>("back");
      if (SM.isBeforeInTranslationUnit(Switch->getBeginLoc(), Call->getBeginLoc()))
        return;
    }

    diag(Switch->getBeginLoc(), "MemoryContextSwitchTo() without switching back to %0",
         DiagnosticIDs::Error)
        << Var;
  }
};

// A tuple from heap_form_tuple() assigned to a variable must be freed with
// heap_freetuple(), returned, or passed to HeapTupleGetDatum(). Declarations
// with an initializer are not checked, like in the Coccinelle rule.
class HeapFreeTuple : public ClangTidyCheck {
public:
  HeapFreeTuple(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    auto Form = ignoringParenImpCasts(
        callExpr(callee(functionDecl(hasName("heap_form_tuple")))).bind("form"));
    auto Function = hasAncestor(functionDecl(hasBody(compoundStmt().bind("body"))));

    Finder->addMatcher(
        binaryOperator(isAssignmentOperator(),
                       hasLHS(ignoringParenImpCasts(declRefExpr(to(varDecl().bind("var"))))),
                       hasRHS(Form), Function),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Var = Result.Nodes.getNodeAs<VarDecl>("var");
    const auto *Form = Result.Nodes.getNodeAs<CallExpr>("form");
    const auto *Body = Result.Nodes.getNodeAs<CompoundStmt>("body");
    const SourceManager &SM = *Result.SourceManager;

    auto IsVar = ignoringParenImpCasts(declRefExpr(to(varDecl(equalsNode(Var)))));
    auto Uses = match(
        findAll(stmt(anyOf(
                         callExpr(callee(functionDecl(hasAnyName("heap_freetuple",
                                                                 "HeapTupleGetDatum"))),
                                  hasArgument(0, IsVar)),
                         returnStmt(hasReturnValue(IsVar))))
                    .bind("use")),
        *Body, *Result.Context);
    for (const auto &Node : Uses) {
      const auto *Use = Node.getNodeAs<Stmt>("use");
      if (SM.isBeforeInTranslationUnit(Form->getBeginLoc(), Use->getBeginLoc()))
        return;
    }

    diag(Form->getBeginLoc(), "heap_form_tuple() without heap_freetuple() for %0",
         DiagnosticIDs::Error)
        << Var;
  }
};

// Names must use NameData and its helpers instead of plain char arrays.
class NameDataUsage : public ClangTidyCheck {
public:
  NameDataUsage(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(fieldDecl(hasType(constantArrayType(hasElementType(asString("char")))),
                                 unless(hasParent(recordDecl(hasName("nameData")))))
                           .bind("field"),
                       this);
    Finder->addMatcher(
        callExpr(callee(functionDecl(hasName("strlcpy"))), argumentCountIs(3),
                 hasArgument(0, ignoringParenImpCasts(declRefExpr())))
            .bind("strlcpy"),
        this);
    Finder->addMatcher(
        callExpr(callee(functionDecl(hasName("memcpy"))), argumentCountIs(3)).bind("memcpy"),
        this);
    Finder->addMatcher(
        memberExpr(member(fieldDecl(hasName("data"), hasParent(recordDecl(hasName("nameData"))))))
            .bind("data"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const SourceManager &SM = *Result.SourceManager;
    const LangOptions &LO = Result.Context->getLangOpts();

    if (const auto *Field = Result.Nodes.getNodeAs<FieldDecl>("field")) {
      TypeLoc Loc = Field->getTypeSourceInfo()->getTypeLoc();
      auto Array = Loc.getAs<ConstantArrayTypeLoc>();
      if (Array && isNameDataLen(Array.getSizeExpr(), SM, LO))
        diag(Field->getLocation(), "use NameData instead of char[NAMEDATALEN]",
             DiagnosticIDs::Error);
    }

    for (const char *Id : {"strlcpy", "memcpy"}) {
      const auto *Call = Result.Nodes.getNodeAs<CallExpr>(Id);
      if (Call && isNameDataLen(Call->getArg(2), SM, LO))
        diag(Call->getBeginLoc(), "use NameData and namestrcpy() instead of %0 with NAMEDATALEN",
             DiagnosticIDs::Error)
            << Id;
    }

    if (const auto *Member = Result.Nodes.getNodeAs<MemberExpr>("data")) {
      // Skip a member access written inside a macro, such as NameStr() itself
      if (!writtenInMacro(Member->getMemberLoc(), SM))
        diag(Member->getMemberLoc(), "use NameStr() instead of accessing the data member",
             DiagnosticIDs::Error);
    }
  }

private:
  // Whether the token at the location was written in a macro definition, as
  // opposed to user code passed to a macro as an argument.
  static bool writtenInMacro(SourceLocation Loc, const SourceManager &SM) {
    while (Loc.isMacroID() && SM.isMacroArgExpansion(Loc))
      Loc = SM.getImmediateSpellingLoc(Loc);
    return Loc.isMacroID();
  }

  // Whether the expression is the NAMEDATALEN macro, not an expression using it.
  static bool isNameDataLen(const Expr *E, const SourceManager &SM, const LangOptions &LO) {
    if (!E)
      return false;
    const auto *Literal = dyn_cast<IntegerLiteral>(E->IgnoreParenImpCasts());
    if (!Literal)
      return false;
    SourceLocation Loc = Literal->getLocation();
    while (Loc.isMacroID()) {
      if (Lexer::getImmediateMacroName(Loc, SM, LO) == "NAMEDATALEN")
        return true;
      Loc = SM.getImmediateMacroCallerLoc(Loc);
    }
    return false;
  }
};

// Hypertables and their dimensions from the hypertable cache must not be used
// on any path after the cache is released.
class HypertableCache : public ClangTidyCheck {
public:
  HypertableCache(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        functionDecl(isDefinition(),
                     hasBody(hasDescendant(callExpr(callee(functionDecl(hasName("ts_cache_release")))))))
            .bind("func"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>("func");
    ASTContext &Ctx = *Result.Context;
    const Stmt *Body = Func->getBody();

    // Map each tracked variable to the cache it came from
    std::map<const VarDecl *, const VarDecl *> Tracked;
    auto CacheVar = ignoringParenImpCasts(declRefExpr(to(varDecl().bind("cache"))));
    auto Lookup = callExpr(anyOf(
        allOf(callee(functionDecl(hasAnyName("ts_hypertable_cache_get_entry",
                                             "ts_hypertable_cache_get_entry_rv",
                                             "ts_hypertable_cache_get_entry_with_table",
                                             "ts_hypertable_cache_get_entry_by_id"))),
              hasArgument(0, CacheVar)),
        allOf(callee(functionDecl(hasName("ts_hypertable_cache_get_cache_and_entry"))),
              hasArgument(2, unaryOperator(hasOperatorName("&"), hasUnaryOperand(CacheVar))))));
    collect(Body, Ctx, ignoringParenImpCasts(Lookup), [&](const BoundNodes &N, const VarDecl *Var) {
      Tracked[Var] = N.getNodeAs<VarDecl>("cache");
    });

    auto HtVar = ignoringParenImpCasts(declRefExpr(to(varDecl().bind("ht"))));
    auto DimLookup = callExpr(anyOf(
        allOf(callee(functionDecl(hasAnyName("ts_hyperspace_get_dimension", "ts_hyperspace_get_mutable_dimension",
                                             "ts_hyperspace_get_dimension_by_id",
                                             "ts_hyperspace_get_dimension_by_name",
                                             "ts_hyperspace_get_mutable_dimension_by_name",
                                             "ts_hyperspace_get_dimension_by_attno"))),
              hasArgument(0, ignoringParenImpCasts(
                                 memberExpr(member(hasName("space")), hasObjectExpression(HtVar))))),
        allOf(callee(functionDecl(hasName("get_open_dimension_for_hypertable"))), hasArgument(0, HtVar)),
        allOf(callee(functionDecl(hasName("cagg_hypertable_dim_supported"))), hasArgument(1, HtVar))));
    collect(Body, Ctx, ignoringParenImpCasts(DimLookup), [&](const BoundNodes &N, const VarDecl *Var) {
      auto It = Tracked.find(N.getNodeAs<VarDecl>("ht"));
      if (It != Tracked.end())
        Tracked[Var] = It->second;
    });

    if (Tracked.empty())
      return;

    CFG::BuildOptions Options;
    Options.setAllAlwaysAdd();
    std::unique_ptr<CFG> Graph = CFG::buildCFG(Func, const_cast<Stmt *>(Body), &Ctx, Options);
    if (!Graph)
      return;

    // Assignment targets are not uses
    std::set<const Stmt *> AssignTargets;
    for (const auto &N : match(findAll(binaryOperator(isAssignmentOperator(),
                                                      hasLHS(ignoringParenImpCasts(declRefExpr().bind("lhs"))))),
                               *Body, Ctx))
      AssignTargets.insert(N.getNodeAs<Stmt>("lhs"));

    std::set<const Stmt *> Reported;
    for (const CFGBlock *Block : *Graph) {
      for (size_t I = 0; I < Block->size(); I++) {
        auto Elem = (*Block)[I].getAs<CFGStmt>();
        if (!Elem)
          continue;
        const auto *Release = dyn_cast<CallExpr>(Elem->getStmt());
        if (!Release || !isCall(Release, "ts_cache_release") || Release->getNumArgs() != 1)
          continue;
        // The cache is passed by address since ts_cache_release() clears it
        const Expr *Arg = Release->getArg(0)->IgnoreParenImpCasts();
        if (const auto *AddrOf = dyn_cast<UnaryOperator>(Arg); AddrOf && AddrOf->getOpcode() == UO_AddrOf)
          Arg = AddrOf->getSubExpr()->IgnoreParenImpCasts();
        const auto *Ref = dyn_cast<DeclRefExpr>(Arg);
        if (!Ref)
          continue;
        for (const auto &[Var, Cache] : Tracked)
          if (Cache == Ref->getDecl())
            walk(Block, I + 1, Var, AssignTargets, Reported);
      }
    }
  }

private:
  // Call the callback for each variable assigned or initialized from the call
  template <typename M, typename F>
  static void collect(const Stmt *Body, ASTContext &Ctx, M Call, F Callback) {
    for (const auto &N : match(findAll(binaryOperator(isAssignmentOperator(),
                                                      hasLHS(ignoringParenImpCasts(declRefExpr(
                                                          to(varDecl(hasLocalStorage()).bind("var"))))),
                                                      hasRHS(Call))),
                               *Body, Ctx))
      Callback(N, N.template getNodeAs<VarDecl>("var"));
    for (const auto &N :
         match(findAll(declStmt(forEach(varDecl(hasLocalStorage(), hasInitializer(Call)).bind("var")))), *Body,
               Ctx))
      Callback(N, N.template getNodeAs<VarDecl>("var"));
  }

  static bool isCall(const CallExpr *Call, StringRef Name) {
    const FunctionDecl *Callee = Call->getDirectCallee();
    return Callee && Callee->getIdentifier() && Callee->getName() == Name;
  }

  // Report uses of the variable on paths from the element, until the variable
  // gets a new value or the path ends.
  void walk(const CFGBlock *Start, size_t First, const VarDecl *Var, const std::set<const Stmt *> &AssignTargets,
            std::set<const Stmt *> &Reported) {
    std::vector<std::pair<const CFGBlock *, size_t>> Work{{Start, First}};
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
        } else if (const auto *Assign = dyn_cast<BinaryOperator>(S)) {
          const auto *Lhs = dyn_cast<DeclRefExpr>(Assign->getLHS()->IgnoreParenImpCasts());
          Ended = Assign->isAssignmentOp() && Lhs && Lhs->getDecl() == Var;
        } else if (const auto *Call = dyn_cast<CallExpr>(S)) {
          // aclcheck_error() returns only when the check passed
          Ended = isCall(Call, "aclcheck_error");
        } else if (const auto *Ref = dyn_cast<DeclRefExpr>(S)) {
          if (Ref->getDecl() == Var && !AssignTargets.count(Ref) && Reported.insert(Ref).second)
            diag(Ref->getLocation(), "%0 used after ts_cache_release()", DiagnosticIDs::Error) << Var;
        }
      }
      if (Ended)
        continue;
      for (const auto &Succ : Block->succs())
        if (Succ && Visited.insert(Succ).second)
          Work.push_back({Succ, 0});
    }
  }
};

// Lookups for which NULL is a normal result, or a result the arguments ask
// for, must have their result checked before it is dereferenced.
class NullableResult : public NullableCheck::NullableResult {
public:
  NullableResult(StringRef Name, ClangTidyContext *Context)
      : NullableCheck::NullableResult(Name, Context,
                                      {// NULL when the slice does not exist
                                       "ts_chunk_get_osm_slice_and_lock",
                                       // NULL only when the arguments ask for it
                                       "ts_chunk_get_by_id", "ts_chunk_get_by_relid",
                                       "ts_hypertable_cache_get_entry",
                                       "ts_hypertable_cache_get_cache_and_entry"}) {}

protected:
  bool canReturnNull(const CallExpr *Call, ASTContext &Ctx) const override {
    StringRef Name = Call->getDirectCallee()->getName();
    if (!Name.starts_with("ts_chunk_get_by_") && !Name.starts_with("ts_hypertable_cache_"))
      return true;

    unsigned FlagArg = Name == "ts_hypertable_cache_get_entry" ? 2 : 1;
    if (FlagArg >= Call->getNumArgs())
      return false;
    Expr::EvalResult Value;
    if (!Call->getArg(FlagArg)->EvaluateAsInt(Value, Ctx))
      return false;
    uint64_t Flag = Value.Val.getInt().getZExtValue();
    // CACHE_FLAG_MISSING_OK is 1, or fail_if_not_found is false
    return Name.starts_with("ts_hypertable_cache_") ? (Flag & 1) != 0 : Flag == 0;
  }
};

// Ignored call results must not be cast to void.
class VoidCast : public ClangTidyCheck {
public:
  VoidCast(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}

  void registerMatchers(MatchFinder *Finder) override {
    Finder->addMatcher(
        cStyleCastExpr(hasDestinationType(voidType()),
                       hasSourceExpression(ignoringParenImpCasts(callExpr().bind("call"))))
            .bind("cast"),
        this);
  }

  void check(const MatchFinder::MatchResult &Result) override {
    const auto *Cast = Result.Nodes.getNodeAs<CStyleCastExpr>("cast");
    const auto *Call = Result.Nodes.getNodeAs<CallExpr>("call");

    // Skip casts written inside a macro
    if (Cast->getBeginLoc().isMacroID())
      return;

    // The cast silences the warning for functions that require using the result
    const FunctionDecl *Callee = Call->getDirectCallee();
    if (Callee && Callee->hasAttr<WarnUnusedResultAttr>())
      return;

    diag(Cast->getBeginLoc(),
         "do not cast the ignored result of a call to void",
         DiagnosticIDs::Error);
  }
};

} // namespace TimescaleDBCheck

namespace {

class TimescaleDBCheckModule : public ClangTidyModule {
public:
  void addCheckFactories(ClangTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<TimescaleDBCheck::AttrNumberGetAttrOffset>("timescaledb-attr-number-get-attr-offset");
    CheckFactories.registerCheck<TimescaleDBCheck::HashCreateContext>("timescaledb-hash-create-context");
    CheckFactories.registerCheck<TimescaleDBCheck::HeapFreeTuple>("timescaledb-heap-freetuple");
    CheckFactories.registerCheck<TimescaleDBCheck::HypertableCache>("timescaledb-hypertable-cache");
    CheckFactories.registerCheck<TimescaleDBCheck::MemoryContextSwitchBack>("timescaledb-memory-context-switch-back");
    CheckFactories.registerCheck<TimescaleDBCheck::NameDataUsage>("timescaledb-namedata");
    CheckFactories.registerCheck<TimescaleDBCheck::NullableResult>("timescaledb-nullable-result");
    CheckFactories.registerCheck<TimescaleDBCheck::OidIsValid>("timescaledb-oid-is-valid");
    CheckFactories.registerCheck<TimescaleDBCheck::UserSwitch>("timescaledb-user-switch");
    CheckFactories.registerCheck<TimescaleDBCheck::VoidCast>("timescaledb-void-cast");
  }
};

} // namespace

namespace clang::tidy {

// Register the module using this statically initialized variable.
static ClangTidyModuleRegistry::Add<::TimescaleDBCheckModule>
    Y("timescaledb-check-module", "Adds 'timescaledb-' checks.");

} // namespace clang::tidy
