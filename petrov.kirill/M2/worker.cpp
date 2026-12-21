#include "worker.hpp"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <exception>
#include <vector>

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "area.hpp"
#include "shape.hpp"

namespace {
  const int no_fd = -1;
  const int error_exit_code = 1;
  void closeFd(int& fd)
  {
    if (fd != no_fd) {
      close(fd);
      fd = no_fd;
    }
  }

  void workerLoop(int request_fd, int response_fd, size_t seed)
  {
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::duration< double, std::milli >;
    while (true) {
      petrov::Request request{};
      if (!petrov::readAll(request_fd, &request, sizeof(request))) {
        return;
      }
      std::vector< petrov::Shape > shapes(request.shape_count);
      if (!petrov::readAll(request_fd, shapes.data(), sizeof(petrov::Shape) * shapes.size())) {
        return;
      }
      const Clock::time_point start = Clock::now();
      const double area = petrov::countArea(shapes, request.threads, request.tries, seed);
      const Clock::time_point finish = Clock::now();
      const double time_ms = Milliseconds(finish - start).count();
      const petrov::Response response{request.calc_id, time_ms, area};
      if (!petrov::writeAll(response_fd, &response, sizeof(response))) {
        return;
      }
    }
  }
}

bool petrov::startWorker(size_t seed, const Workers& others, Worker& worker)
{
  int requests[2] = {no_fd, no_fd};
  int responses[2] = {no_fd, no_fd};
  if (pipe(requests) == -1) {
    return false;
  }
  if (pipe(responses) == -1) {
    close(requests[0]);
    close(requests[1]);
    return false;
  }
  const pid_t pid = fork();
  if (pid == -1) {
    close(requests[0]);
    close(requests[1]);
    close(responses[0]);
    close(responses[1]);
    return false;
  }
  if (pid == 0) {
    close(requests[1]);
    close(responses[0]);
    for (Workers::const_iterator it = others.begin(); it != others.end(); ++it) {
      Worker other = it->second;
      closeFd(other.request_fd);
      closeFd(other.response_fd);
    }
    try {
      workerLoop(requests[0], responses[1], seed);
    } catch (const std::exception&) {
      _exit(error_exit_code);
    }
    _exit(0);
  }
  close(requests[0]);
  close(responses[1]);
  worker.pid = pid;
  worker.request_fd = requests[1];
  worker.response_fd = responses[0];
  return true;
}

bool petrov::isRunning(const Worker& worker)
{
  return worker.response_fd != no_fd;
}

bool petrov::acceptsRequests(const Worker& worker)
{
  return worker.request_fd != no_fd;
}

void petrov::stopWorker(Worker& worker)
{
  // Only the active job has been sent. EOF stops the worker after its reply.
  closeFd(worker.request_fd);
}

void petrov::finishWorker(Worker& worker)
{
  closeFd(worker.request_fd);
  closeFd(worker.response_fd);
  while (waitpid(worker.pid, nullptr, 0) == -1 && errno == EINTR) {
  }
}

void petrov::stopAllWorkers(Workers& workers)
{
  for (Workers::iterator it = workers.begin(); it != workers.end(); ++it) {
    Worker& worker = it->second;
    if (isRunning(worker)) {
      kill(worker.pid, SIGTERM);
      finishWorker(worker);
    }
  }
}

bool petrov::writeAll(int fd, const void* data, size_t size)
{
  const char* bytes = static_cast< const char* >(data);
  size_t done = 0;
  while (done < size) {
    const ssize_t result = write(fd, bytes + done, size - done);
    if ((result == -1) && (errno == EINTR)) {
      continue;
    }
    if (result <= 0) {
      return false;
    }
    done += static_cast< size_t >(result);
  }
  return true;
}

bool petrov::readAll(int fd, void* data, size_t size)
{
  char* bytes = static_cast< char* >(data);
  size_t done = 0;
  while (done < size) {
    const ssize_t result = read(fd, bytes + done, size - done);
    if ((result == -1) && (errno == EINTR)) {
      continue;
    }
    if (result <= 0) {
      return false;
    }
    done += static_cast< size_t >(result);
  }
  return true;
}
