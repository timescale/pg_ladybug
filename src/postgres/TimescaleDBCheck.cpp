#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Basic/Diagnostic.h"
#include "clang-tidy/ClangTidyCheck.h"
#include "clang-tidy/ClangTidy.h"
#include "clang-tidy/ClangTidyModule.h"
#include "clang-tidy/ClangTidyModuleRegistry.h"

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

} // namespace TimescaleDBCheck

namespace {

class TimescaleDBCheckModule : public ClangTidyModule {
public:
  void addCheckFactories(ClangTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<TimescaleDBCheck::UserSwitch>("timescaledb-user-switch");
  }
};

} // namespace

namespace clang::tidy {

// Register the module using this statically initialized variable.
static ClangTidyModuleRegistry::Add<::TimescaleDBCheckModule>
    Y("timescaledb-check-module", "Adds 'timescaledb-' checks.");

} // namespace clang::tidy
