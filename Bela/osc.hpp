#pragma once

#include <memory>

namespace app { class Host; }

namespace bela
{
class Osc
{
public:
  Osc(app::Host& host, unsigned oscPort, unsigned queryPort, unsigned outputs,
      bool hasSample, unsigned folderSize);
  ~Osc();

private:
  struct Service;
  std::unique_ptr<Service> service;
};
}
