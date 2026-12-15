// Calls what Bela calls, so that linking the export finds every symbol. CI never runs it.
#include <Bela.h>

int main()
{
  BelaContext context{};
  if(!setup(&context, nullptr))
    return 1;
  render(&context, nullptr);
  cleanup(&context, nullptr);
}
