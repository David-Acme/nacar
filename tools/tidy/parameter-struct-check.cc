#include "tidy/parameter-struct-check.hxx"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>
#include <vector>

namespace nacar::tidy
{
namespace
{
constexpr unsigned PARAMETER_LIMIT = 3;
constexpr llvm::StringLiteral PARAMETER_MESSAGE =
    "function %0 has %1 parameters; take one parameter struct";

bool isSystemDeclaration(const clang::SourceManager& sources,
                         const clang::Decl* declaration)
{
  return sources.isInSystemHeader(declaration->getLocation());
}

bool overridesSystemMethod(const clang::CXXMethodDecl* method,
                           const clang::SourceManager& sources)
{
  std::vector<const clang::CXXMethodDecl*> pending{method};
  while (!pending.empty()) {
    const auto* current = pending.back();
    pending.pop_back();
    for (const auto* overridden : current->overridden_methods()) {
      if (isSystemDeclaration(sources, overridden)) {
        return true;
      }
      pending.push_back(overridden);
    }
  }
  return false;
}

const clang::LambdaExpr* lambdaConvertedBy(const clang::Expr* expression)
{
  const auto* conversion = llvm::dyn_cast<clang::CXXMemberCallExpr>(expression);
  if (conversion == nullptr ||
      !llvm::isa<clang::CXXConversionDecl>(conversion->getMethodDecl())) {
    return nullptr;
  }
  const clang::Expr* object =
      conversion->getImplicitObjectArgument()->IgnoreImplicit();
  if (const auto* temporary =
          llvm::dyn_cast<clang::MaterializeTemporaryExpr>(object)) {
    object = temporary->getSubExpr()->IgnoreImplicit();
  }
  if (const auto* reference = llvm::dyn_cast<clang::DeclRefExpr>(object)) {
    if (const auto* variable =
            llvm::dyn_cast<clang::VarDecl>(reference->getDecl());
        variable != nullptr && variable->hasInit()) {
      object = variable->getInit()->IgnoreImplicit();
    }
  }
  return llvm::dyn_cast<clang::LambdaExpr>(object);
}

const clang::Expr* transparentOperand(const clang::Expr* expression)
{
  if (const auto* cast = llvm::dyn_cast<clang::ImplicitCastExpr>(expression)) {
    return cast->getSubExpr();
  }
  if (const auto* cast =
          llvm::dyn_cast<clang::CXXFunctionalCastExpr>(expression)) {
    return cast->getSubExpr();
  }
  if (const auto* temporary =
          llvm::dyn_cast<clang::MaterializeTemporaryExpr>(expression)) {
    return temporary->getSubExpr();
  }
  if (const auto* bind =
          llvm::dyn_cast<clang::CXXBindTemporaryExpr>(expression)) {
    return bind->getSubExpr();
  }
  if (const auto* cleanups =
          llvm::dyn_cast<clang::ExprWithCleanups>(expression)) {
    return cleanups->getSubExpr();
  }
  if (const auto* construct =
          llvm::dyn_cast<clang::CXXConstructExpr>(expression);
      construct != nullptr && construct->getNumArgs() == 1) {
    return construct->getArg(0);
  }
  return nullptr;
}

const clang::LambdaExpr* lambdaPassedThrough(const clang::Expr* expression)
{
  const auto* current = expression->IgnoreParens();
  while (const auto* operand = transparentOperand(current)) {
    current = operand->IgnoreParens();
  }
  return llvm::dyn_cast<clang::LambdaExpr>(current);
}
}

ParameterStructCheck::ParameterStructCheck(
    llvm::StringRef name, clang::tidy::ClangTidyContext* context)
    : clang::tidy::ClangTidyCheck(name, context)
{
}

void ParameterStructCheck::registerMatchers(
    clang::ast_matchers::MatchFinder* finder)
{
  using namespace clang::ast_matchers;
  finder->addMatcher(functionDecl(unless(isImplicit()),
                                  unless(isTemplateInstantiation()))
                         .bind("function"),
                     this);
  finder->addMatcher(callExpr().bind("call"), this);
  finder->addMatcher(cxxConstructExpr().bind("construct"), this);
}

void ParameterStructCheck::check(
    const clang::ast_matchers::MatchFinder::MatchResult& result)
{
  if (const auto* function =
          result.Nodes.getNodeAs<clang::FunctionDecl>("function")) {
    recordCandidate(function, *result.SourceManager);
    return;
  }
  if (const auto* call = result.Nodes.getNodeAs<clang::CallExpr>("call")) {
    const auto* callee = call->getDirectCallee();
    if (callee != nullptr &&
        isSystemDeclaration(*result.SourceManager, callee)) {
      const auto arguments =
          llvm::ArrayRef<const clang::Expr*>(call->getArgs(),
                                             call->getNumArgs());
      recordFunctionPointerArguments(callee, arguments);
      recordLambdaArguments(callee, arguments);
    }
    return;
  }
  if (const auto* construct =
          result.Nodes.getNodeAs<clang::CXXConstructExpr>("construct")) {
    const auto* constructor = construct->getConstructor();
    if (isSystemDeclaration(*result.SourceManager, constructor)) {
      recordFunctionPointerArguments(
          constructor,
          llvm::ArrayRef<const clang::Expr*>(construct->getArgs(),
                                             construct->getNumArgs()));
    }
  }
}

void ParameterStructCheck::onEndOfTranslationUnit()
{
  for (const auto* function : candidates_) {
    if (exempt_.count(function) == 0) {
      diag(function->getLocation(), PARAMETER_MESSAGE)
          << function << function->getNumParams();
    }
  }
}

void ParameterStructCheck::recordCandidate(const clang::FunctionDecl* function,
                                           const clang::SourceManager& sources)
{
  if (function->getNumParams() < PARAMETER_LIMIT ||
      function != function->getCanonicalDecl() ||
      isSystemDeclaration(sources, function)) {
    return;
  }
  if (const auto* method = llvm::dyn_cast<clang::CXXMethodDecl>(function);
      method != nullptr && overridesSystemMethod(method, sources)) {
    return;
  }
  if (function->isReplaceableGlobalAllocationFunction()) {
    return;
  }
  candidates_.push_back(function);
}

void ParameterStructCheck::recordFunctionPointerArguments(
    const clang::FunctionDecl* callee,
    llvm::ArrayRef<const clang::Expr*> arguments)
{
  for (unsigned index = 0;
       index < callee->getNumParams() && index < arguments.size(); ++index) {
    if (callee->getParamDecl(index)->getType()->isFunctionPointerType()) {
      recordAddress(arguments[index]);
    }
  }
}

void ParameterStructCheck::recordLambdaArguments(
    const clang::FunctionDecl* callee,
    llvm::ArrayRef<const clang::Expr*> arguments)
{
  for (unsigned index = 0;
       index < callee->getNumParams() && index < arguments.size(); ++index) {
    if (!callee->getParamDecl(index)->getType()->isFunctionPointerType()) {
      if (const auto* lambda = lambdaPassedThrough(arguments[index])) {
        exempt_.insert(lambda->getCallOperator()->getCanonicalDecl());
      }
    }
  }
}

void ParameterStructCheck::recordAddress(const clang::Expr* argument)
{
  const clang::Expr* expression = argument->IgnoreParenImpCasts();
  if (const auto* unary = llvm::dyn_cast<clang::UnaryOperator>(expression);
      unary != nullptr && unary->getOpcode() == clang::UO_AddrOf) {
    expression = unary->getSubExpr()->IgnoreParenImpCasts();
  }
  if (const auto* reference = llvm::dyn_cast<clang::DeclRefExpr>(expression)) {
    if (const auto* function =
            llvm::dyn_cast<clang::FunctionDecl>(reference->getDecl())) {
      exempt_.insert(function->getCanonicalDecl());
    }
    return;
  }
  if (const auto* lambda = lambdaConvertedBy(expression)) {
    exempt_.insert(lambda->getCallOperator()->getCanonicalDecl());
  }
}
}
