#include "commands.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ostream>

#include "input.hpp"

namespace petrov {
  namespace {
    bool createShape(const Words& words, Context& context, std::ostream&)
    {
      const bool ellipse = words[0] == "ellipse";
      const size_t count = ellipse ? 6 : 5;
      if (words.size() != count || !isName(words[1])) {
        return false;
      }
      Shape shape{};
      shape.is_ellipse = ellipse;
      if (!readInteger(words[2], shape.radius_x) || shape.radius_x <= 0 ||
          !readInteger(words[count - 2], shape.x) || !readInteger(words[count - 1], shape.y)) {
        return false;
      }
      shape.radius_y = shape.radius_x;
      if (ellipse && (!readInteger(words[3], shape.radius_y) || shape.radius_y <= 0)) {
        return false;
      }
      // Leave space for the frame at any rotation.
      const long long radius = std::max(shape.radius_x, shape.radius_y);
      const long long low = std::numeric_limits< long long >::min() + radius;
      const long long high = std::numeric_limits< long long >::max() - radius;
      if (shape.x < low || shape.x > high || shape.y < low || shape.y > high) {
        return false;
      }
      return context.shapes.emplace(words[1], shape).second;
    }

    bool createSet(const Words& words, Context& context, std::ostream&)
    {
      long long count = 0;
      if (words.size() < 4 || !isName(words[1]) || !readInteger(words[2], count) ||
          count <= 0 || static_cast< size_t >(count) != words.size() - 3) {
        return false;
      }
      for (size_t i = 3; i < words.size(); ++i) {
        if (!context.shapes.count(words[i])) {
          return false;
        }
      }
      return context.sets.emplace(words[1], Words(words.begin() + 3, words.end())).second;
    }

    bool display(const Words& words, Context& context, std::ostream& out)
    {
      if (words.size() != 2) {
        return false;
      }
      if (words[0] == "show" || words[0] == "frame") {
        const auto shape = context.shapes.find(words[1]);
        if (shape == context.shapes.end()) {
          return false;
        }
        if (words[0] == "show") {
          printShape(out, shape->second);
        } else {
          printFrame(out, getFrame(shape->second));
        }
        return true;
      }
      const auto set = context.sets.find(words[1]);
      if (set == context.sets.end()) {
        return false;
      }
      if (words[0] == "frameset") {
        printFrame(out, getFrame(getShapes(context, set->second)));
      } else {
        for (const auto& name: set->second) {
          printShape(out, context.shapes.at(name));
        }
      }
      return true;
    }

    bool rotateShape(const Words& words, Context& context, std::ostream&)
    {
      double angle = 0;
      if (words.size() != 3 || !readReal(words[2], angle) || !std::isfinite(angle)) {
        return false;
      }
      auto shape = context.shapes.find(words[1]);
      if (shape == context.shapes.end() || !std::isfinite(shape->second.angle + angle)) {
        return false;
      }
      shape->second.angle += angle;
      return true;
    }
  }

  std::vector< Shape > getShapes(const Context& context, const Words& names)
  {
    std::vector< Shape > shapes;
    shapes.reserve(names.size());
    for (const auto& name: names) {
      shapes.push_back(context.shapes.at(name));
    }
    return shapes;
  }

  Commands getCommands()
  {
    return {
      {"circle", createShape}, {"ellipse", createShape}, {"rotate", rotateShape},
      {"set", createSet}, {"show", display}, {"showset", display},
      {"frame", display}, {"frameset", display}, {"spawn", spawn},
      {"area-on", startArea}, {"status", report}, {"wait", report},
      {"timeout", report}, {"kill", killProcess}
    };
  }
}
