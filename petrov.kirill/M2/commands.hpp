#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include <cstddef>
#include <deque>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

#include "shape.hpp"
#include "worker.hpp"

namespace petrov {
  enum class CalcStatus {
    InProgress,
    Done,
    Canceled
  };

  struct Calc {
    size_t id;
    std::string worker_name;
    CalcStatus status;
    double time_ms;
    double area;
  };

  using Words = std::vector< std::string >;
  using Shapes = std::map< std::string, Shape >;
  using Sets = std::map< std::string, Words >;
  using Calcs = std::map< std::string, Calc >;

  struct Job {
    Calc* calc;
    Request request;
    std::vector< Shape > shapes;
  };

  using Queue = std::deque< Job >;

  struct Context {
    Shapes shapes;
    Sets sets;
    Workers workers;
    Calcs calcs;
    std::map< std::string, Queue > queues;
    size_t next_calc_id = 0;
  };

  using Command = bool (*)(const Words& words, Context& context, std::ostream& out);
  using Commands = std::map< std::string, Command >;

  Commands getCommands();
  bool pollWorkers(Context& context, bool watch_input, int timeout_ms);
  bool spawn(const Words&, Context&, std::ostream&);
  bool startArea(const Words&, Context&, std::ostream&);
  bool report(const Words&, Context&, std::ostream&);
  bool killProcess(const Words&, Context&, std::ostream&);
  std::vector< Shape > getShapes(const Context& context, const Words& names);
}

#endif
