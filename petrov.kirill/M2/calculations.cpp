#include "commands.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <iomanip>
#include <ostream>
#include <stdexcept>
#include <utility>

#include <poll.h>
#include <unistd.h>

#include "input.hpp"

namespace petrov {
  namespace {
    void cancel(Queue& jobs, size_t keep)
    {
      while (jobs.size() > keep) {
        jobs.back().calc->status = CalcStatus::Canceled;
        jobs.pop_back();
      }
    }

    bool sendJob(Worker& worker, Queue& jobs)
    {
      const Job& job = jobs.front();
      const int fd = worker.request_fd;
      if (writeAll(fd, &job.request, sizeof(Request)) &&
          writeAll(fd, job.shapes.data(), job.shapes.size() * sizeof(Shape))) {
        return true;
      }
      cancel(jobs, 0);
      finishWorker(worker);
      return false;
    }

    void receive(Worker& worker, Queue& jobs)
    {
      Response result{};
      if (!readAll(worker.response_fd, &result, sizeof(result)) || jobs.empty() ||
          result.calc_id != jobs.front().calc->id) {
        cancel(jobs, 0);
        finishWorker(worker);
        return;
      }
      Calc& calc = *jobs.front().calc;
      calc.time_ms = result.time_ms;
      calc.area = result.area;
      calc.status = CalcStatus::Done;
      jobs.pop_front();
      if (!acceptsRequests(worker)) {
        finishWorker(worker);
      } else if (!jobs.empty()) {
        sendJob(worker, jobs);
      }
    }

    void waitFor(Context& context, const Calc& calc, long long limit)
    {
      using Clock = std::chrono::steady_clock;
      using Milliseconds = std::chrono::milliseconds;
      const auto start = Clock::now();
      while (calc.status == CalcStatus::InProgress) {
        int delay = -1;
        if (limit >= 0) {
          const auto elapsed = std::chrono::duration_cast< Milliseconds >(Clock::now() - start);
          if (elapsed.count() >= limit) {
            break;
          }
          delay = static_cast< int >(std::min< long long >(INT_MAX, limit - elapsed.count()));
        }
        pollWorkers(context, false, delay);
      }
    }
  }

  // Service all workers even while waiting for input or for one particular job.
  bool pollWorkers(Context& context, bool watch_input, int timeout_ms)
  {
    std::vector< pollfd > fds;
    fds.push_back({watch_input ? STDIN_FILENO : -1, POLLIN, 0});
    for (const auto& entry: context.workers) {
      fds.push_back({entry.second.response_fd, POLLIN, 0});
    }
    const int count = poll(fds.data(), fds.size(), timeout_ms);
    if (count < 0 && errno != EINTR) {
      throw std::runtime_error("poll failed");
    }
    if (count <= 0) {
      return false;
    }
    size_t index = 1;
    for (auto& entry: context.workers) {
      if (fds[index++].revents) {
        receive(entry.second, context.queues.at(entry.first));
      }
    }
    return fds.front().revents != 0;
  }

  bool spawn(const Words& words, Context& context, std::ostream&)
  {
    long long seed = 0;
    if (words.size() != 3 || !isName(words[1]) || context.workers.count(words[1]) ||
        !readInteger(words[2], seed) || seed < 0) {
      return false;
    }
    Worker worker{};
    if (!startWorker(static_cast< size_t >(seed), context.workers, worker)) {
      return false;
    }
    context.workers.emplace(words[1], worker);
    context.queues.emplace(words[1], Queue{});
    return true;
  }

  bool startArea(const Words& words, Context& context, std::ostream&)
  {
    long long threads = 0;
    long long tries = 0;
    if (words.size() != 6 || !isName(words[2]) || context.calcs.count(words[2]) ||
        !readInteger(words[4], threads) || threads <= 0 ||
        !readInteger(words[5], tries) || tries <= 0) {
      return false;
    }
    auto worker = context.workers.find(words[1]);
    const auto set = context.sets.find(words[3]);
    if (worker == context.workers.end() || !acceptsRequests(worker->second) ||
        set == context.sets.end()) {
      return false;
    }
    Queue& jobs = context.queues.at(words[1]);
    const size_t id = context.next_calc_id++;
    Calc calc{id, words[1], CalcStatus::InProgress, 0, 0};
    auto stored = context.calcs.emplace(words[2], calc).first;
    Request request{id, static_cast< size_t >(threads), static_cast< size_t >(tries), set->second.size()};
    // Map entries stay valid. Snapshot geometry before any subsequent rotate command.
    jobs.push_back({&stored->second, request, getShapes(context, set->second)});
    if (jobs.size() == 1 && !sendJob(worker->second, jobs)) {
      context.calcs.erase(stored);
      return false;
    }
    return true;
  }

  bool report(const Words& words, Context& context, std::ostream& out)
  {
    const bool timed = words[0] == "timeout";
    long long limit = words[0] == "wait" ? -1 : 0;
    if (words.size() != (timed ? 3u : 2u) ||
        (timed && (!readInteger(words[2], limit) || limit < 0))) {
      return false;
    }
    const auto found = context.calcs.find(words[1]);
    if (found == context.calcs.end()) {
      return false;
    }
    const Calc& calc = found->second;
    waitFor(context, calc, limit);
    out << calc.worker_name << ' ';
    if (calc.status == CalcStatus::Done) {
      out << std::fixed << std::setprecision(3) << calc.time_ms << ' ' << calc.area;
    } else {
      out << (calc.status == CalcStatus::Canceled ? "<CANCELED>" : "<IN PROGRESS>");
    }
    out << '\n';
    return true;
  }

  bool killProcess(const Words& words, Context& context, std::ostream&)
  {
    if (words.size() != 2) {
      return false;
    }
    auto worker = context.workers.find(words[1]);
    if (worker == context.workers.end() || !acceptsRequests(worker->second)) {
      return false;
    }
    Queue& jobs = context.queues.at(words[1]);
    cancel(jobs, 1);
    stopWorker(worker->second);
    if (jobs.empty()) {
      finishWorker(worker->second);
    }
    return true;
  }
}
