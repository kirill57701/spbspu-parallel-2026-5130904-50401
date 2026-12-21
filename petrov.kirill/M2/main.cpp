#include <cerrno>
#include <csignal>
#include <exception>
#include <iostream>
#include <string>

#include <unistd.h>

#include "commands.hpp"
#include "input.hpp"

namespace {
  void execute(const std::string& line, const petrov::Commands& commands, petrov::Context& context)
  {
    const auto words = petrov::splitWords(line);
    if (words.empty()) {
      return;
    }
    petrov::pollWorkers(context, false, 0);
    const auto command = commands.find(words.front());
    if (command == commands.end()) {
      std::cout << "<UNKNOWN COMMAND>\n";
    } else if (!command->second(words, context, std::cout)) {
      std::cout << "<INVALID COMMAND>\n";
    }
    std::cout.flush();
  }

  void run(petrov::Context& context)
  {
    const auto commands = petrov::getCommands();
    std::string line;
    char buffer[4096];
    while (true) {
      if (!petrov::pollWorkers(context, true, -1)) {
        continue;
      }
      const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
      if (count < 0 && errno == EINTR) {
        continue;
      }
      if (count <= 0) {
        execute(line, commands, context);
        return;
      }
      for (ssize_t i = 0; i < count; ++i) {
        if (buffer[i] == '\n') {
          execute(line, commands, context);
          line.clear();
        } else {
          line += buffer[i];
        }
      }
    }
  }
}

int main()
{
  std::signal(SIGPIPE, SIG_IGN);
  petrov::Context context;
  try {
    run(context);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    petrov::stopAllWorkers(context.workers);
    return 1;
  }
  petrov::stopAllWorkers(context.workers);
  return 0;
}
