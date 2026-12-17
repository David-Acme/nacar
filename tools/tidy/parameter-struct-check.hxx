#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringRef.h>
#include <unordered_set>
#include <vector>

namespace nacar::tidy
{
class ParameterStructCheck : public clang::tidy::ClangTidyCheck
{
public:
  ParameterStructCheck(llvm::StringRef name,
                       clang::tidy::ClangTidyContext* context);
  void registerMatchers(clang::ast_matchers::MatchFinder* finder) override;
  void
  check(const clang::ast_matchers::MatchFinder::MatchResult& result) override;
  void onEndOfTranslationUnit() override;

private:
  void recordCandidate(const clang::FunctionDecl* function,
                       const clang::SourceManager& sources);
  void
  recordFunctionPointerArguments(const clang::FunctionDecl* callee,
                                 llvm::ArrayRef<const clang::Expr*> arguments);
  void recordLambdaArguments(const clang::FunctionDecl* callee,
                             llvm::ArrayRef<const clang::Expr*> arguments);
  void recordAddress(const clang::Expr* argument);

  std::vector<const clang::FunctionDecl*> candidates_;
  std::unordered_set<const clang::FunctionDecl*> exempt_;
};
}
