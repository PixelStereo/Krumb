#pragma once

#include "params.hpp"

#include <pxs/core/tree/parameter.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>

namespace app
{
struct BelaLimits
{
  unsigned outputs;
  unsigned folderSize;
};

inline pxs::core::tree::Parameter::Type controlType(Kind kind)
{
  using Type = pxs::core::tree::Parameter::Type;
  switch(kind)
  {
    case Kind::Float: return Type::Float;
    case Kind::Int: return Type::Int;
    case Kind::Bool: return Type::Bool;
    case Kind::Choice: return Type::Choice;
  }
  std::terminate();
}

inline pxs::core::Value controlValue(P id, double value)
{
  using pxs::core::Value;
  switch(defs[id].kind)
  {
    case Kind::Bool: return Value(value > 0.5);
    case Kind::Int: return Value(int(value));
    case Kind::Choice: {
      const auto& keys = choiceKeys(id);
      return Value(keys[std::clamp(int(value), 0, int(keys.size()) - 1)]);
    }
    case Kind::Float: return Value(value);
  }
  return {};
}

// Desktop and Bela expose the same native values. Only hardware limits and
// the initial source/output settings depend on the Bela project.
template <class Read, class Write>
std::unique_ptr<pxs::core::tree::Parameter> treeControl(P id, Read read, Write write,
                                                       std::optional<BelaLimits> bela = {})
{
  using pxs::core::tree::Parameter;
  const auto& d = defs[id];
  auto p = std::make_unique<Parameter>(d.address, d.label, controlType(d.kind));
  if(d.kind == Kind::Choice)
    p->choices(choiceKeys(id));
  else if(bela && id == OutChannels)
    p->range(1, bela->outputs);
  else if(bela && id == FolderIndex)
  {
    p->range(0, bela->folderSize ? bela->folderSize - 1 : 0);
    if(!bela->folderSize)
      p->readOnly();
  }
  else if(d.kind != Kind::Bool)
    p->range(d.min, d.max);

  const double initial = bela && (id == Source || id == OutChannels) ? read(id) : d.def;
  p->byDefault(controlValue(id, initial));
  p->bind(
      [id, read] { return controlValue(id, read(id)); },
      [id, write](const pxs::core::Value& v) {
        if(defs[id].kind == Kind::Choice)
        {
          if(const auto* key = v.get<std::string>())
            if(const auto index = choiceIndex(id, *key))
              write(id, *index);
        }
        else if(const auto number = v.number(); number && std::isfinite(*number))
          write(id, *number);
      });
  return p;
}
}
