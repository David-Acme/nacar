#include <crtdbg.h>
#include <initializer_list>

namespace
{
int sendCrtReportsToStderr()
{
  for (const int type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
    _CrtSetReportMode(type, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
  }
  return 0;
}

const int CRT_REPORTS_TO_STDERR = sendCrtReportsToStderr();
}
