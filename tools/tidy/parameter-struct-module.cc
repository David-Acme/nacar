#include "tidy/parameter-struct-check.hxx"

#include <clang-tidy/ClangTidyModule.h>

namespace nacar::tidy
{
namespace
{
class NacarModule : public clang::tidy::ClangTidyModule
{
public:
  void
  addCheckFactories(clang::tidy::ClangTidyCheckFactories& factories) override
  {
    factories.registerCheck<ParameterStructCheck>("nacar-parameter-struct");
  }
};

const clang::tidy::ClangTidyModuleRegistry::Add<NacarModule>
    NACAR_MODULE("nacar-module", "Checks of the nacar repository");
}
}
